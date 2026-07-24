/**
 * @file servo_ears.c
 * @brief Dual-servo "ears" emotion-to-pose mapping implementation.
 *
 * Architecture:
 *   emotion GIF names → 8 pose families → dual servo angles + animation.
 *
 * Each pose family defines:
 *   - left_angle  / right_angle   Target angles (0 = back, 90 = center, 180 = front)
 *   - speed_dps                    Movement speed (deg/s)
 *   - swing_enable / swing_amp / swing_count   Post-arrival swing animation
 *   - duration_ms                  Total animation time budget
 *
 * Angle convention:
 *   0°   = ear pressed against rear mechanical stop  ("fully drooped")
 *   90°  = ear standing upright                       ("normal")
 *   180° = ear pressed against front mechanical stop ("fully forward")
 *
 * @version 0.1
 * @date 2026-07-06
 */

#include "servo_ears.h"
#include "servo_360.h"
#include "tal_api.h"
#include "tal_system.h"

#include <string.h>

/* ================================================================
 *  PWM channel fallback defaults (overridden by Kconfig if set)
 * ================================================================ */
#ifndef CONFIG_SERVO_EARS_PWM_CH_LEFT
#define CONFIG_SERVO_EARS_PWM_CH_LEFT  4   /* GPIO_36 → TUYA_PWM_NUM_4 */
#endif
#ifndef CONFIG_SERVO_EARS_PWM_CH_RIGHT
#define CONFIG_SERVO_EARS_PWM_CH_RIGHT 3   /* GPIO_34 → TUYA_PWM_NUM_3 */
#endif

/* ================================================================
 *  Pose family enum
 * ================================================================ */

typedef enum {
    POSE_NORMAL = 0,
    POSE_HAPPY,
    POSE_SAD,
    POSE_ANGRY,
    POSE_SURPRISE,
    POSE_THINKING,
    POSE_LOOK_LEFT,
    POSE_LOOK_RIGHT,
    POSE_COUNT
} servo_pose_family_t;

/* ================================================================
 *  Pose configuration table
 * ================================================================ */

typedef struct {
    servo_pose_family_t family;
    uint16_t            left_angle;       /**< Target angle, left ear    */
    uint16_t            right_angle;      /**< Target angle, right ear   */
    uint16_t            speed_dps;        /**< Movement speed (deg/s)    */
    uint8_t             swing_enable;     /**< 1 = add swing after move  */
    int16_t             swing_amplitude;  /**< Swing half-amplitude (°)  */
    uint8_t             swing_count;      /**< Number of swing cycles    */
    uint8_t             mirrored_swing;   /**< 1 = ears swing oppositely  */
} servo_pose_t;

static const servo_pose_t s_pose_config[POSE_COUNT] = {
    /* NORMAL — centred, still */
    [POSE_NORMAL] = {
        .family = POSE_NORMAL,
        .left_angle = 90,  .right_angle = 90,
        .speed_dps = SERVO_360_SPEED_SLOW_DPS,
        .swing_enable = 0, .swing_amplitude = 0,  .swing_count = 0,
        .mirrored_swing = 0,
    },
    /* HAPPY — forward tilt + one gentle swing */
    [POSE_HAPPY] = {
        .family = POSE_HAPPY,
        .left_angle = 120, .right_angle = 120,
        .speed_dps = SERVO_360_SPEED_SLOW_DPS,
        .swing_enable = 1, .swing_amplitude = 20, .swing_count = 1,
        .mirrored_swing = 0,
    },
    /* SAD — droop back, slow descent */
    [POSE_SAD] = {
        .family = POSE_SAD,
        .left_angle = 40,  .right_angle = 40,
        .speed_dps = SERVO_360_SPEED_SLOW_DPS / 2,  /* extra slow for "droop" feel */
        .swing_enable = 0, .swing_amplitude = 0,  .swing_count = 0,
        .mirrored_swing = 0,
    },
    /* ANGRY — extreme forward + fast tremor (3 quick swings) */
    [POSE_ANGRY] = {
        .family = POSE_ANGRY,
        .left_angle = 160, .right_angle = 160,
        .speed_dps = SERVO_360_SPEED_FAST_DPS,
        .swing_enable = 1, .swing_amplitude = 15, .swing_count = 3,
        .mirrored_swing = 1,
    },
    /* SURPRISE — snap to extreme forward, hold */
    [POSE_SURPRISE] = {
        .family = POSE_SURPRISE,
        .left_angle = 160, .right_angle = 160,
        .speed_dps = SERVO_360_SPEED_FAST_DPS,
        .swing_enable = 0, .swing_amplitude = 0,  .swing_count = 0,
        .mirrored_swing = 0,
    },
    /* THINKING — asymmetric: left forward, right back */
    [POSE_THINKING] = {
        .family = POSE_THINKING,
        .left_angle = 120, .right_angle = 60,
        .speed_dps = SERVO_360_SPEED_SLOW_DPS,
        .swing_enable = 0, .swing_amplitude = 0,  .swing_count = 0,
        .mirrored_swing = 0,
    },
    /* LOOK LEFT/RIGHT — mirrored poses make both servos interact as a gaze. */
    [POSE_LOOK_LEFT] = {
        .family = POSE_LOOK_LEFT,
        .left_angle = 60, .right_angle = 120,
        .speed_dps = SERVO_360_SPEED_SLOW_DPS,
        .swing_enable = 0, .swing_amplitude = 0, .swing_count = 0,
        .mirrored_swing = 0,
    },
    [POSE_LOOK_RIGHT] = {
        .family = POSE_LOOK_RIGHT,
        .left_angle = 120, .right_angle = 60,
        .speed_dps = SERVO_360_SPEED_SLOW_DPS,
        .swing_enable = 0, .swing_amplitude = 0, .swing_count = 0,
        .mirrored_swing = 0,
    },
};

