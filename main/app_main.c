#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "app_config.h"
#include "cJSON.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led_controller.h"
#include "network_manager.h"
#include "nightscout.h"
#include "nvs_flash.h"
#include "portal.h"
#include "yoyi_ws.h"

#define BOOT_BUTTON_GPIO       GPIO_NUM_9
#define BOOT_HOLD_MS           5000
#define BUTTON_DEBOUNCE_MS     40
#define SHORT_PRESS_MAX_MS     900
#define NIGHTSCOUT_POLL_MS     60000

static const char *TAG = "suger_rgb";
static app_config_t s_config;
static volatile bool s_config_mode;
static volatile bool s_have_reading;

static void apply_current_preferences_to_leds(void)
{
    led_matrix_settings_t matrix_settings = {
        .display_style = s_config.display_style,
        .unit_mode = s_config.unit_mode,
        .scene_enabled = s_config.scene_enabled,
        .day_snooze_min = s_config.day_snooze_min,
        .night_enabled = s_config.night_enabled,
        .night_start_min = s_config.night_start_min,
        .night_end_min = s_config.night_end_min,
        .night_snooze_min = s_config.night_snooze_min,
        .tz_offset_min = s_config.tz_offset_min,
    };
    led_controller_apply_matrix_settings(&matrix_settings);
}

static esp_err_t enter_config_mode(void)
{
    if (s_config_mode) {
        return ESP_OK;
    }

    s_config_mode = true;
    led_controller_show_config();
    esp_err_t err = network_manager_start_config_ap();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Could not start configuration AP: %s", esp_err_to_name(err));
        s_config_mode = false;
        return err;
    }
    err = portal_start(&s_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Could not start configuration page: %s", esp_err_to_name(err));
        s_config_mode = false;
        return err;
    }

    ESP_LOGI(TAG, "Configuration mode: connect to open network %s",
             network_manager_ap_ssid());
    return ESP_OK;
}

static void forced_restore_after_release(void)
{
    ESP_LOGW(TAG, "Forced restore requested; waiting for feedback animation");
    led_controller_wait_reset_feedback(6000);

    esp_err_t err = app_config_clear_connection();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Could not clear connection settings: %s", esp_err_to_name(err));
    } else {
        ESP_LOGI(TAG, "Wi-Fi and YOYI / Nightscout settings cleared; preferences preserved");
    }

    while (gpio_get_level(BOOT_BUTTON_GPIO) == 0) {
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    vTaskDelay(pdMS_TO_TICKS(150));
    esp_restart();
}

static void persist_display_style_if_changed(bool changed, uint8_t new_style)
{
    if (!changed) return;
    s_config.display_style = new_style;
    esp_err_t err = app_config_save_display_style(new_style);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Could not persist style %u: %s", new_style, esp_err_to_name(err));
    } else {
        ESP_LOGI(TAG, "Display style saved: %u", new_style + 1);
    }
}

