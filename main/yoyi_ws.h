#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "app_config.h"
#include "cJSON.h"
#include "esp_err.h"

#define YOYI_DEVICE_ID_LEN 12

typedef struct {
    void (*on_glucose)(int sgv, int64_t date_ms, const char *direction,
                       int64_t server_time_ms, bool units_known, bool units_mgdl);
    void (*on_no_glucose)(bool units_known, bool units_mgdl);
    void (*on_remote_config)(uint32_t rev, const cJSON *config_obj);
    void (*on_cmd)(const char *cmd, int minutes);
    void (*on_device_deleted)(void);
    bool (*should_stop)(void);
} yoyi_ws_callbacks_t;

/**
 * Populate out with the 12-char lowercase hex Wi-Fi STA MAC address (e.g. "3c0f02bbd274").
 */
void yoyi_ws_get_device_id(char *out, size_t out_size);

/**
 * Run one blocking single-connection WSS session against YOYI `/ws?token=...&client=suger_rgb`.
 * Returns:
 * - ESP_OK: stopped gracefully via callbacks->should_stop()
 * - ESP_ERR_NOT_ALLOWED: token revoked/unauthorized (HTTP 401 or WS close 4001) -> stop retrying WS
 * - ESP_ERR_NOT_FOUND: device removed on YOYI (WS close 4003) -> caller may back off & reset remote_rev
 * - Other errors: transient disconnect -> caller should reconnect with backoff
 */
esp_err_t yoyi_ws_run_session(const app_config_t *config, const yoyi_ws_callbacks_t *callbacks);
