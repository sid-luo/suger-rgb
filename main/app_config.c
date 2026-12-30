#include "app_config.h"

#include <string.h>

#include "esp_log.h"
#include "nvs.h"

#define CONFIG_NAMESPACE "t1dlamp"

static const char *TAG = "app_config";

static esp_err_t read_string(nvs_handle_t handle, const char *key, char *output, size_t output_size)
{
    size_t required = output_size;
    esp_err_t err = nvs_get_str(handle, key, output, &required);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        output[0] = '\0';
        return ESP_OK;
    }
    if (err == ESP_ERR_NVS_INVALID_LENGTH) {
        ESP_LOGW(TAG, "Stored value for %s is too long; ignoring it", key);
        output[0] = '\0';
        return ESP_OK;
    }
    return err;
}

static bool valid_day_snooze(uint8_t m)
{
    return m == 10U || m == 15U || m == 30U;
}

static bool valid_night_snooze(uint8_t m)
{
    return m == 15U || m == 30U || m == 45U || m == 60U;
}

esp_err_t app_config_load(app_config_t *config)
{
    if (config == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(config, 0, sizeof(*config));
    config->led_count = APP_MATRIX_LED_COUNT;
    config->display_style = APP_STYLE_DIGITS;
    config->unit_mode = APP_UNIT_AUTO;
    config->scene_enabled = false;
    config->day_alert_only = true;
    config->day_snooze_min = APP_DEFAULT_DAY_SNOOZE_MIN;
    config->night_enabled = true;
    config->night_start_min = APP_DEFAULT_NIGHT_START_MIN;
    config->night_end_min = APP_DEFAULT_NIGHT_END_MIN;
    config->night_behavior = APP_NIGHT_ALERT_ONLY;
    config->night_snooze_min = APP_DEFAULT_NIGHT_SNOOZE_MIN;
    config->tz_offset_min = APP_DEFAULT_TZ_OFFSET_MIN;
    config->remote_rev = 0;

    nvs_handle_t handle;
    esp_err_t err = nvs_open(CONFIG_NAMESPACE, NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return ESP_OK;
    }
    if (err != ESP_OK) {
        return err;
    }

    uint8_t complete = 0;
    err = nvs_get_u8(handle, "configured", &complete);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        err = ESP_OK;
    }
    if (err == ESP_OK) {
        err = read_string(handle, "ssid", config->ssid, sizeof(config->ssid));
    }
    if (err == ESP_OK) {
        err = read_string(handle, "wifi_pass", config->password, sizeof(config->password));
    }
    if (err == ESP_OK) {
        err = read_string(handle, "ns_url", config->nightscout_url, sizeof(config->nightscout_url));
    }

    uint8_t u8_val = 0;
    if (nvs_get_u8(handle, "m8_style", &u8_val) == ESP_OK && u8_val < APP_STYLE_COUNT) {
        config->display_style = u8_val;
    }
    if (nvs_get_u8(handle, "unit_mode", &u8_val) == ESP_OK && u8_val <= APP_UNIT_MGDL) {
        config->unit_mode = u8_val;
    }
    if (nvs_get_u8(handle, "m8_scene", &u8_val) == ESP_OK && u8_val <= 1U) {
        config->scene_enabled = u8_val == 1U;
    }
    if (nvs_get_u8(handle, "m8_day_snz", &u8_val) == ESP_OK && valid_day_snooze(u8_val)) {
        config->day_snooze_min = u8_val;
    }
    if (nvs_get_u8(handle, "m8_ngt_en", &u8_val) == ESP_OK && u8_val <= 1U) {
        config->night_enabled = u8_val == 1U;
    }
    if (nvs_get_u8(handle, "m8_ngt_snz", &u8_val) == ESP_OK && valid_night_snooze(u8_val)) {
        config->night_snooze_min = u8_val;
    }

    uint16_t u16_val = 0;
    if (nvs_get_u16(handle, "night_st", &u16_val) == ESP_OK && u16_val < 1440U) {
        config->night_start_min = u16_val;
    }
    if (nvs_get_u16(handle, "night_ed", &u16_val) == ESP_OK && u16_val < 1440U) {
        config->night_end_min = u16_val;
    }

    int16_t i16_val = 0;
    if (nvs_get_i16(handle, "tz_off", &i16_val) == ESP_OK &&
        i16_val >= -720 && i16_val <= 840) {
        config->tz_offset_min = i16_val;
    }
    config->day_alert_only = true;
    config->night_behavior = APP_NIGHT_ALERT_ONLY;
    config->led_count = APP_MATRIX_LED_COUNT;

    uint32_t rev_val = 0;
    if (nvs_get_u32(handle, "yoyi_rev", &rev_val) == ESP_OK) {
        config->remote_rev = rev_val;
    }

    nvs_close(handle);
    if (err != ESP_OK) {
        return err;
    }

    config->complete = complete == 1 && config->ssid[0] != '\0' && config->nightscout_url[0] != '\0';
    return ESP_OK;
}