static void boot_button_task(void *arg)
{
    (void)arg;
    bool last_raw_pressed = false;
    bool stable_pressed = false;
    bool hold_triggered = false;
    bool reset_armed = false;
    int64_t raw_changed_us = esp_timer_get_time();
    int64_t pressed_since_us = 0;

    while (true) {
        bool raw_pressed = gpio_get_level(BOOT_BUTTON_GPIO) == 0;
        int64_t now_us = esp_timer_get_time();

        if (raw_pressed != last_raw_pressed) {
            last_raw_pressed = raw_pressed;
            raw_changed_us = now_us;
        }

        if (raw_pressed != stable_pressed &&
            now_us - raw_changed_us >= BUTTON_DEBOUNCE_MS * 1000LL) {
            stable_pressed = raw_pressed;
            if (stable_pressed) {
                pressed_since_us = now_us;
                hold_triggered = false;
                reset_armed = false;
            } else {
                int64_t held_us = pressed_since_us > 0 ? (now_us - pressed_since_us) : 0;
                if (reset_armed) {
                    forced_restore_after_release();
                } else if (!hold_triggered && !s_config_mode &&
                           held_us > 0 && held_us < SHORT_PRESS_MAX_MS * 1000LL) {
                    bool changed = false;
                    uint8_t new_style = 0;
                    ESP_LOGI(TAG, "Function button short press");
                    led_controller_handle_short_press(&changed, &new_style);
                    persist_display_style_if_changed(changed, new_style);
                }
                pressed_since_us = 0;
                hold_triggered = false;
                reset_armed = false;
            }
        }

        if (stable_pressed && !hold_triggered && pressed_since_us > 0 &&
            now_us - pressed_since_us >= BOOT_HOLD_MS * 1000LL) {
            hold_triggered = true;
            if (!s_config_mode) {
                ESP_LOGI(TAG, "Function button long press: entering configuration mode");
                enter_config_mode();
            } else {
                ESP_LOGW(TAG, "Function button long press in config mode: forced restore armed");
                reset_armed = true;
                led_controller_start_reset_feedback();
            }
        }

        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

// =========================================================================
// YOYI WebSocket 实时回调
// =========================================================================
static void on_ws_glucose(int sgv, int64_t date_ms, const char *direction,
                          int64_t server_time_ms, bool units_known, bool units_mgdl)
{
    if (s_config_mode) return;
    s_have_reading = true;
    if (units_known) {
        led_controller_set_server_units(true, units_mgdl);
    }
    bool stale = false;
    if (server_time_ms > 0 && date_ms > 0) {
        stale = (server_time_ms - date_ms) >= (10LL * 60LL * 1000LL);
    }
    led_controller_show_glucose(sgv, date_ms, direction, stale);
    ESP_LOGI(TAG, "YOYI WS glucose: %d mg/dL, dir=%s%s", sgv, direction, stale ? " (stale)" : "");
}

static void on_ws_remote_config(uint32_t rev, const cJSON *cfg)
{
    if (s_config_mode || cfg == NULL) return;
    if (rev <= s_config.remote_rev) {
        ESP_LOGI(TAG, "Ignoring stale/duplicate remote config rev=%lu (local=%lu)",
                 (unsigned long)rev, (unsigned long)s_config.remote_rev);
        return;
    }

    cJSON *item = cJSON_GetObjectItemCaseSensitive(cfg, "displayStyle");
    if (cJSON_IsNumber(item) && item->valueint >= 0 && item->valueint < APP_STYLE_COUNT) {
        s_config.display_style = (uint8_t)item->valueint;
    }
    item = cJSON_GetObjectItemCaseSensitive(cfg, "unitMode");
    if (cJSON_IsNumber(item) && item->valueint >= APP_UNIT_AUTO && item->valueint <= APP_UNIT_MGDL) {
        s_config.unit_mode = (uint8_t)item->valueint;
    }
    item = cJSON_GetObjectItemCaseSensitive(cfg, "sceneEnabled");
    if (cJSON_IsBool(item)) {
        s_config.scene_enabled = cJSON_IsTrue(item);
    }
    item = cJSON_GetObjectItemCaseSensitive(cfg, "daySnoozeMin");
    if (cJSON_IsNumber(item) &&
        (item->valueint == 10 || item->valueint == 15 || item->valueint == 30)) {
        s_config.day_snooze_min = (uint8_t)item->valueint;
    }
    item = cJSON_GetObjectItemCaseSensitive(cfg, "nightEnabled");
    if (cJSON_IsBool(item)) {
        s_config.night_enabled = cJSON_IsTrue(item);
    }
    item = cJSON_GetObjectItemCaseSensitive(cfg, "nightStartMin");
    if (cJSON_IsNumber(item) && item->valueint >= 0 && item->valueint < 1440) {
        s_config.night_start_min = (uint16_t)item->valueint;
    }
    item = cJSON_GetObjectItemCaseSensitive(cfg, "nightEndMin");
    if (cJSON_IsNumber(item) && item->valueint >= 0 && item->valueint < 1440) {
        s_config.night_end_min = (uint16_t)item->valueint;
    }
    item = cJSON_GetObjectItemCaseSensitive(cfg, "nightSnoozeMin");
    if (cJSON_IsNumber(item) &&
        (item->valueint == 15 || item->valueint == 30 ||
         item->valueint == 45 || item->valueint == 60)) {
        s_config.night_snooze_min = (uint8_t)item->valueint;
    }
    item = cJSON_GetObjectItemCaseSensitive(cfg, "tzOffsetMin");
    if (cJSON_IsNumber(item) && item->valueint >= -720 && item->valueint <= 840) {
        s_config.tz_offset_min = (int16_t)item->valueint;
    }
    s_config.day_alert_only = true;
    s_config.night_behavior = APP_NIGHT_ALERT_ONLY;

    s_config.remote_rev = rev;
    apply_current_preferences_to_leds();
    esp_err_t err = app_config_save_remote_preferences(&s_config);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Failed to persist remote config rev=%lu: %s",
                 (unsigned long)rev, esp_err_to_name(err));
    } else {
        ESP_LOGI(TAG, "Applied and saved YOYI remote config rev=%lu", (unsigned long)rev);
    }
}