/* ================================================================
 *  Async move state machine
 * ================================================================ */

typedef enum {
    MOVE_ST_IDLE = 0,       /* nothing scheduled                   */
    MOVE_ST_MAIN_MOVE,      /* moving toward target angle          */
    MOVE_ST_SWING_BACK,     /* swing: target → target-amplitude    */
    MOVE_ST_SWING_FORWARD,  /* swing: target-amplitude → target+amp */
    MOVE_ST_RETURN,         /* returning to start of swing         */
} move_state_t;

static const servo_pose_t *s_pending_pose = NULL;
static move_state_t         s_move_state = MOVE_ST_IDLE;
static uint8_t              s_swing_remaining = 0;
static TIMER_ID             s_move_timer = NULL;

/* ================================================================
 *  Emotion name → pose family lookup table
 * ================================================================ */

typedef struct {
    const char         *name;
    servo_pose_family_t family;
} emotion_pose_entry_t;

static const emotion_pose_entry_t s_emotion_map[] = {
    /* ---- POSE_NORMAL ---- */
    {"NEUTRAL",     POSE_NORMAL},
    {"BLINK",       POSE_NORMAL},
    {"EMBARRASSED", POSE_NORMAL},
    {"TOUCH",       POSE_NORMAL},

    /* ---- POSE_HAPPY ---- */
    {"HAPPY",       POSE_HAPPY},
    {"LAUGHING",    POSE_HAPPY},
    {"FUNNY",       POSE_HAPPY},
    {"LOVING",      POSE_HAPPY},
    {"KISSY",       POSE_HAPPY},
    {"COOL",        POSE_HAPPY},
    {"CONFIDENT",   POSE_HAPPY},
    {"RELAXED",     POSE_HAPPY},
    {"DELICIOUS",   POSE_HAPPY},
    {"SILLY",       POSE_HAPPY},
    {"WINK",        POSE_HAPPY},
    {"WAKEUP",      POSE_HAPPY},

    /* ---- POSE_SAD ---- */
    {"SAD",         POSE_SAD},
    {"FEARFUL",     POSE_SAD},
    {"DISAPPOINTED",POSE_SAD},
    {"CRYING",      POSE_SAD},
    {"SLEEP",       POSE_SAD},

    /* ---- POSE_ANGRY ---- */
    {"ANGRY",       POSE_ANGRY},
    {"ANNOYED",     POSE_ANGRY},

    /* ---- POSE_SURPRISE ---- */
    {"SURPRISE",    POSE_SURPRISE},
    {"SHOCKED",     POSE_SURPRISE},

    /* ---- POSE_THINKING ---- */
    {"THINKING",    POSE_THINKING},
    {"CONFUSED",    POSE_THINKING},

    /* ---- directional GIFs: mirrored dual-servo gaze ---- */
    {"LEFT",        POSE_LOOK_LEFT},
    {"RIGHT",       POSE_LOOK_RIGHT},
};

