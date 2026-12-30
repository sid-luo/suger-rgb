#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "app_config.h"
#include "esp_err.h"

#define LED_DATA_GPIO 4

typedef struct {
    uint8_t display_style;    // APP_STYLE_AMBIENT..DIGITS (0..2)
    uint8_t unit_mode;        // APP_UNIT_AUTO / MMOL / MGDL
    bool scene_enabled;       // 勿扰模式开关：false=常显；true=正常黑屏，仅高/低血糖亮灯
    uint8_t day_snooze_min;   // 勿扰暂息时长（10/15/30）
    bool night_enabled;       // 夜间勿扰开关（夜间高/低血糖切换为醒目整屏纯色）
    uint16_t night_start_min; // 0..1439
    uint16_t night_end_min;   // 0..1439
    uint8_t night_snooze_min; // 夜间暂息时长（15/30/45/60）
    int16_t tz_offset_min;    // -720..+840
} led_matrix_settings_t;

esp_err_t led_controller_init(uint16_t led_count);

void led_controller_apply_matrix_settings(const led_matrix_settings_t *settings);

void led_controller_set_display_style(uint8_t display_style);
uint8_t led_controller_get_display_style(void);
void led_controller_set_server_units(bool units_known, bool units_mgdl);

void led_controller_handle_short_press(bool *style_changed, uint8_t *new_style);

/** YOYI 远程指令：4 秒醒目白光闪烁定位 */
void led_controller_start_identify(void);

/** YOYI 远程指令：临时静音指定分钟（0 表示采用当前默认静音时长） */
void led_controller_remote_snooze(uint16_t minutes);

/** YOYI 远程指令：立即解除静音恢复显示 */
void led_controller_remote_unsnooze(void);

void led_controller_show_config(void);
void led_controller_show_no_data(void);
void led_controller_show_glucose(int glucose_mgdl, int64_t sample_timestamp_ms,
                                 const char *direction, bool reported_stale);

/** Start three slow white pulses used to acknowledge a forced reset. */
void led_controller_start_reset_feedback(void);

/** Wait until the reset feedback animation has completed. */
bool led_controller_wait_reset_feedback(uint32_t timeout_ms);
