#include "nightscout.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app_config.h"
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"

#define HTTP_RESPONSE_CAPACITY   4096
#define STATUS_RESPONSE_CAPACITY 4096
#define NIGHTSCOUT_ENTRIES_PATH  "/api/v1/entries/sgv.json?count=2"
#define NIGHTSCOUT_STATUS_PATH   "/api/v1/status.json"
#define SERVER_TIME_REFRESH_US   (15LL * 60LL * 1000000LL)

typedef struct {
    char *data;
    size_t capacity;
    size_t length;
    bool overflow;
} http_response_t;

static const char *TAG = "nightscout";
static portMUX_TYPE s_sync_lock = portMUX_INITIALIZER_UNLOCKED;
static char s_server_time_base_url[APP_NIGHTSCOUT_URL_MAX_LEN + 1];
static int64_t s_server_epoch_at_sync_ms;
static int64_t s_server_sync_us;
static bool s_server_units_known;
static bool s_server_units_mgdl;
static bool s_server_is_yoyi;

static void set_error(char *output, size_t output_size, const char *message)
{
    if (output != NULL && output_size > 0) {
        strlcpy(output, message, output_size);
    }
}

static esp_err_t http_event_handler(esp_http_client_event_t *event)
{
    if (event->event_id != HTTP_EVENT_ON_DATA || event->data_len <= 0) {
        return ESP_OK;
    }
    http_response_t *response = event->user_data;
    if (response == NULL) {
        return ESP_OK;
    }
    if (response->data == NULL || response->capacity == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    size_t available = response->capacity - 1 - response->length;
    size_t copy_length = (size_t)event->data_len < available
                             ? (size_t)event->data_len
                             : available;
    if (copy_length > 0) {
        memcpy(response->data + response->length, event->data, copy_length);
        response->length += copy_length;
    }
    response->data[response->length] = '\0';
    if (copy_length < (size_t)event->data_len) {
        response->overflow = true;
    }
    return ESP_OK;
}

static esp_err_t https_get(const char *url, http_response_t *response, int *status,
                           char *error_message, size_t error_message_size)
{
    if (response == NULL || response->data == NULL || response->capacity < 2 ||
        status == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    response->length = 0;
    response->overflow = false;
    response->data[0] = '\0';
    esp_http_client_config_t client_config = {
        .url = url,
        .event_handler = http_event_handler,
        .user_data = response,
        .timeout_ms = 10000,
        .buffer_size = 1024,
        .buffer_size_tx = 512,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .max_redirection_count = 3,
    };

    esp_http_client_handle_t client = esp_http_client_init(&client_config);
    if (client == NULL) {
        set_error(error_message, error_message_size, "无法创建 HTTPS 请求");
        return ESP_ERR_NO_MEM;
    }
    esp_http_client_set_header(client, "Accept", "application/json");

    esp_err_t err = esp_http_client_perform(client);
    *status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);

    if (err != ESP_OK) {
        ESP_LOGW(TAG, "HTTPS request failed: %s", esp_err_to_name(err));
        set_error(error_message, error_message_size,
                  err == ESP_ERR_HTTP_CONNECT ? "Nightscout 连接失败，请检查域名和 HTTPS 证书" :
                                                "Nightscout 请求超时或网络异常");
    }
    return err;
}

static esp_err_t check_http_status(int status, char *error_message,
                                   size_t error_message_size)
{
    if (status == 401 || status == 403) {
        set_error(error_message, error_message_size,
                  "这个 Nightscout 不允许匿名读取（HTTP 401/403）");
        return ESP_ERR_NOT_ALLOWED;
    }
    if (status == 404) {
        set_error(error_message, error_message_size, "地址可以访问，但没有找到 Nightscout API");
        return ESP_ERR_NOT_FOUND;
    }
    if (status < 200 || status >= 300) {
        if (error_message != NULL && error_message_size > 0) {
            snprintf(error_message, error_message_size, "Nightscout 返回 HTTP %d", status);
        }
        return ESP_FAIL;
    }
    return ESP_OK;
}

static void parse_units_hint(const char *json_prefix, bool *units_known, bool *units_mgdl)
{
    if (json_prefix == NULL) {
        return;
    }
    const char *key = strstr(json_prefix, "\"units\"");
    if (key == NULL) {
        return;
    }
    const char *colon = strchr(key + 7, ':');
    if (colon == NULL) {
        return;
    }
    const char *p = colon + 1;
    while (*p != '\0' && (isspace((unsigned char)*p) || *p == '"')) {
        ++p;
    }
    if (strncasecmp(p, "mmol", 4) == 0) {
        *units_known = true;
        *units_mgdl = false;
    } else if (strncasecmp(p, "mg", 2) == 0) {
        *units_known = true;
        *units_mgdl = true;
    }
}

static bool parse_is_yoyi_hint(const char *json_prefix)
{
    if (json_prefix == NULL) {
        return false;
    }
    const char *p = json_prefix;
    while ((p = strstr(p, "\"name\"")) != NULL) {
        const char *colon = p + 6;
        while (*colon != '\0' && isspace((unsigned char)*colon)) {
            ++colon;
        }
        if (*colon == ':') {
            const char *val = colon + 1;
            while (*val != '\0' && isspace((unsigned char)*val)) {
                ++val;
            }
            if (*val == '"') {
                ++val;
                if (strncasecmp(val, "yoyi", 4) == 0 && val[4] == '"') {
                    return true;
                }
            }
        }
        p += 6;
    }
    return false;
}

void nightscout_update_server_time_ms(int64_t epoch_ms)
{
    if (epoch_ms < 100000000000LL) {
        epoch_ms *= 1000;
    }
    if (epoch_ms < 100000000000LL) {
        return;
    }
    int64_t monotonic_us = esp_timer_get_time();
    portENTER_CRITICAL(&s_sync_lock);
    s_server_epoch_at_sync_ms = epoch_ms;
    s_server_sync_us = monotonic_us;
    portEXIT_CRITICAL(&s_sync_lock);
}

bool nightscout_get_server_now_ms(int64_t *server_now_ms)
{
    if (server_now_ms == NULL) {
        return false;
    }
    portENTER_CRITICAL(&s_sync_lock);
    int64_t base_epoch = s_server_epoch_at_sync_ms;
    int64_t sync_us = s_server_sync_us;
    portEXIT_CRITICAL(&s_sync_lock);

    if (base_epoch <= 0) {
        return false;
    }
    int64_t elapsed_us = esp_timer_get_time() - sync_us;
    if (elapsed_us < 0) {
        return false;
    }
    *server_now_ms = base_epoch + elapsed_us / 1000;
    return true;
}

bool nightscout_is_yoyi_server(void)
{
    portENTER_CRITICAL(&s_sync_lock);
    bool is_yoyi = s_server_is_yoyi;
    portEXIT_CRITICAL(&s_sync_lock);
    return is_yoyi;
}

void nightscout_split_url(const char *stored_url,
                          char *base_url, size_t base_url_size,
                          char *token, size_t token_size)
{
    if (base_url != NULL && base_url_size > 0) base_url[0] = '\0';
    if (token != NULL && token_size > 0) token[0] = '\0';
    if (stored_url == NULL) return;

    const char *q = strchr(stored_url, '?');
    if (q == NULL) {
        if (base_url != NULL && base_url_size > 0) {
            strlcpy(base_url, stored_url, base_url_size);
            size_t len = strlen(base_url);
            while (len > 8 && base_url[len - 1] == '/') {
                base_url[--len] = '\0';
            }
        }
        return;
    }

    if (base_url != NULL && base_url_size > 0) {
        size_t blen = (size_t)(q - stored_url);
        if (blen >= base_url_size) blen = base_url_size - 1;
        memcpy(base_url, stored_url, blen);
        base_url[blen] = '\0';
        while (blen > 8 && base_url[blen - 1] == '/') {
            base_url[--blen] = '\0';
        }
    }

    if (token != NULL && token_size > 0) {
        const char *p = q + 1;
        while (*p != '\0') {
            const char *amp = strchr(p, '&');
            size_t seg_len = amp ? (size_t)(amp - p) : strlen(p);
            if (seg_len > 6 && strncasecmp(p, "token=", 6) == 0) {
                size_t tlen = seg_len - 6;
                if (tlen >= token_size) tlen = token_size - 1;
                memcpy(token, p + 6, tlen);
                token[tlen] = '\0';
                break;
            }
            if (amp == NULL) break;
            p = amp + 1;
        }
    }
}

static esp_err_t nightscout_server_now_ms(const char *stored_url, int64_t *server_now_ms,
                                          bool *units_known, bool *units_mgdl, bool *is_yoyi,
                                          char *error_message, size_t error_message_size)
{
    int64_t monotonic_us = esp_timer_get_time();
    portENTER_CRITICAL(&s_sync_lock);
    int64_t elapsed_us = monotonic_us - s_server_sync_us;
    bool cache_hit = s_server_epoch_at_sync_ms > 0 && elapsed_us >= 0 &&
                     elapsed_us < SERVER_TIME_REFRESH_US &&
                     strcmp(stored_url, s_server_time_base_url) == 0;
    int64_t cached_now = s_server_epoch_at_sync_ms + elapsed_us / 1000;
    bool cached_units_known = s_server_units_known;
    bool cached_units_mgdl = s_server_units_mgdl;
    bool cached_is_yoyi = s_server_is_yoyi;
    portEXIT_CRITICAL(&s_sync_lock);

    if (cache_hit) {
        *server_now_ms = cached_now;
        if (units_known != NULL) *units_known = cached_units_known;
        if (units_mgdl != NULL) *units_mgdl = cached_units_mgdl;
        if (is_yoyi != NULL) *is_yoyi = cached_is_yoyi;
        return ESP_OK;
    }

    char base[APP_NIGHTSCOUT_URL_MAX_LEN + 1];
    char token[APP_TOKEN_MAX_LEN + 1];
    nightscout_split_url(stored_url, base, sizeof(base), token, sizeof(token));

    char url[APP_NIGHTSCOUT_URL_MAX_LEN + sizeof(NIGHTSCOUT_STATUS_PATH) + 16];
    int written = token[0] != '\0'
                      ? snprintf(url, sizeof(url), "%s%s?token=%s", base, NIGHTSCOUT_STATUS_PATH, token)
                      : snprintf(url, sizeof(url), "%s%s", base, NIGHTSCOUT_STATUS_PATH);
    if (written < 0 || written >= (int)sizeof(url)) {
        set_error(error_message, error_message_size, "Nightscout 地址太长");
        return ESP_ERR_INVALID_SIZE;
    }

    char *response_data = malloc(STATUS_RESPONSE_CAPACITY);
    if (response_data == NULL) {
        set_error(error_message, error_message_size, "Nightscout 请求失败");
        return ESP_ERR_NO_MEM;
    }
    http_response_t response = {
        .data = response_data,
        .capacity = STATUS_RESPONSE_CAPACITY,
    };
    int status = 0;
    esp_err_t err = https_get(url, &response, &status, error_message, error_message_size);
    if (err != ESP_OK) {
        free(response_data);
        return err;
    }
    err = check_http_status(status, error_message, error_message_size);
    if (err != ESP_OK) {
        free(response_data);
        return err;
    }

    const char *key = strstr(response.data, "\"serverTimeEpoch\"");
    const char *colon = key == NULL ? NULL : strchr(key, ':');
    if (colon == NULL) {
        free(response_data);
        set_error(error_message, error_message_size,
                  "Nightscout 状态接口没有返回 serverTimeEpoch");
        return ESP_ERR_INVALID_RESPONSE;
    }
    char *end = NULL;
    double parsed_epoch = strtod(colon + 1, &end);
    if (end == colon + 1 || parsed_epoch <= 0) {
        free(response_data);
        set_error(error_message, error_message_size,
                  "Nightscout 返回的服务器时间无效");
        return ESP_ERR_INVALID_RESPONSE;
    }

    int64_t epoch_ms = (int64_t)parsed_epoch;
    if (epoch_ms < 100000000000LL) {
        epoch_ms *= 1000;
    }
    if (epoch_ms < 100000000000LL) {
        free(response_data);
        set_error(error_message, error_message_size,
                  "Nightscout 返回的服务器时间无效");
        return ESP_ERR_INVALID_RESPONSE;
    }

    bool parsed_units_known = false;
    bool parsed_units_mgdl = false;
    parse_units_hint(response.data, &parsed_units_known, &parsed_units_mgdl);
    bool parsed_is_yoyi = parse_is_yoyi_hint(response.data);
    free(response_data);

    monotonic_us = esp_timer_get_time();
    portENTER_CRITICAL(&s_sync_lock);
    strlcpy(s_server_time_base_url, stored_url, sizeof(s_server_time_base_url));
    s_server_epoch_at_sync_ms = epoch_ms;
    s_server_sync_us = monotonic_us;
    s_server_units_known = parsed_units_known;
    s_server_units_mgdl = parsed_units_mgdl;
    s_server_is_yoyi = parsed_is_yoyi;
    portEXIT_CRITICAL(&s_sync_lock);

    *server_now_ms = epoch_ms;
    if (units_known != NULL) *units_known = parsed_units_known;
    if (units_mgdl != NULL) *units_mgdl = parsed_units_mgdl;
    if (is_yoyi != NULL) *is_yoyi = parsed_is_yoyi;
    return ESP_OK;
}

esp_err_t nightscout_normalize_base_url(const char *input, char *output, size_t output_size,
                                        char *error_message, size_t error_message_size)
{
    if (input == NULL || output == NULL || output_size == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    while (isspace((unsigned char)*input)) {
        ++input;
    }
    size_t input_len = strlen(input);
    while (input_len > 0 && isspace((unsigned char)input[input_len - 1])) {
        --input_len;
    }
    if (input_len == 0) {
        set_error(error_message, error_message_size, "请输入 Nightscout 地址");
        return ESP_ERR_INVALID_ARG;
    }
    if (input_len > APP_NIGHTSCOUT_URL_MAX_LEN) {
        set_error(error_message, error_message_size, "Nightscout 地址太长");
        return ESP_ERR_INVALID_SIZE;
    }

    char work[APP_NIGHTSCOUT_URL_MAX_LEN + 16];
    memcpy(work, input, input_len);
    work[input_len] = '\0';

    if (strncasecmp(work, "http://", 7) == 0) {
        set_error(error_message, error_message_size, "当前版本只支持 HTTPS 地址");
        return ESP_ERR_NOT_SUPPORTED;
    }

    char canonical[APP_NIGHTSCOUT_URL_MAX_LEN + 16];
    const char *address_part = strncasecmp(work, "https://", 8) == 0 ? work + 8 : work;
    size_t address_length = strlen(address_part);
    if (address_length + 8 >= sizeof(canonical)) {
        set_error(error_message, error_message_size, "Nightscout 地址太长");
        return ESP_ERR_INVALID_SIZE;
    }
    memcpy(canonical, "https://", 8);
    memcpy(canonical + 8, address_part, address_length + 1);

    if (strchr(canonical + 8, '#') != NULL || strchr(canonical + 8, '@') != NULL) {
        set_error(error_message, error_message_size, "地址中不能包含参数、锚点或账号信息");
        return ESP_ERR_INVALID_ARG;
    }
    for (const char *p = canonical + 8; *p != '\0'; ++p) {
        if (isspace((unsigned char)*p) || (unsigned char)*p < 0x20) {
            set_error(error_message, error_message_size, "Nightscout 地址格式不正确");
            return ESP_ERR_INVALID_ARG;
        }
    }

    // Extract optional ?token=... query parameter before stripping /api/v1
    char token[APP_TOKEN_MAX_LEN + 1] = {0};
    char *query = strchr(canonical + 8, '?');
    if (query != NULL) {
        *query = '\0';
        const char *q = query + 1;
        bool found_token = false;
        while (*q != '\0') {
            const char *amp = strchr(q, '&');
            size_t seg_len = amp ? (size_t)(amp - q) : strlen(q);
            if (seg_len > 6 && strncasecmp(q, "token=", 6) == 0) {
                size_t tlen = seg_len - 6;
                if (tlen == 0 || tlen > APP_TOKEN_MAX_LEN) {
                    set_error(error_message, error_message_size, "Nightscout 地址格式不正确");
                    return ESP_ERR_INVALID_ARG;
                }
                memcpy(token, q + 6, tlen);
                token[tlen] = '\0';
                found_token = true;
                break;
            }
            if (amp == NULL) break;
            q = amp + 1;
        }
        if (!found_token) {
            set_error(error_message, error_message_size, "地址中不能包含参数、锚点或账号信息");
            return ESP_ERR_INVALID_ARG;
        }
    }

    char *api_suffix = strstr(canonical + 8, "/api/v1");
    if (api_suffix != NULL) {
        *api_suffix = '\0';
    }

    char *host = canonical + 8;
    if (*host == '\0' || *host == '/') {
        set_error(error_message, error_message_size, "Nightscout 域名不能为空");
        return ESP_ERR_INVALID_ARG;
    }

    size_t length = strlen(canonical);
    while (length > 8 && canonical[length - 1] == '/') {
        canonical[--length] = '\0';
    }

    char final_url[APP_NIGHTSCOUT_URL_MAX_LEN + 16];
    int written = token[0] != '\0'
                      ? snprintf(final_url, sizeof(final_url), "%s/?token=%s", canonical, token)
                      : snprintf(final_url, sizeof(final_url), "%s", canonical);
    if (written < 0 || written >= (int)output_size || written > APP_NIGHTSCOUT_URL_MAX_LEN) {
        set_error(error_message, error_message_size, "Nightscout 地址太长");
        return ESP_ERR_INVALID_SIZE;
    }

    strlcpy(output, final_url, output_size);
    return ESP_OK;
}

esp_err_t nightscout_fetch_latest(const char *stored_url, nightscout_reading_t *reading,
                                  char *error_message, size_t error_message_size)
{
    if (stored_url == NULL || reading == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    memset(reading, 0, sizeof(*reading));
    set_error(error_message, error_message_size, "Nightscout 请求失败");

    int64_t server_now_ms = 0;
    char status_error[160];
    esp_err_t time_err = nightscout_server_now_ms(stored_url, &server_now_ms,
                                                  &reading->units_known, &reading->units_mgdl,
                                                  &reading->is_yoyi,
                                                  status_error, sizeof(status_error));
    reading->age_known = time_err == ESP_OK;
    if (time_err != ESP_OK) {
        ESP_LOGW(TAG, "Server time unavailable: %s", status_error);
    }

    char base[APP_NIGHTSCOUT_URL_MAX_LEN + 1];
    char token[APP_TOKEN_MAX_LEN + 1];
    nightscout_split_url(stored_url, base, sizeof(base), token, sizeof(token));

    char url[APP_NIGHTSCOUT_URL_MAX_LEN + sizeof(NIGHTSCOUT_ENTRIES_PATH) + 16];
    int written = token[0] != '\0'
                      ? snprintf(url, sizeof(url), "%s%s&token=%s", base, NIGHTSCOUT_ENTRIES_PATH, token)
                      : snprintf(url, sizeof(url), "%s%s", base, NIGHTSCOUT_ENTRIES_PATH);
    if (written < 0 || written >= (int)sizeof(url)) {
        set_error(error_message, error_message_size, "Nightscout 地址太长");
        return ESP_ERR_INVALID_SIZE;
    }

    char response_data[HTTP_RESPONSE_CAPACITY];
    http_response_t response = {
        .data = response_data,
        .capacity = sizeof(response_data),
    };
    int status = 0;
    esp_err_t err = https_get(url, &response, &status,
                              error_message, error_message_size);
    if (err != ESP_OK) {
        return err;
    }
    err = check_http_status(status, error_message, error_message_size);
    if (err != ESP_OK) {
        return err;
    }
    if (response.overflow) {
        set_error(error_message, error_message_size, "Nightscout 返回的数据过大");
        return ESP_ERR_INVALID_SIZE;
    }

    cJSON *root = cJSON_Parse(response.data);
    if (root == NULL || !cJSON_IsArray(root)) {
        cJSON_Delete(root);
        set_error(error_message, error_message_size, "返回内容不是有效的 Nightscout 数据");
        return ESP_ERR_INVALID_RESPONSE;
    }
    cJSON *entry = cJSON_GetArrayItem(root, 0);
    if (entry == NULL) {
        cJSON_Delete(root);
        set_error(error_message, error_message_size, "Nightscout 暂时没有血糖数据");
        return ESP_ERR_NOT_FOUND;
    }

    cJSON *sgv = cJSON_GetObjectItemCaseSensitive(entry, "sgv");
    cJSON *date = cJSON_GetObjectItemCaseSensitive(entry, "date");
    cJSON *direction = cJSON_GetObjectItemCaseSensitive(entry, "direction");
    if (!cJSON_IsNumber(sgv) || !cJSON_IsNumber(date) || sgv->valuedouble <= 0) {
        cJSON_Delete(root);
        set_error(error_message, error_message_size, "血糖数据缺少有效的 sgv 或 date 字段");
        return ESP_ERR_INVALID_RESPONSE;
    }

    reading->glucose_mgdl = (int)(sgv->valuedouble + 0.5);
    reading->timestamp_ms = (int64_t)date->valuedouble;
    if (reading->timestamp_ms > 0 && reading->timestamp_ms < 100000000000LL) {
        reading->timestamp_ms *= 1000;
    }
    if (reading->timestamp_ms <= 0) {
        cJSON_Delete(root);
        set_error(error_message, error_message_size, "Nightscout 数据时间无效");
        return ESP_ERR_INVALID_RESPONSE;
    }
    if (cJSON_IsString(direction) && direction->valuestring != NULL) {
        strlcpy(reading->direction, direction->valuestring, sizeof(reading->direction));
    } else {
        strlcpy(reading->direction, "Unknown", sizeof(reading->direction));
    }
    cJSON_Delete(root);

    if (reading->age_known) {
        int64_t age_ms = server_now_ms - reading->timestamp_ms;
        if (age_ms < -5LL * 60LL * 1000LL) {
            set_error(error_message, error_message_size,
                      "血糖记录时间晚于 Nightscout 服务器时间");
            return ESP_ERR_INVALID_RESPONSE;
        }
        reading->age_minutes = age_ms <= 0 ? 0 : (int)(age_ms / 60000);
        reading->stale = age_ms >= 10LL * 60LL * 1000LL;
    }
    set_error(error_message, error_message_size, "");
    return ESP_OK;
}