#define EMOTION_MAP_SIZE (sizeof(s_emotion_map) / sizeof(s_emotion_map[0]))

/* ================================================================
 *  Internal state
 * ================================================================ */

static servo_360_t s_left_ear;
static servo_360_t s_right_ear;
static bool        s_initialized = false;
static servo_pose_family_t s_current_pose = POSE_NORMAL;
static uint8_t     s_move_counter = 0;       /* triggers periodic re-calibration */

#define RECALIBRATE_INTERVAL  20             /* re-cal every N emotion changes */

/* ================================================================
 *  Helper: fire-and-forget both servos + arm timer
 * ================================================================ */

/**
 * @brief Start both servos toward target angles (non-blocking) and arm
 *        a one-shot timer to stop them.  The timer callback drives the
 *        state machine for swing animations.
 */
static void __start_async_step(uint16_t left_angle, uint16_t right_angle,
                                uint16_t speed_dps)
{
    uint32_t dur_l, dur_r;
    servo_360_move_start(&s_left_ear,  left_angle,  speed_dps, &dur_l);
    servo_360_move_start(&s_right_ear, right_angle, speed_dps, &dur_r);

    uint32_t wait_ms = (dur_l > dur_r) ? dur_l : dur_r;
    if (wait_ms < 20) wait_ms = 20;

    if (s_move_timer) {
        tal_sw_timer_start(s_move_timer, wait_ms, TAL_TIMER_ONCE);
    }
}

static void __move_timer_cb(TIMER_ID timer, void *arg)
{
    (void)timer;
    (void)arg;

    /* Stop both servos */
    servo_360_stop(&s_left_ear);
    servo_360_stop(&s_right_ear);

    if (!s_pending_pose) {
        s_move_state = MOVE_ST_IDLE;
        return;
    }

    const servo_pose_t *pose = s_pending_pose;

    switch (s_move_state) {

    case MOVE_ST_MAIN_MOVE:
        /* Arrived at target.  If swing is configured, start swinging. */
        if (pose->swing_enable && pose->swing_count > 0) {
            s_swing_remaining = pose->swing_count;
            s_move_state = MOVE_ST_SWING_BACK;

            int16_t l1 = (int16_t)pose->left_angle - pose->swing_amplitude;
            int16_t r1 = (int16_t)pose->right_angle +
                         (pose->mirrored_swing ? pose->swing_amplitude : -pose->swing_amplitude);
            if (l1 < SERVO_360_ANGLE_MIN) l1 = SERVO_360_ANGLE_MIN;
            if (r1 < SERVO_360_ANGLE_MIN) r1 = SERVO_360_ANGLE_MIN;
            if (r1 > SERVO_360_ANGLE_MAX) r1 = SERVO_360_ANGLE_MAX;

            __start_async_step((uint16_t)l1, (uint16_t)r1,
                               pose->speed_dps * 2 > SERVO_360_SPEED_FAST_DPS
                                   ? SERVO_360_SPEED_FAST_DPS
                                   : pose->speed_dps * 2);
        } else {
            s_move_state = MOVE_ST_IDLE;
            s_pending_pose = NULL;
        }
        break;

    case MOVE_ST_SWING_BACK: {
        int16_t l2 = (int16_t)pose->left_angle + pose->swing_amplitude;
        int16_t r2 = (int16_t)pose->right_angle +
                     (pose->mirrored_swing ? -pose->swing_amplitude : pose->swing_amplitude);
        if (r2 < SERVO_360_ANGLE_MIN) r2 = SERVO_360_ANGLE_MIN;
        if (l2 > SERVO_360_ANGLE_MAX) l2 = SERVO_360_ANGLE_MAX;
        if (r2 > SERVO_360_ANGLE_MAX) r2 = SERVO_360_ANGLE_MAX;

        s_move_state = MOVE_ST_SWING_FORWARD;
        __start_async_step((uint16_t)l2, (uint16_t)r2,
                           pose->speed_dps * 2 > SERVO_360_SPEED_FAST_DPS
                               ? SERVO_360_SPEED_FAST_DPS
                               : pose->speed_dps * 2);
        break;
    }

    case MOVE_ST_SWING_FORWARD:
        s_swing_remaining--;
        if (s_swing_remaining > 0) {
            /* Another swing pair */
            int16_t l1 = (int16_t)pose->left_angle - pose->swing_amplitude;
            int16_t r1 = (int16_t)pose->right_angle +
                         (pose->mirrored_swing ? pose->swing_amplitude : -pose->swing_amplitude);
            if (r1 > SERVO_360_ANGLE_MAX) r1 = SERVO_360_ANGLE_MAX;
            if (l1 < SERVO_360_ANGLE_MIN) l1 = SERVO_360_ANGLE_MIN;
            if (r1 < SERVO_360_ANGLE_MIN) r1 = SERVO_360_ANGLE_MIN;

            s_move_state = MOVE_ST_SWING_BACK;
            __start_async_step((uint16_t)l1, (uint16_t)r1,
                               pose->speed_dps * 2 > SERVO_360_SPEED_FAST_DPS
                                   ? SERVO_360_SPEED_FAST_DPS
                                   : pose->speed_dps * 2);
        } else {
            /* Swing done — return to target pose */
            s_move_state = MOVE_ST_RETURN;
            __start_async_step(pose->left_angle, pose->right_angle,
                               pose->speed_dps);
        }
        break;

    case MOVE_ST_RETURN:
    default:
        s_move_state   = MOVE_ST_IDLE;
        s_pending_pose = NULL;
        break;
    }
}

