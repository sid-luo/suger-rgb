#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

typedef struct {
    int glucose_mgdl;
    int64_t timestamp_ms;
    int age_minutes;
    bool age_known;
    bool stale;
    bool units_known;
    bool units_mgdl;
    bool is_yoyi;
    char direction[24];
} nightscout_reading_t;

/**
 * Normalize user-entered YOYI / Nightscout URL.
 * Supports plain domains ("cgm.example.com", "https://cgm.example.com")
 * as well as dedicated token links ("https://cgm.example.com/?token=xxx").
 */
esp_err_t nightscout_normalize_base_url(const char *input, char *output, size_t output_size,
                                        char *error_message, size_t error_message_size);

/**
 * Split a normalized URL into clean base_url (no trailing slash, no query) and optional token.
 */
void nightscout_split_url(const char *stored_url,
                          char *base_url, size_t base_url_size,
                          char *token, size_t token_size);

esp_err_t nightscout_fetch_latest(const char *stored_url, nightscout_reading_t *reading,
                                  char *error_message, size_t error_message_size);

/**
 * Update the cached server UTC epoch (used by WebSocket real-time updates to keep
 * day/night schedule and 10-minute staleness checks accurate).
 */
void nightscout_update_server_time_ms(int64_t epoch_ms);

/**
 * Return the current estimated UTC epoch in milliseconds based on the last
 * synced YOYI / Nightscout server time.
 */
bool nightscout_get_server_now_ms(int64_t *server_now_ms);

/**
 * Return whether the last status check identified the server as YOYI ("name": "yoyi").
 */
bool nightscout_is_yoyi_server(void);