static esp_err_t write_preferences_to_handle(nvs_handle_t handle, const app_config_t *config)
{
    esp_err_t err = ESP_OK;

    uint8_t style = config->display_style < APP_STYLE_COUNT ? config->display_style : APP_STYLE_DIGITS;
    uint8_t unit = config->unit_mode <= APP_UNIT_MGDL ? config->unit_mode : APP_UNIT_AUTO;
    uint8_t day_snz = valid_day_snooze(config->day_snooze_min) ? config->day_snooze_min : APP_DEFAULT_DAY_SNOOZE_MIN;
    uint8_t ngt_snz = valid_night_snooze(config->night_snooze_min) ? config->night_snooze_min : APP_DEFAULT_NIGHT_SNOOZE_MIN;
    uint16_t night_st = config->night_start_min < 1440U ? config->night_start_min : APP_DEFAULT_NIGHT_START_MIN;
    uint16_t night_ed = config->night_end_min < 1440U ? config->night_end_min : APP_DEFAULT_NIGHT_END_MIN;
    int16_t tz_off = (config->tz_offset_min >= -720 && config->tz_offset_min <= 840)
                         ? config->tz_offset_min
                         : APP_DEFAULT_TZ_OFFSET_MIN;

    if ((err = nvs_set_u16(handle, "led_count", APP_MATRIX_LED_COUNT)) == ESP_OK &&
        (err = nvs_set_u8(handle, "m8_style", style)) == ESP_OK &&
        (err = nvs_set_u8(handle, "unit_mode", unit)) == ESP_OK &&
        (err = nvs_set_u8(handle, "m8_scene", config->scene_enabled ? 1U : 0U)) == ESP_OK &&
        (err = nvs_set_u8(handle, "m8_day_alrt", 1U)) == ESP_OK &&
        (err = nvs_set_u8(handle, "m8_day_snz", day_snz)) == ESP_OK &&
        (err = nvs_set_u8(handle, "m8_ngt_en", config->night_enabled ? 1U : 0U)) == ESP_OK &&
        (err = nvs_set_u16(handle, "night_st", night_st)) == ESP_OK &&
        (err = nvs_set_u16(handle, "night_ed", night_ed)) == ESP_OK &&
        (err = nvs_set_u8(handle, "m8_ngt_beh", APP_NIGHT_ALERT_ONLY)) == ESP_OK &&
        (err = nvs_set_u8(handle, "m8_ngt_snz", ngt_snz)) == ESP_OK) {
        err = nvs_set_i16(handle, "tz_off", tz_off);
    }

    if (err == ESP_OK) {
        err = nvs_set_u32(handle, "yoyi_rev", config->remote_rev);
    }
    return err;
}

esp_err_t app_config_save(const app_config_t *config)
{
    if (config == NULL || config->ssid[0] == '\0' || config->nightscout_url[0] == '\0') {
        return ESP_ERR_INVALID_ARG;
    }

    nvs_handle_t handle;
    esp_err_t err = nvs_open(CONFIG_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return err;
    }

    if ((err = nvs_set_str(handle, "ssid", config->ssid)) == ESP_OK &&
        (err = nvs_set_str(handle, "wifi_pass", config->password)) == ESP_OK &&
        (err = nvs_set_str(handle, "ns_url", config->nightscout_url)) == ESP_OK &&
        (err = write_preferences_to_handle(handle, config)) == ESP_OK &&
        (err = nvs_set_u8(handle, "configured", 1)) == ESP_OK) {
        err = nvs_commit(handle);
    }

    nvs_close(handle);
    return err;
}

esp_err_t app_config_save_remote_preferences(const app_config_t *config)
{
    if (config == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    nvs_handle_t handle;
    esp_err_t err = nvs_open(CONFIG_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return err;
    }
    if ((err = write_preferences_to_handle(handle, config)) == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);
    return err;
}

esp_err_t app_config_save_display_style(uint8_t display_style)
{
    if (display_style >= APP_STYLE_COUNT) {
        return ESP_ERR_INVALID_ARG;
    }
    nvs_handle_t handle;
    esp_err_t err = nvs_open(CONFIG_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_set_u8(handle, "m8_style", display_style);
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);
    return err;
}

esp_err_t app_config_clear_connection(void)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(CONFIG_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return err;
    }

    const char *keys[] = {"configured", "ssid", "wifi_pass", "ns_url", "effect", "yoyi_rev"};
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i) {
        esp_err_t erase_err = nvs_erase_key(handle, keys[i]);
        if (erase_err != ESP_OK && erase_err != ESP_ERR_NVS_NOT_FOUND) {
            err = erase_err;
            break;
        }
    }

    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);
    return err;
}