static void on_ws_cmd(const char *cmd, int minutes)
{
    if (s_config_mode || cmd == NULL) return;
    if (strcmp(cmd, "identify") == 0) {
        led_controller_start_identify();
    } else if (strcmp(cmd, "snooze") == 0) {
        led_controller_remote_snooze(minutes > 0 ? (uint16_t)minutes : 0);
    } else if (strcmp(cmd, "unsnooze") == 0) {
        led_controller_remote_unsnooze();
    } else {
        ESP_LOGW(TAG, "Unknown YOYI remote cmd: %s", cmd);
    }
}

static void on_ws_no_glucose(bool units_known, bool units_mgdl)
{
    if (s_config_mode) return;
    if (units_known) {
        led_controller_set_server_units(true, units_mgdl);
    }
    if (!s_have_reading) {
        led_controller_show_no_data();
    }
}

static void on_ws_device_deleted(void)
{
    ESP_LOGW(TAG, "Device removed from YOYI manager; clearing local remote_rev");
    s_config.remote_rev = 0;
    app_config_save_remote_preferences(&s_config);
}

static bool ws_should_stop(void)
{
    return s_config_mode || network_manager_wait_connected(0) != ESP_OK;
}

static bool do_http_poll_once(bool *out_is_yoyi)
{
    nightscout_reading_t reading;
    char error_message[160];
    esp_err_t err = nightscout_fetch_latest(s_config.nightscout_url, &reading,
                                            error_message, sizeof(error_message));
    if (err == ESP_OK) {
        s_have_reading = true;
        if (out_is_yoyi != NULL) *out_is_yoyi = reading.is_yoyi;
        if (reading.units_known) {
            led_controller_set_server_units(true, reading.units_mgdl);
        }
        led_controller_show_glucose(reading.glucose_mgdl, reading.timestamp_ms,
                                    reading.direction, reading.stale);
        ESP_LOGI(TAG, "HTTP glucose: %d mg/dL, dir=%s%s%s",
                 reading.glucose_mgdl, reading.direction,
                 reading.stale ? " (stale)" : "",
                 reading.is_yoyi ? " [YOYI]" : "");
        return true;
    }

    ESP_LOGW(TAG, "HTTP glucose update failed: %s", error_message);
    if (!s_have_reading) {
        led_controller_show_no_data();
    }
    return false;
}

static void sleep_interruptible_ms(int total_ms)
{
    for (int elapsed = 0; elapsed < total_ms; elapsed += 250) {
        vTaskDelay(pdMS_TO_TICKS(250));
        if (s_config_mode) break;
    }
}

