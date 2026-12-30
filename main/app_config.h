#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "sdkconfig.h"

#define SUGER_FW_VERSION                "2.0.0"

// YOYI 实时联动协议中的设备形态标识（保持 "matrix8x8" 以兼容 YOYI 服务端）
#define SUGER_VARIANT_NAME              "matrix8x8"
#define APP_MATRIX_LED_COUNT            64
#define APP_DEFAULT_LED_COUNT           APP_MATRIX_LED_COUNT
#define APP_MAX_LED_COUNT               APP_MATRIX_LED_COUNT

#define APP_SSID_MAX_LEN                32
#define APP_WIFI_PASSWORD_MAX_LEN       64
#define APP_NIGHTSCOUT_URL_MAX_LEN      256
#define APP_TOKEN_MAX_LEN               128

#define APP_DEFAULT_DAY_SNOOZE_MIN      15
#define APP_DEFAULT_NIGHT_SNOOZE_MIN    30
#define APP_DEFAULT_NIGHT_START_MIN     (22 * 60 + 30)
#define APP_DEFAULT_NIGHT_END_MIN       (7 * 60 + 30)
#define APP_DEFAULT_TZ_OFFSET_MIN       480

// 三种常显样式（关闭勿扰模式时，短按功能键在 0 -> 1 -> 2 间循环秒切）
typedef enum {
    APP_STYLE_AMBIENT = 0, // 全亮氛围灯
    APP_STYLE_ARROW = 1,   // 极简趋势大箭头
    APP_STYLE_DIGITS = 2,  // 智能像素数字（出厂默认）
    APP_STYLE_COUNT = 3,
} app_display_style_t;

// 保留枚举以便与 YOYI 协议字段兼容（勿扰模式下夜间固定为仅高/低血糖亮醒目纯色）
typedef enum {
    APP_NIGHT_ALWAYS_ON = 0,
    APP_NIGHT_ALERT_ONLY = 1,
} app_night_behavior_t;

typedef enum {
    APP_UNIT_AUTO = 0, // 自动跟随 YOYI / Nightscout（未识别时默认 mmol/L）
    APP_UNIT_MMOL = 1, // 强制 mmol/L
    APP_UNIT_MGDL = 2, // 强制 mg/dL
} app_unit_mode_t;

typedef struct {
    bool complete;
    char ssid[APP_SSID_MAX_LEN + 1];
    char password[APP_WIFI_PASSWORD_MAX_LEN + 1];
    char nightscout_url[APP_NIGHTSCOUT_URL_MAX_LEN + 1];

    uint16_t led_count;          // 固定 64 颗（8x8 像素矩阵）
    uint8_t display_style;       // app_display_style_t (0..2)
    uint8_t unit_mode;           // app_unit_mode_t
    bool scene_enabled;          // 勿扰模式总开关：false=常显；true=正常黑屏，仅高/低血糖亮灯
    bool day_alert_only;         // YOYI 协议兼容字段（勿扰模式下为 true）
    uint8_t day_snooze_min;      // 勿扰暂息时长（10 / 15 / 30，默认 15）
    bool night_enabled;          // 夜间勿扰开关：夜间时段高/低血糖切换为整屏醒目纯色
    uint16_t night_start_min;    // 0..1439 (默认 22:30)
    uint16_t night_end_min;      // 0..1439 (默认 07:30)
    uint8_t night_behavior;      // YOYI 协议兼容字段（默认 APP_NIGHT_ALERT_ONLY）
    uint8_t night_snooze_min;    // 夜间暂息时长（15 / 30 / 45 / 60，默认 30）
    int16_t tz_offset_min;       // 相对 UTC 本地分钟偏移（默认 +480）

    // YOYI 云端远程同步版本号（防本地按键与云端冲突）
    uint32_t remote_rev;
} app_config_t;

esp_err_t app_config_load(app_config_t *config);
esp_err_t app_config_save(const app_config_t *config);
esp_err_t app_config_save_display_style(uint8_t display_style);
esp_err_t app_config_save_remote_preferences(const app_config_t *config);

/**
 * Clear Wi-Fi, YOYI / Nightscout connection settings, and remote_rev while preserving local preferences.
 */
esp_err_t app_config_clear_connection(void);
