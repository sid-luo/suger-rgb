#include "yoyi_ws.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>

#include "esp_crt_bundle.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_tls.h"
#include "mbedtls/base64.h"
#include "nightscout.h"

#define WS_READ_BUF_SIZE       2048
#define WS_MAX_FRAME_PAYLOAD   1536
#define WS_PING_INTERVAL_MS    45000LL
#define WS_DEAD_TIMEOUT_MS     125000LL
#define WS_SELECT_WAIT_MS      400

static const char *TAG = "yoyi_ws";

typedef struct {
    esp_tls_t *tls;
    int sockfd;
    uint8_t buf[WS_READ_BUF_SIZE];
    size_t head;
    size_t tail;
} ws_stream_t;

void yoyi_ws_get_device_id(char *out, size_t out_size)
{
    if (out == NULL || out_size == 0) return;
    uint8_t mac[6] = {0};
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    snprintf(out, out_size, "%02x%02x%02x%02x%02x%02x",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

static bool parse_https_host_port_prefix(const char *base_url,
                                         char *host, size_t host_size,
                                         int *port,
                                         char *prefix, size_t prefix_size)
{
    if (base_url == NULL || strncasecmp(base_url, "https://", 8) != 0) {
        return false;
    }
    const char *p = base_url + 8;
    const char *slash = strchr(p, '/');
    size_t authority_len = slash ? (size_t)(slash - p) : strlen(p);
    if (authority_len == 0) return false;

    const char *colon = memchr(p, ':', authority_len);
    if (colon != NULL) {
        size_t hlen = (size_t)(colon - p);
        if (hlen == 0 || hlen >= host_size) return false;
        memcpy(host, p, hlen);
        host[hlen] = '\0';
        int parsed_port = atoi(colon + 1);
        if (parsed_port <= 0 || parsed_port > 65535) return false;
        *port = parsed_port;
    } else {
        if (authority_len >= host_size) return false;
        memcpy(host, p, authority_len);
        host[authority_len] = '\0';
        *port = 443;
    }

    if (slash != NULL) {
        strlcpy(prefix, slash, prefix_size);
        size_t plen = strlen(prefix);
        while (plen > 0 && prefix[plen - 1] == '/') {
            prefix[--plen] = '\0';
        }
    } else if (prefix_size > 0) {
        prefix[0] = '\0';
    }
    return true;
}

static esp_err_t ws_write_all(esp_tls_t *tls, const void *data, size_t len)
{
    const uint8_t *ptr = (const uint8_t *)data;
    size_t sent = 0;
    while (sent < len) {
        ssize_t ret = esp_tls_conn_write(tls, ptr + sent, len - sent);
        if (ret > 0) {
            sent += (size_t)ret;
        } else if (ret == ESP_TLS_ERR_SSL_WANT_READ || ret == ESP_TLS_ERR_SSL_WANT_WRITE) {
            continue;
        } else {
            return ESP_FAIL;
        }
    }
    return ESP_OK;
}

static esp_err_t ws_send_frame(esp_tls_t *tls, uint8_t opcode, const void *payload, size_t len)
{
    if (len > 65535) return ESP_ERR_INVALID_SIZE;

    uint8_t header[10];
    size_t hlen = 0;
    header[hlen++] = (uint8_t)(0x80U | (opcode & 0x0FU));
    if (len < 126) {
        header[hlen++] = (uint8_t)(0x80U | len);
    } else {
        header[hlen++] = (uint8_t)(0x80U | 126U);
        header[hlen++] = (uint8_t)((len >> 8) & 0xFFU);
        header[hlen++] = (uint8_t)(len & 0xFFU);
    }

    uint8_t mask[4];
    esp_fill_random(mask, sizeof(mask));
    memcpy(header + hlen, mask, 4);
    hlen += 4;

    esp_err_t err = ws_write_all(tls, header, hlen);
    if (err != ESP_OK || len == 0) return err;

    uint8_t chunk[256];
    const uint8_t *src = (const uint8_t *)payload;
    size_t offset = 0;
    while (offset < len) {
        size_t n = len - offset;
        if (n > sizeof(chunk)) n = sizeof(chunk);
        for (size_t i = 0; i < n; ++i) {
            chunk[i] = src[offset + i] ^ mask[(offset + i) & 3U];
        }
        err = ws_write_all(tls, chunk, n);
        if (err != ESP_OK) return err;
        offset += n;
    }
    return ESP_OK;
}

static esp_err_t ws_send_text(esp_tls_t *tls, const char *text)
{
    return ws_send_frame(tls, 0x1U, text, strlen(text));
}

// Wait until at least 1 byte is buffered or ready on TLS socket.
// Returns: 1 = ready, 0 = timeout, -1 = error.
static int ws_wait_readable(ws_stream_t *s, int timeout_ms)
{
    if (s->tail > s->head) return 1;
    if (esp_tls_get_bytes_avail(s->tls) > 0) return 1;
    if (s->sockfd < 0) return -1;

    fd_set rfds;
    FD_ZERO(&rfds);
    FD_SET(s->sockfd, &rfds);
    struct timeval tv = {
        .tv_sec = timeout_ms / 1000,
        .tv_usec = (timeout_ms % 1000) * 1000,
    };
    int r = select(s->sockfd + 1, &rfds, NULL, NULL, &tv);
    if (r > 0) return 1;
    if (r == 0) return 0;
    return -1;
}

static int ws_fill_buf(ws_stream_t *s)
{
    if (s->head > 0) {
        size_t remain = s->tail - s->head;
        if (remain > 0) {
            memmove(s->buf, s->buf + s->head, remain);
        }
        s->head = 0;
        s->tail = remain;
    }
    if (s->tail >= sizeof(s->buf)) return 1;

    ssize_t ret = esp_tls_conn_read(s->tls, s->buf + s->tail, sizeof(s->buf) - s->tail);
    if (ret > 0) {
        s->tail += (size_t)ret;
        return 1;
    }
    if (ret == ESP_TLS_ERR_SSL_WANT_READ || ret == ESP_TLS_ERR_SSL_WANT_WRITE) {
        return 0;
    }
    if (ret < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
        return 0;
    }
    return -1;
}

static bool ws_read_exact(ws_stream_t *s, uint8_t *dst, size_t len,
                          const yoyi_ws_callbacks_t *cb)
{
    size_t got = 0;
    while (got < len) {
        size_t avail = s->tail - s->head;
        if (avail > 0) {
            size_t take = (len - got) < avail ? (len - got) : avail;
            if (dst != NULL) {
                memcpy(dst + got, s->buf + s->head, take);
            }
            s->head += take;
            got += take;
            continue;
        }
        if (cb != NULL && cb->should_stop != NULL && cb->should_stop()) {
            return false;
        }
        int w = ws_wait_readable(s, 1000);
        if (w < 0) return false;
        if (w == 0) return false;
        int f = ws_fill_buf(s);
        if (f < 0) return false;
    }
    return true;
}

static esp_err_t ws_handshake(ws_stream_t *s, const char *host, int port,
                              const char *prefix, const char *token)
{
    uint8_t nonce[16];
    esp_fill_random(nonce, sizeof(nonce));
    unsigned char ws_key[32];
    size_t key_len = 0;
    if (mbedtls_base64_encode(ws_key, sizeof(ws_key), &key_len, nonce, sizeof(nonce)) != 0) {
        return ESP_FAIL;
    }
    ws_key[key_len] = '\0';

    char req[768];
    int written = 0;
    if (port == 443) {
        written = snprintf(
            req, sizeof(req),
            "GET %s/ws?token=%s&client=suger_rgb HTTP/1.1\r\n"
            "Host: %s\r\n"
            "Upgrade: websocket\r\n"
            "Connection: Upgrade\r\n"
            "Sec-WebSocket-Key: %s\r\n"
            "Sec-WebSocket-Version: 13\r\n"
            "User-Agent: SugerRGB/%s\r\n\r\n",
            prefix, token, host, (const char *)ws_key, SUGER_FW_VERSION);
    } else {
        written = snprintf(
            req, sizeof(req),
            "GET %s/ws?token=%s&client=suger_rgb HTTP/1.1\r\n"
            "Host: %s:%d\r\n"
            "Upgrade: websocket\r\n"
            "Connection: Upgrade\r\n"
            "Sec-WebSocket-Key: %s\r\n"
            "Sec-WebSocket-Version: 13\r\n"
            "User-Agent: SugerRGB/%s\r\n\r\n",
            prefix, token, host, port, (const char *)ws_key, SUGER_FW_VERSION);
    }
    if (written <= 0 || written >= (int)sizeof(req)) {
        return ESP_ERR_INVALID_SIZE;
    }

    if (ws_write_all(s->tls, req, (size_t)written) != ESP_OK) {
        return ESP_FAIL;
    }

    // Read HTTP 101 response headers into s->buf while preserving any trailing WS frame bytes.
    int64_t deadline_us = esp_timer_get_time() + 10LL * 1000000LL;
    while (esp_timer_get_time() < deadline_us) {
        if (s->tail >= 4) {
            for (size_t i = s->head; i + 3 < s->tail; ++i) {
                if (s->buf[i] == '\r' && s->buf[i + 1] == '\n' &&
                    s->buf[i + 2] == '\r' && s->buf[i + 3] == '\n') {
                    // Temporarily inspect status line
                    size_t hdr_len = i - s->head;
                    bool is_101 = hdr_len >= 12 &&
                                  memcmp(s->buf + s->head, "HTTP/1.1 101", 12) == 0;
                    if (!is_101) {
                        bool is_auth_err = hdr_len >= 12 &&
                                           (memcmp(s->buf + s->head, "HTTP/1.1 401", 12) == 0 ||
                                            memcmp(s->buf + s->head, "HTTP/1.1 403", 12) == 0);
                        ESP_LOGW(TAG, "WS upgrade rejected: %.48s", (const char *)(s->buf + s->head));
                        return is_auth_err ? ESP_ERR_NOT_ALLOWED : ESP_FAIL;
                    }
                    s->head = i + 4;
                    return ESP_OK;
                }
            }
        }
        if (s->tail >= sizeof(s->buf)) {
            ESP_LOGW(TAG, "WS handshake header too large");
            return ESP_ERR_INVALID_SIZE;
        }
        int w = ws_wait_readable(s, 1000);
        if (w < 0) return ESP_FAIL;
        if (w == 0) continue;
        if (ws_fill_buf(s) < 0) return ESP_FAIL;
    }
    return ESP_ERR_TIMEOUT;
}

static esp_err_t ws_send_lamp_hello(esp_tls_t *tls, const app_config_t *config, const char *device_id)
{
    cJSON *root = cJSON_CreateObject();
    cJSON *cfg = cJSON_CreateObject();
    if (root == NULL || cfg == NULL) {
        cJSON_Delete(root);
        cJSON_Delete(cfg);
        return ESP_ERR_NO_MEM;
    }

    cJSON_AddStringToObject(root, "type", "lamp_hello");
    cJSON_AddStringToObject(root, "deviceId", device_id);
    cJSON_AddStringToObject(root, "variant", SUGER_VARIANT_NAME);
    cJSON_AddStringToObject(root, "fw", SUGER_FW_VERSION);
    cJSON_AddNumberToObject(root, "remoteRev", (double)config->remote_rev);

    cJSON_AddNumberToObject(cfg, "displayStyle", config->display_style);
    cJSON_AddNumberToObject(cfg, "unitMode", config->unit_mode);
    cJSON_AddBoolToObject(cfg, "sceneEnabled", config->scene_enabled);
    cJSON_AddBoolToObject(cfg, "dayAlertOnly", true);
    cJSON_AddNumberToObject(cfg, "daySnoozeMin", config->day_snooze_min);
    cJSON_AddBoolToObject(cfg, "nightEnabled", config->night_enabled);
    cJSON_AddNumberToObject(cfg, "nightStartMin", config->night_start_min);
    cJSON_AddNumberToObject(cfg, "nightEndMin", config->night_end_min);
    cJSON_AddNumberToObject(cfg, "nightBehavior", APP_NIGHT_ALERT_ONLY);
    cJSON_AddNumberToObject(cfg, "nightSnoozeMin", config->night_snooze_min);
    cJSON_AddNumberToObject(cfg, "tzOffsetMin", config->tz_offset_min);

    cJSON_AddItemToObject(root, "config", cfg);
    char *json_str = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (json_str == NULL) return ESP_ERR_NO_MEM;

    ESP_LOGI(TAG, "Sending lamp_hello: id=%s variant=%s rev=%lu",
             device_id, SUGER_VARIANT_NAME, (unsigned long)config->remote_rev);
    esp_err_t err = ws_send_text(tls, json_str);
    free(json_str);
    return err;
}

static bool handle_text_message(esp_tls_t *tls, const app_config_t *config,
                                const char *device_id, const char *text,
                                bool *hello_sent, const yoyi_ws_callbacks_t *cb,
                                esp_err_t *fatal_err)
{
    if (strcmp(text, "pong") == 0) {
        return true;
    }

    cJSON *root = cJSON_Parse(text);
    if (root == NULL || !cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return true;
    }

    cJSON *type_j = cJSON_GetObjectItemCaseSensitive(root, "type");
    if (!cJSON_IsString(type_j) || type_j->valuestring == NULL) {
        cJSON_Delete(root);
        return true;
    }
    const char *type = type_j->valuestring;

    if (strcmp(type, "hello") == 0) {
        if (!*hello_sent) {
            if (ws_send_lamp_hello(tls, config, device_id) == ESP_OK) {
                *hello_sent = true;
            }
        }
    } else if (strcmp(type, "lamp_ack") == 0) {
        cJSON *srv_t = cJSON_GetObjectItemCaseSensitive(root, "serverTimeEpoch");
        if (cJSON_IsNumber(srv_t) && srv_t->valuedouble > 0) {
            nightscout_update_server_time_ms((int64_t)srv_t->valuedouble);
        }
    } else if (strcmp(type, "lamp_error") == 0) {
        cJSON *code_j = cJSON_GetObjectItemCaseSensitive(root, "code");
        const char *code = (cJSON_IsString(code_j) && code_j->valuestring != NULL)
                               ? code_j->valuestring
                               : "unknown";
        ESP_LOGW(TAG, "YOYI WS lamp_error: %s", code);
        if (strcmp(code, "token_required") == 0 ||
            strcmp(code, "device_limit_reached") == 0) {
            if (fatal_err != NULL) *fatal_err = ESP_ERR_NOT_ALLOWED;
            cJSON_Delete(root);
            return false;
        }
    } else if (strcmp(type, "lamp_glucose") == 0) {
        cJSON *srv_t = cJSON_GetObjectItemCaseSensitive(root, "serverTimeEpoch");
        int64_t server_time_ms = (cJSON_IsNumber(srv_t) && srv_t->valuedouble > 0)
                                     ? (int64_t)srv_t->valuedouble
                                     : 0;
        if (server_time_ms > 0) {
            nightscout_update_server_time_ms(server_time_ms);
        }

        cJSON *sgv_j = cJSON_GetObjectItemCaseSensitive(root, "sgv");
        cJSON *date_j = cJSON_GetObjectItemCaseSensitive(root, "date");
        cJSON *dir_j = cJSON_GetObjectItemCaseSensitive(root, "direction");
        cJSON *units_j = cJSON_GetObjectItemCaseSensitive(root, "units");

        bool units_known = false;
        bool units_mgdl = false;
        if (cJSON_IsString(units_j) && units_j->valuestring != NULL) {
            if (strncasecmp(units_j->valuestring, "mmol", 4) == 0) {
                units_known = true;
                units_mgdl = false;
            } else if (strncasecmp(units_j->valuestring, "mg", 2) == 0) {
                units_known = true;
                units_mgdl = true;
            }
        }

        if (cJSON_IsNull(sgv_j)) {
            if (cb != NULL && cb->on_no_glucose != NULL) {
                cb->on_no_glucose(units_known, units_mgdl);
            }
        } else if (cJSON_IsNumber(sgv_j) && sgv_j->valuedouble > 0 &&
                   cJSON_IsNumber(date_j) && date_j->valuedouble > 0 &&
                   cb != NULL && cb->on_glucose != NULL) {
            int64_t date_ms = (int64_t)date_j->valuedouble;
            if (date_ms < 100000000000LL) date_ms *= 1000;
            const char *dir = (cJSON_IsString(dir_j) && dir_j->valuestring != NULL)
                                  ? dir_j->valuestring
                                  : "Unknown";
            cb->on_glucose((int)(sgv_j->valuedouble + 0.5), date_ms, dir,
                           server_time_ms, units_known, units_mgdl);
        }
    } else if (strcmp(type, "lamp_config") == 0) {
        cJSON *dev_j = cJSON_GetObjectItemCaseSensitive(root, "deviceId");
        if (cJSON_IsString(dev_j) && dev_j->valuestring != NULL &&
            strcasecmp(dev_j->valuestring, device_id) != 0) {
            cJSON_Delete(root);
            return true;
        }
        cJSON *rev_j = cJSON_GetObjectItemCaseSensitive(root, "rev");
        cJSON *cfg_j = cJSON_GetObjectItemCaseSensitive(root, "config");
        if (cJSON_IsNumber(rev_j) && rev_j->valuedouble > 0 &&
            cJSON_IsObject(cfg_j) && cb != NULL && cb->on_remote_config != NULL) {
            cb->on_remote_config((uint32_t)rev_j->valuedouble, cfg_j);
        }
    } else if (strcmp(type, "lamp_cmd") == 0) {
        cJSON *dev_j = cJSON_GetObjectItemCaseSensitive(root, "deviceId");
        if (cJSON_IsString(dev_j) && dev_j->valuestring != NULL &&
            strcasecmp(dev_j->valuestring, device_id) != 0) {
            cJSON_Delete(root);
            return true;
        }
        cJSON *cmd_j = cJSON_GetObjectItemCaseSensitive(root, "cmd");
        cJSON *min_j = cJSON_GetObjectItemCaseSensitive(root, "minutes");
        int mins = cJSON_IsNumber(min_j) ? min_j->valueint : 0;
        if (cJSON_IsString(cmd_j) && cmd_j->valuestring != NULL &&
            cb != NULL && cb->on_cmd != NULL) {
            cb->on_cmd(cmd_j->valuestring, mins);
        }
    }

    cJSON_Delete(root);
    return true;
}

esp_err_t yoyi_ws_run_session(const app_config_t *config, const yoyi_ws_callbacks_t *cb)
{
    if (config == NULL || cb == NULL) return ESP_ERR_INVALID_ARG;

    char base_url[APP_NIGHTSCOUT_URL_MAX_LEN + 1];
    char token[APP_TOKEN_MAX_LEN + 1];
    nightscout_split_url(config->nightscout_url, base_url, sizeof(base_url),
                         token, sizeof(token));
    if (token[0] == '\0') {
        return ESP_ERR_INVALID_STATE;
    }

    char host[160];
    char prefix[128];
    int port = 443;
    if (!parse_https_host_port_prefix(base_url, host, sizeof(host), &port,
                                      prefix, sizeof(prefix))) {
        ESP_LOGW(TAG, "Cannot parse host from %s", base_url);
        return ESP_ERR_INVALID_ARG;
    }

    char device_id[YOYI_DEVICE_ID_LEN + 1];
    yoyi_ws_get_device_id(device_id, sizeof(device_id));

    esp_tls_t *tls = esp_tls_init();
    if (tls == NULL) return ESP_ERR_NO_MEM;

    esp_tls_cfg_t tls_cfg = {
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 10000,
    };

    ESP_LOGI(TAG, "Connecting YOYI WS: wss://%s:%d%s/ws (id=%s)", host, port, prefix, device_id);
    if (esp_tls_conn_new_sync(host, (int)strlen(host), port, &tls_cfg, tls) <= 0) {
        ESP_LOGW(TAG, "TLS connection to YOYI failed");
        esp_tls_conn_destroy(tls);
        return ESP_FAIL;
    }

    int sockfd = -1;
    esp_tls_get_conn_sockfd(tls, &sockfd);
    if (sockfd >= 0) {
        struct timeval rcv_tv = {.tv_sec = 3, .tv_usec = 0};
        struct timeval snd_tv = {.tv_sec = 5, .tv_usec = 0};
        setsockopt(sockfd, SOL_SOCKET, SO_RCVTIMEO, &rcv_tv, sizeof(rcv_tv));
        setsockopt(sockfd, SOL_SOCKET, SO_SNDTIMEO, &snd_tv, sizeof(snd_tv));
    }

    ws_stream_t *stream = calloc(1, sizeof(ws_stream_t));
    char *payload_buf = malloc(WS_MAX_FRAME_PAYLOAD + 1);
    if (stream == NULL || payload_buf == NULL) {
        free(stream);
        free(payload_buf);
        esp_tls_conn_destroy(tls);
        return ESP_ERR_NO_MEM;
    }
    stream->tls = tls;
    stream->sockfd = sockfd;

    esp_err_t result = ws_handshake(stream, host, port, prefix, token);
    if (result != ESP_OK) {
        ESP_LOGW(TAG, "YOYI WS handshake failed: %s", esp_err_to_name(result));
        free(stream);
        free(payload_buf);
        esp_tls_conn_destroy(tls);
        return result;
    }

    ESP_LOGI(TAG, "YOYI WS connected!");
    int64_t connected_ms = esp_timer_get_time() / 1000;
    int64_t last_rx_ms = connected_ms;
    int64_t last_ping_ms = connected_ms;
    bool hello_sent = false;

    while (true) {
        if (cb->should_stop != NULL && cb->should_stop()) {
            ws_send_frame(tls, 0x8U, NULL, 0);
            result = ESP_OK;
            break;
        }

        int64_t now_ms = esp_timer_get_time() / 1000;
        if (!hello_sent && (now_ms - connected_ms) >= 2000) {
            if (ws_send_lamp_hello(tls, config, device_id) == ESP_OK) {
                hello_sent = true;
            }
        }
        if ((now_ms - last_ping_ms) >= WS_PING_INTERVAL_MS) {
            if (ws_send_text(tls, "ping") != ESP_OK) {
                ESP_LOGW(TAG, "YOYI WS ping write failed");
                result = ESP_FAIL;
                break;
            }
            last_ping_ms = now_ms;
        }
        if ((now_ms - last_rx_ms) >= WS_DEAD_TIMEOUT_MS) {
            ESP_LOGW(TAG, "YOYI WS heartbeat timed out");
            result = ESP_ERR_TIMEOUT;
            break;
        }

        int ready = ws_wait_readable(stream, WS_SELECT_WAIT_MS);
        if (ready < 0) {
            result = ESP_FAIL;
            break;
        }
        if (ready == 0) {
            continue;
        }

        uint8_t hdr[2];
        if (!ws_read_exact(stream, hdr, 2, cb)) {
            result = (cb->should_stop != NULL && cb->should_stop()) ? ESP_OK : ESP_FAIL;
            break;
        }

        uint8_t opcode = hdr[0] & 0x0FU;
        bool masked = (hdr[1] & 0x80U) != 0;
        uint64_t plen = hdr[1] & 0x7FU;

        if (plen == 126U) {
            uint8_t ext[2];
            if (!ws_read_exact(stream, ext, 2, cb)) { result = ESP_FAIL; break; }
            plen = ((uint64_t)ext[0] << 8) | ext[1];
        } else if (plen == 127U) {
            uint8_t ext[8];
            if (!ws_read_exact(stream, ext, 8, cb)) { result = ESP_FAIL; break; }
            plen = 0;
            for (int i = 0; i < 8; ++i) plen = (plen << 8) | ext[i];
        }

        uint8_t mask_key[4] = {0};
        if (masked && !ws_read_exact(stream, mask_key, 4, cb)) {
            result = ESP_FAIL;
            break;
        }

        last_rx_ms = esp_timer_get_time() / 1000;

        if (plen > WS_MAX_FRAME_PAYLOAD) {
            ESP_LOGW(TAG, "Skipping oversized WS frame (%llu bytes)", (unsigned long long)plen);
            uint64_t rem = plen;
            uint8_t trash[128];
            bool ok = true;
            while (rem > 0) {
                size_t chunk = rem > sizeof(trash) ? sizeof(trash) : (size_t)rem;
                if (!ws_read_exact(stream, trash, chunk, cb)) { ok = false; break; }
                rem -= chunk;
            }
            if (!ok) { result = ESP_FAIL; break; }
            continue;
        }

        if (plen > 0 && !ws_read_exact(stream, (uint8_t *)payload_buf, (size_t)plen, cb)) {
            result = ESP_FAIL;
            break;
        }
        if (masked) {
            for (size_t i = 0; i < (size_t)plen; ++i) {
                payload_buf[i] ^= (char)mask_key[i & 3U];
            }
        }
        payload_buf[plen] = '\0';

        if (opcode == 0x8U) {
            uint16_t close_code = 1000U;
            if (plen >= 2) {
                close_code = ((uint16_t)(uint8_t)payload_buf[0] << 8) | (uint8_t)payload_buf[1];
            }
            ESP_LOGW(TAG, "YOYI WS closed by server (code=%u)", close_code);
            ws_send_frame(tls, 0x8U, NULL, 0);
            if (close_code == 4001U) {
                result = ESP_ERR_NOT_ALLOWED;
            } else if (close_code == 4003U) {
                if (cb->on_device_deleted != NULL) cb->on_device_deleted();
                result = ESP_ERR_NOT_FOUND;
            } else {
                result = ESP_FAIL;
            }
            break;
        } else if (opcode == 0x9U) {
            ws_send_frame(tls, 0xAU, payload_buf, (size_t)plen);
        } else if (opcode == 0x1U) {
            esp_err_t fatal_err = ESP_OK;
            if (!handle_text_message(tls, config, device_id, payload_buf,
                                     &hello_sent, cb, &fatal_err)) {
                ws_send_frame(tls, 0x8U, NULL, 0);
                result = fatal_err != ESP_OK ? fatal_err : ESP_FAIL;
                break;
            }
        }
    }

    free(stream);
    free(payload_buf);
    esp_tls_conn_destroy(tls);
    return result;
}
