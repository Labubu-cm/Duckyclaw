#include "tuya_cloud_types.h"

/* Only compile simple display when NOT using display2 WeChat UI */
#if !defined(ENABLE_CHAT_DISPLAY2) || (ENABLE_CHAT_DISPLAY2 != 1)

#include "app_display_simple.h"
#include "tftlcd.h"
#include "tal_api.h"

static char sg_line1_buf[32];
static char sg_line2_buf[32];

void app_display_init(void)
{
    tdd_disp_atk_tftlcd_register();
    tftlcd_clear(WHITE);

    tftlcd_show_string(10, 10, 220, 16, 16, "ChatBot Ready", BLUE);
    tftlcd_show_string(10, 40, 220, 16, 16, "T5AI MINI Board", BLACK);
}

void app_display_show_title(const char *title)
{
    tftlcd_fill_rect(0, 0, 240, 20, BLUE);
    tftlcd_show_string(5, 2, 230, 16, 16, (char *)title, WHITE);
}

void app_display_show_status(const char *line1, const char *line2)
{
    tftlcd_fill_rect(0, 100, 240, 48, WHITE);
    tftlcd_show_string(10, 100, 220, 16, 16, (char *)line1, BLACK);
    if (line2) {
        tftlcd_show_string(10, 120, 220, 16, 16, (char *)line2, BLACK);
    }
}

void app_display_show_network(int connected, int rssi)
{
    snprintf(sg_line1_buf, sizeof(sg_line1_buf), "WiFi: %s", connected ? "OK" : "Down");
    snprintf(sg_line2_buf, sizeof(sg_line2_buf), "RSSI: %d dBm", rssi);

    tftlcd_fill_rect(0, 22, 240, 40, WHITE);
    tftlcd_show_string(10, 24, 220, 16, 16, sg_line1_buf, connected ? GREEN : RED);
    tftlcd_show_string(10, 44, 220, 16, 16, sg_line2_buf, BLACK);
}

void app_display_show_volume(uint8_t vol)
{
    snprintf(sg_line1_buf, sizeof(sg_line1_buf), "Volume: %d%%", vol);

    tftlcd_fill_rect(0, 280, 240, 40, WHITE);
    tftlcd_show_string(10, 280, 220, 16, 16, sg_line1_buf, BLACK);
    tftlcd_draw_hline(10, 298, (uint16_t)(vol * 220 / 100), BLUE);
}

#endif /* !ENABLE_CHAT_DISPLAY2 */