/** Blocking version — used at boot time only, before LVGL is running. */
static void __move_both_blocking(uint16_t left_angle, uint16_t right_angle,
                                  uint16_t speed_dps)
{
    uint32_t dur_l, dur_r;
    servo_360_move_start(&s_left_ear,  left_angle,  speed_dps, &dur_l);
    servo_360_move_start(&s_right_ear, right_angle, speed_dps, &dur_r);

    uint32_t wait_ms = (dur_l > dur_r) ? dur_l : dur_r;
    if (wait_ms) {
        tal_system_sleep(wait_ms);
        servo_360_stop(&s_left_ear);
        servo_360_stop(&s_right_ear);
    }
}

/* ================================================================
 *  Helper: emotion name → pose family
 * ================================================================ */

/**
 * @brief Look up a pose family by emotion name string.
 *
 * @param name  Emotion name, e.g. "HAPPY"
 * @param[out] family  Set to the matching family on success
 * @return OPRT_OK if found, OPRT_COM_ERROR if not (defaults to NORMAL)
 */
static int __lookup_pose(const char *name, servo_pose_family_t *family)
{
    if (!name || !family) return OPRT_INVALID_PARM;

    for (size_t i = 0; i < EMOTION_MAP_SIZE; i++) {
        if (strcmp(name, s_emotion_map[i].name) == 0) {
            *family = s_emotion_map[i].family;
            return OPRT_OK;
        }
    }

    /* Unknown emotion → default to NORMAL */
    *family = POSE_NORMAL;
    return OPRT_COM_ERROR;
}

/* ================================================================
 *  Public API
 * ================================================================ */