static void cloud_sync_task(void *arg)
{
    (void)arg;
    char token[APP_TOKEN_MAX_LEN + 1];
    nightscout_split_url(s_config.nightscout_url, NULL, 0, token, sizeof(token));
    bool has_token = token[0] != '\0';
    bool is_yoyi = false;
    bool probed = false;
    bool ws_disabled = false;
    int ws_backoff_idx = 0;
    int64_t ws_down_since_us = 0;
    int64_t last_http_fallback_us = 0;
    static const int k_ws_backoff_ms[] = {5000, 15000, 30000, 60000};

    yoyi_ws_callbacks_t ws_cb = {
        .on_glucose = on_ws_glucose,
        .on_no_glucose = on_ws_no_glucose,
        .on_remote_config = on_ws_remote_config,
        .on_cmd = on_ws_cmd,
        .on_device_deleted = on_ws_device_deleted,
        .should_stop = ws_should_stop,
    };

    while (true) {
        if (s_config_mode) {
            vTaskDelay(pdMS_TO_TICKS(250));
            continue;
        }

        if (network_manager_wait_connected(10000) != ESP_OK) {
            if (!s_have_reading) {
                led_controller_show_no_data();
            }
            continue;
        }

        // First boot probe: fetch initial reading + detect whether server is YOYI ("name": "yoyi")
        if (!probed) {
            if (do_http_poll_once(&is_yoyi)) {
                probed = true;
                last_http_fallback_us = esp_timer_get_time();
                if (is_yoyi && has_token) {
                    ESP_LOGI(TAG, "YOYI + token detected; enabling real-time WebSocket link");
                }
            } else {
                sleep_interruptible_ms(10000);
                continue;
            }
        }

        // Real-time YOYI WebSocket mode (single TLS connection; HTTP polling paused while connected)
        if (is_yoyi && has_token && !ws_disabled) {
            int64_t start_us = esp_timer_get_time();
            esp_err_t ws_err = yoyi_ws_run_session(&s_config, &ws_cb);
            if (s_config_mode) {
                continue;
            }
            if (ws_err == ESP_ERR_NOT_ALLOWED) {
                ESP_LOGE(TAG, "YOYI WS auth rejected/revoked (401/4001); stopping WS retries until reconfigured");
                ws_disabled = true;
                continue;
            }
            if (ws_err == ESP_ERR_NOT_FOUND) {
                ESP_LOGW(TAG, "YOYI device deleted (4003); stopping WS retries until reboot or reconfigure");
                ws_disabled = true;
                continue;
            }
            int64_t now_us = esp_timer_get_time();
            if (now_us - start_us > 60LL * 1000000LL) {
                ws_backoff_idx = 0;
                ws_down_since_us = now_us;
            } else if (ws_down_since_us == 0) {
                ws_down_since_us = now_us;
            }

            // Fallback to 60s HTTPS polling if WebSocket stays down >= 30s
            if ((now_us - ws_down_since_us) >= 30LL * 1000000LL &&
                (now_us - last_http_fallback_us) >= (int64_t)NIGHTSCOUT_POLL_MS * 1000LL) {
                ESP_LOGW(TAG, "WS down >=30s (%s); running HTTP fallback poll",
                         esp_err_to_name(ws_err));
                do_http_poll_once(NULL);
                last_http_fallback_us = esp_timer_get_time();
            }

            int delay_ms = k_ws_backoff_ms[ws_backoff_idx];
            if (ws_backoff_idx < (int)(sizeof(k_ws_backoff_ms) / sizeof(k_ws_backoff_ms[0])) - 1) {
                ws_backoff_idx++;
            }
            sleep_interruptible_ms(delay_ms);
            continue;
        }

        // Standard Nightscout or anonymous YOYI: 60s HTTPS polling
        sleep_interruptible_ms(NIGHTSCOUT_POLL_MS);
        if (!s_config_mode && network_manager_wait_connected(5000) == ESP_OK) {
            do_http_poll_once(NULL);
        }
    }
}

void app_main(void)
{
    esp_err_t nvs_err = nvs_flash_init();
    if (nvs_err == ESP_ERR_NVS_NO_FREE_PAGES || nvs_err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        nvs_err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(nvs_err);
    ESP_ERROR_CHECK(app_config_load(&s_config));

    char device_id[YOYI_DEVICE_ID_LEN + 1];
    yoyi_ws_get_device_id(device_id, sizeof(device_id));
    ESP_LOGI(TAG, "Starting Suger RGB (%s v%s, id=%s, remote_rev=%lu)",
             SUGER_VARIANT_NAME, SUGER_FW_VERSION, device_id,
             (unsigned long)s_config.remote_rev);

    ESP_ERROR_CHECK(led_controller_init(s_config.led_count));
    apply_current_preferences_to_leds();
    led_controller_show_no_data();
    ESP_ERROR_CHECK(network_manager_init());

    gpio_config_t button_config = {
        .pin_bit_mask = 1ULL << BOOT_BUTTON_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&button_config));
    xTaskCreate(boot_button_task, "boot_button", 3072, NULL, 6, NULL);

    if (s_config.complete) {
        ESP_LOGI(TAG, "Stored configuration found; connecting to Wi-Fi");
        ESP_ERROR_CHECK(network_manager_start_normal(&s_config));
        xTaskCreate(cloud_sync_task, "cloud_sync", 10240, NULL, 4, NULL);
    } else {
        ESP_LOGI(TAG, "No complete configuration found; starting pairing mode");
        s_config_mode = false;
        ESP_ERROR_CHECK(enter_config_mode());
    }
}
