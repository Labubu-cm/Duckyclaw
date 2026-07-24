# 双 360°舵机与 emotion GIF 动作映射

本项目使用的是 360°连续旋转舵机。PWM 脉宽控制方向和速度，无法像位置舵机一样直接读取绝对角度；驱动通过运行时间维护 0–180°逻辑姿态。0°表示后垂，90°表示中位，180°表示前倾。两个舵机应使用独立 5V/2A 供电，并与主板共地。

默认接线：左舵机 GPIO36/PWM4，右舵机 GPIO34/PWM3。

自由旋转机构上电前应手动摆到中位；只有安装了安全机械限位时，才应启用 `SERVO_EARS_AUTO_CALIBRATE`。

| emotion GIF | 动作家族 | 左舵机 | 右舵机 | 双舵机互动效果 |
|---|---|---:|---:|---|
| `BLINK` `NEUTRAL` `EMBARRASSED` | NORMAL | 90° | 90° | 同步回中并保持 |
| `HAPPY` `LAUGHING` `FUNNY` `LOVING` `KISSY` `COOL` `CONFIDENT` `RELAXED` `DELICIOUS` `SILLY` `WINK` `WAKEUP` | HAPPY | 120° | 120° | 同步前倾，随后同向轻摆 1 次 |
| `SAD` `FEARFUL` `DISAPPOINTED` `CRYING` `SLEEP` | SAD | 40° | 40° | 同步慢速下垂 |
| `ANGRY` `ANNOYED` | ANGRY | 160° | 160° | 快速前倾，左右反向颤动 3 次 |
| `SURPRISE` `SHOCKED` | SURPRISE | 160° | 160° | 同步快速弹起并保持 |
| `THINKING` `CONFUSED` | THINKING | 120° | 60° | 一前一后形成歪头思考 |
| `LEFT` | LOOK_LEFT | 60° | 120° | 镜像向左偏转 |
| `RIGHT` | LOOK_RIGHT | 120° | 60° | 镜像向右偏转 |

LCD GIF 与舵机均消费 `TY_DISPLAY_TP_EMOTION` 消息。GIF 先切换，舵机动作随后异步启动，因此界面不会被动作时长阻塞。