int servo_ears_init(void)
{
    int rt;

    PR_NOTICE("[SERVO_EARS] boot init start — ch_left=%d ch_right=%d",
              CONFIG_SERVO_EARS_PWM_CH_LEFT, CONFIG_SERVO_EARS_PWM_CH_RIGHT);

    /* Initialise left ear — PWM config + set to STOP pulse */
    rt = servo_360_init(&s_left_ear, (TUYA_PWM_NUM_E)CONFIG_SERVO_EARS_PWM_CH_LEFT);
    if (rt != OPRT_OK) {
        PR_ERR("[SERVO_EARS] left ear init FAILED: %d", rt);
        return rt;
    }

    /* Initialise right ear */
    rt = servo_360_init(&s_right_ear, (TUYA_PWM_NUM_E)CONFIG_SERVO_EARS_PWM_CH_RIGHT);
    if (rt != OPRT_OK) {
        PR_ERR("[SERVO_EARS] right ear init FAILED: %d", rt);
        return rt;
    }

    /* Mark calibrated without the slow limit-search so boot is fast.
     * Set current_angle = 0 to force visible movement on first centre. */
    s_left_ear.is_calibrated  = 1;
    s_right_ear.is_calibrated = 1;
    s_left_ear.current_angle  = 0;
    s_right_ear.current_angle = 0;

    /* Create the async move timer (one-shot, fires after servo travel time).
     * Using blocking moves for the boot wiggle — the timer callback needs
     * the display task alive to process it. */
    rt = tal_sw_timer_create(__move_timer_cb, NULL, &s_move_timer);
    if (rt != OPRT_OK) {
        servo_360_stop(&s_left_ear);
        servo_360_stop(&s_right_ear);
        PR_ERR("[SERVO_EARS] move timer create FAILED: %d", rt);
        return rt;
    }

    /* === BOOT TEST: visible wiggle to prove servos are alive === */
    PR_NOTICE("[SERVO_EARS] boot wiggle — centre (90°)");
    __move_both_blocking(90, 90, SERVO_360_SPEED_SLOW_DPS);

    PR_NOTICE("[SERVO_EARS] boot wiggle — forward (110°)");
    __move_both_blocking(110, 110, SERVO_360_SPEED_FAST_DPS);

    PR_NOTICE("[SERVO_EARS] boot wiggle — back to centre (90°)");
    __move_both_blocking(SERVO_360_ANGLE_CENTER, SERVO_360_ANGLE_CENTER,
                         SERVO_360_SPEED_FAST_DPS);

    s_initialized    = true;
    s_current_pose   = POSE_NORMAL;
    s_move_counter   = 0;

    PR_NOTICE("[SERVO_EARS] init complete — ready for emotion events");
    return OPRT_OK;
}

int servo_ears_set_emotion(const char *emotion_name)
{
    if (!s_initialized) return OPRT_COM_ERROR;
    if (!emotion_name)  return OPRT_INVALID_PARM;

    /* Look up pose family */
    servo_pose_family_t family;
    (void)__lookup_pose(emotion_name, &family);

    /* Debounce: skip if same family as current */
    if (family == s_current_pose && family != POSE_NORMAL) {
        return OPRT_OK;
    }
    s_current_pose = family;

    const servo_pose_t *pose = &s_pose_config[family];

    /* NORMAL pose may perform periodic end-stop calibration, but only for
     * mechanisms that explicitly enable it. Free-spinning 360-degree
     * servos do not have a detectable zero position. */
    if (family == POSE_NORMAL) {
        s_move_counter++;
#if defined(CONFIG_SERVO_EARS_AUTO_CALIBRATE) && (CONFIG_SERVO_EARS_AUTO_CALIBRATE == 1)
        if (s_move_counter >= RECALIBRATE_INTERVAL) {
            servo_ears_calibrate();
            s_move_counter = 0;
        }
#endif
    }

    /* ---- Non-blocking fire-and-forget ---
     * Start both servos now, arm a one-shot timer for the stop.
     * The timer callback drives the swing state machine.
     * The caller (display thread) returns immediately so LVGL
     * can render the GIF in parallel. */
    s_pending_pose = pose;
    s_move_state   = MOVE_ST_MAIN_MOVE;
    s_swing_remaining = 0;

    __start_async_step(pose->left_angle, pose->right_angle, pose->speed_dps);

    return OPRT_OK;
}

int servo_ears_calibrate(void)
{
    if (!s_initialized) return OPRT_COM_ERROR;

    int rt;
    rt = servo_360_calibrate(&s_left_ear);
    if (rt != OPRT_OK) return rt;

    rt = servo_360_calibrate(&s_right_ear);
    if (rt != OPRT_OK) return rt;

    /* Return to centre in parallel (blocking — called synchronously) */
    __move_both_blocking(SERVO_360_ANGLE_CENTER, SERVO_360_ANGLE_CENTER,
                         SERVO_360_SPEED_SLOW_DPS);

    s_current_pose = POSE_NORMAL;
    s_move_counter = 0;

    return OPRT_OK;
}

int servo_ears_reset(void)
{
    if (!s_initialized) return OPRT_COM_ERROR;

    servo_360_stop(&s_left_ear);
    servo_360_stop(&s_right_ear);

    servo_360_move_to(&s_left_ear,  SERVO_360_ANGLE_CENTER,
                      SERVO_360_SPEED_SLOW_DPS);
    servo_360_move_to(&s_right_ear, SERVO_360_ANGLE_CENTER,
                      SERVO_360_SPEED_SLOW_DPS);

    s_current_pose = POSE_NORMAL;
    return OPRT_OK;
}
