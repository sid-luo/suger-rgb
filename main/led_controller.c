#include "led_controller.h"

#include <string.h>
#include <strings.h>

#include "app_config.h"
#include "driver/rmt_tx.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nightscout.h"

#define RMT_RESOLUTION_HZ        10000000
#define RMT_TX_TIMEOUT_MS        100
#define RMT_RECOVERY_DELAY_MS    10
#define DYNAMIC_REFRESH_MS       20
#define EFFECT_FRAME_MS          35
#define STALE_AFTER_MS           (10LL * 60LL * 1000LL)
#define STALE_AFTER_US           (10LL * 60LL * 1000000LL)
#define RESET_PULSE_COUNT        3
#define RESET_PULSE_MS           1400
#define IDENTIFY_DURATION_US     (4LL * 1000000LL)
#define CONFIG_CHASE_WHITE       52
#define COLOR_EFFECT_FLOOR       3U
#define COLOR_EFFECT_PEAK        20U

#define WS2812_CHANNEL_MA        20U
#define DAY_LED_BUDGET_MA        110U
#define NIGHT_LED_BUDGET_MA      65U
#define DAY_MAX_CHANNEL_BUDGET   (DAY_LED_BUDGET_MA * 255U / WS2812_CHANNEL_MA)
#define NIGHT_MAX_CHANNEL_BUDGET (NIGHT_LED_BUDGET_MA * 255U / WS2812_CHANNEL_MA)

#define SNOOZE_ACK_DURATION_US   380000LL
#define PEEK_DURATION_US         (60LL * 1000000LL)
#define ALERT_LOW_MGDL           70    // < 3.9 mmol/L 低血糖
#define ALERT_HIGH_MGDL          180   // >= 10.0 mmol/L 高血糖

typedef enum {
    DISPLAY_NO_DATA,
    DISPLAY_GLUCOSE,
    DISPLAY_CONFIG,
    DISPLAY_RESET_FEEDBACK,
} display_mode_t;

typedef enum {
    TREND_DOUBLE_UP = 0,
    TREND_SINGLE_UP,
    TREND_FORTY_FIVE_UP,
    TREND_FLAT,
    TREND_FORTY_FIVE_DOWN,
    TREND_SINGLE_DOWN,
    TREND_DOUBLE_DOWN,
    TREND_UNKNOWN,
} trend_dir_t;

typedef struct {
    display_mode_t mode;
    int glucose_mgdl;
    char direction[24];
    bool has_live_glucose;
    int64_t sample_timestamp_ms;
    int64_t sample_observed_us;
    bool sample_reported_stale;
    int64_t reset_started_us;

    // 显示样式、单位与勿扰配置
    uint8_t display_style;
    uint8_t unit_mode;
    bool server_units_known;
    bool server_units_mgdl;
    bool scene_enabled;
    uint8_t day_snooze_min;
    bool night_enabled;
    uint16_t night_start_min;
    uint16_t night_end_min;
    uint8_t night_snooze_min;
    int16_t tz_offset_min;

    // 交互反馈、静音、定位临时状态（仅 RAM）
    int64_t snooze_until_us;
    int64_t remote_snooze_until_us;
    int64_t snooze_ack_until_us;
    int64_t peek_until_us;
    int64_t identify_until_us;
} display_state_t;

typedef struct {
    uint8_t red;
    uint8_t green;
    uint8_t blue;
} rgb_t;

typedef struct {
    int flow_dx;
    int flow_dy;
    uint8_t rows[8];
} trend_arrow_gfx_t;

static const char *TAG = "led";
static uint8_t s_pixels[APP_MAX_LED_COUNT * 3];
static rmt_channel_handle_t s_led_channel;
static rmt_encoder_handle_t s_led_encoder;
static SemaphoreHandle_t s_reset_done;
static portMUX_TYPE s_state_lock = portMUX_INITIALIZER_UNLOCKED;

static display_state_t s_state = {
    .mode = DISPLAY_NO_DATA,
    .display_style = APP_STYLE_DIGITS,
    .unit_mode = APP_UNIT_AUTO,
    .scene_enabled = false,
    .day_snooze_min = APP_DEFAULT_DAY_SNOOZE_MIN,
    .night_enabled = true,
    .night_start_min = APP_DEFAULT_NIGHT_START_MIN,
    .night_end_min = APP_DEFAULT_NIGHT_END_MIN,
    .night_snooze_min = APP_DEFAULT_NIGHT_SNOOZE_MIN,
    .tz_offset_min = APP_DEFAULT_TZ_OFFSET_MIN,
    .direction = "Unknown",
};

// 3x5 清晰标准像素字体 (bit2=左, bit1=中, bit0=右)
static const uint8_t FONT_3X5[10][5] = {
    {7, 5, 5, 5, 7}, // 0
    {2, 6, 2, 2, 7}, // 1
    {7, 1, 7, 4, 7}, // 2
    {7, 1, 7, 1, 7}, // 3
    {5, 5, 7, 1, 1}, // 4
    {7, 4, 7, 1, 7}, // 5
    {7, 4, 7, 5, 7}, // 6
    {7, 1, 2, 2, 2}, // 7
    {7, 5, 7, 5, 7}, // 8
    {7, 5, 7, 1, 7}, // 9
};

// 完整 6x6 居中留白单大箭头（45° 斜箭头严格轴对称，四连通粗杆与正箭头 2px 杆宽匹配）
static const trend_arrow_gfx_t TREND_ARROWS[8] = {
    { 0, -1, {0x00, 0x18, 0x3C, 0x7E, 0x18, 0x18, 0x18, 0x00} }, // DoubleUp
    { 0, -1, {0x00, 0x18, 0x3C, 0x7E, 0x18, 0x18, 0x18, 0x00} }, // SingleUp
    { 1, -1, {0x00, 0x3E, 0x0E, 0x1E, 0x3A, 0x72, 0x60, 0x00} }, // FortyFiveUp
    { 1,  0, {0x00, 0x08, 0x0C, 0x7E, 0x7E, 0x0C, 0x08, 0x00} }, // Flat
    { 1,  1, {0x00, 0x60, 0x72, 0x3A, 0x1E, 0x0E, 0x3E, 0x00} }, // FortyFiveDown
    { 0,  1, {0x00, 0x18, 0x18, 0x18, 0x7E, 0x3C, 0x18, 0x00} }, // SingleDown
    { 0,  1, {0x00, 0x18, 0x18, 0x18, 0x7E, 0x3C, 0x18, 0x00} }, // DoubleDown
    { 1,  0, {0x00, 0x00, 0x00, 0x3C, 0x3C, 0x00, 0x00, 0x00} }, // Unknown
};

static const rmt_symbol_word_t WS2812_ZERO  = {.level0 = 1, .duration0 = 3, .level1 = 0, .duration1 = 9};
static const rmt_symbol_word_t WS2812_ONE   = {.level0 = 1, .duration0 = 9, .level1 = 0, .duration1 = 3};
static const rmt_symbol_word_t WS2812_RESET = {.level0 = 0, .duration0 = 250, .level1 = 0, .duration1 = 250};

static size_t ws2812_encoder_callback(const void *data, size_t data_size,
                                      size_t symbols_written, size_t symbols_free,
                                      rmt_symbol_word_t *symbols, bool *done, void *arg)
{
    (void)arg;
    if (symbols_free < 8) return 0;

    size_t data_pos = symbols_written / 8;
    const uint8_t *bytes = data;
    if (data_pos < data_size) {
        size_t symbol_pos = 0;
        for (uint8_t mask = 0x80; mask != 0; mask >>= 1) {
            symbols[symbol_pos++] = (bytes[data_pos] & mask) ? WS2812_ONE : WS2812_ZERO;
        }
        return symbol_pos;
    }
    symbols[0] = WS2812_RESET;
    *done = true;
    return 1;
}

static rgb_t scale_rgb(rgb_t c, uint8_t scale255)
{
    return (rgb_t){
        .red   = (uint8_t)(((uint16_t)c.red   * scale255 + 127U) / 255U),
        .green = (uint8_t)(((uint16_t)c.green * scale255 + 127U) / 255U),
        .blue  = (uint8_t)(((uint16_t)c.blue  * scale255 + 127U) / 255U),
    };
}

static void set_pixel(uint16_t index, rgb_t color, uint8_t scale)
{
    if (index >= APP_MAX_LED_COUNT) return;
    s_pixels[index * 3 + 0] = (uint16_t)color.green * scale / 255U;
    s_pixels[index * 3 + 1] = (uint16_t)color.red   * scale / 255U;
    s_pixels[index * 3 + 2] = (uint16_t)color.blue  * scale / 255U;
}

// 实机校准锁定的 8x8 摆台物理坐标映射 (orient = 15)
static uint16_t matrix_xy_to_index(int x, int y)
{
    int col = 7 - x;
    int row = (col & 1) ? y : (7 - y);
    return (uint16_t)(col * 8 + row);
}

static void set_matrix_xy(int x, int y, rgb_t color)
{
    if (x < 0 || x >= 8 || y < 0 || y >= 8) return;
    uint16_t idx = matrix_xy_to_index(x, y);
    s_pixels[idx * 3 + 0] = color.green;
    s_pixels[idx * 3 + 1] = color.red;
    s_pixels[idx * 3 + 2] = color.blue;
}

static rgb_t rainbow_wheel(uint8_t position)
{
    position = 255U - position;
    if (position < 85U) {
        return (rgb_t){.red = (uint8_t)(255U - position * 3U), .green = 0, .blue = (uint8_t)(position * 3U)};
    }
    if (position < 170U) {
        position -= 85U;
        return (rgb_t){.red = 0, .green = (uint8_t)(position * 3U), .blue = (uint8_t)(255U - position * 3U)};
    }
    position -= 170U;
    return (rgb_t){.red = (uint8_t)(position * 3U), .green = (uint8_t)(255U - position * 3U), .blue = 0};
}

static void apply_power_budget(uint16_t count, uint32_t max_budget)
{
    size_t active_bytes = (size_t)count * 3U;
    if (active_bytes < sizeof(s_pixels)) {
        memset(s_pixels + active_bytes, 0, sizeof(s_pixels) - active_bytes);
    }
    uint32_t sum = 0;
    for (size_t i = 0; i < active_bytes; ++i) sum += s_pixels[i];
    if (sum <= max_budget || sum == 0) return;
    for (size_t i = 0; i < active_bytes; ++i) {
        uint32_t scaled = (uint32_t)s_pixels[i] * max_budget / sum;
        if (s_pixels[i] > 0 && scaled == 0) scaled = 1;
        s_pixels[i] = (uint8_t)scaled;
    }
}

static esp_err_t transmit_pixels_once(void)
{
    rmt_transmit_config_t tx_config = {.loop_count = 0};
    esp_err_t err = rmt_transmit(s_led_channel, s_led_encoder, s_pixels,
                                 sizeof(s_pixels), &tx_config);
    if (err == ESP_OK) {
        err = rmt_tx_wait_all_done(s_led_channel, RMT_TX_TIMEOUT_MS);
    }
    return err;
}

static esp_err_t recover_led_channel(void)
{
    esp_err_t err = rmt_disable(s_led_channel);
    if (err != ESP_OK) return err;
    err = rmt_tx_wait_all_done(s_led_channel, 0);
    if (err != ESP_OK) return err;
    vTaskDelay(pdMS_TO_TICKS(RMT_RECOVERY_DELAY_MS));
    return rmt_enable(s_led_channel);
}

static esp_err_t transmit_pixels(void)
{
    esp_err_t err = transmit_pixels_once();
    if (err != ESP_ERR_TIMEOUT && err != ESP_ERR_INVALID_STATE) return err;
    ESP_LOGW(TAG, "LED channel stalled; recovering");
    if (recover_led_channel() != ESP_OK) return err;
    vTaskDelay(pdMS_TO_TICKS(RMT_RECOVERY_DELAY_MS));
    return transmit_pixels_once();
}

static rgb_t glucose_color(int glucose_mgdl)
{
    if (glucose_mgdl < 63)  return (rgb_t){.red = 150, .green = 0,   .blue = 220};
    if (glucose_mgdl < 80)  return (rgb_t){.red = 0,   .green = 35,  .blue = 255};
    if (glucose_mgdl < 153) return (rgb_t){.red = 0,   .green = 255, .blue = 0};
    if (glucose_mgdl < 180) return (rgb_t){.red = 255, .green = 75,  .blue = 0};
    return (rgb_t){.red = 255, .green = 0, .blue = 0};
}

static rgb_t pixel_glucose_color(int glucose_mgdl)
{
    if (glucose_mgdl < 63)  return (rgb_t){.red = 16, .green = 0,  .blue = 26};
    if (glucose_mgdl < 80)  return (rgb_t){.red = 0,  .green = 7,  .blue = 36};
    if (glucose_mgdl < 153) return (rgb_t){.red = 0,  .green = 26, .blue = 0};
    if (glucose_mgdl < 180) return (rgb_t){.red = 32, .green = 8,  .blue = 0};
    return (rgb_t){.red = 30, .green = 0, .blue = 0};
}

static trend_dir_t parse_trend_direction(const char *direction)
{
    if (direction == NULL) return TREND_UNKNOWN;
    if (strcasecmp(direction, "DoubleUp") == 0)      return TREND_DOUBLE_UP;
    if (strcasecmp(direction, "SingleUp") == 0)      return TREND_SINGLE_UP;
    if (strcasecmp(direction, "FortyFiveUp") == 0)   return TREND_FORTY_FIVE_UP;
    if (strcasecmp(direction, "Flat") == 0)          return TREND_FLAT;
    if (strcasecmp(direction, "FortyFiveDown") == 0) return TREND_FORTY_FIVE_DOWN;
    if (strcasecmp(direction, "SingleDown") == 0)    return TREND_SINGLE_DOWN;
    if (strcasecmp(direction, "DoubleDown") == 0)    return TREND_DOUBLE_DOWN;
    return TREND_UNKNOWN;
}

// 勿扰模式仅在高血糖（>= 10.0 mmol/L）或低血糖（< 3.9 mmol/L）时自动亮灯
static bool is_alert_reading(int glucose_mgdl)
{
    return glucose_mgdl < ALERT_LOW_MGDL || glucose_mgdl >= ALERT_HIGH_MGDL;
}

static bool is_night_active_now(const display_state_t *state)
{
    if (!state->scene_enabled || !state->night_enabled) {
        return false;
    }
    int64_t utc_ms = 0;
    if (!nightscout_get_server_now_ms(&utc_ms)) {
        return false;
    }
    int64_t total_min = (utc_ms / 60000LL) + (int64_t)state->tz_offset_min;
    int local_min = (int)(total_min % 1440LL);
    if (local_min < 0) local_min += 1440;

    int st = state->night_start_min;
    int ed = state->night_end_min;
    if (st == ed) return false;
    if (st < ed) return local_min >= st && local_min < ed;
    return local_min >= st || local_min < ed;
}

static bool is_dnd_active_now(const display_state_t *state, bool *out_night)
{
    bool night = is_night_active_now(state);
    if (out_night != NULL) *out_night = night;
    return state->scene_enabled;
}

static bool sample_is_stale(const display_state_t *state)
{
    if (state->sample_reported_stale || state->sample_observed_us <= 0) return true;
    int64_t server_now_ms = 0;
    if (state->sample_timestamp_ms > 0 && nightscout_get_server_now_ms(&server_now_ms)) {
        int64_t age_ms = server_now_ms - state->sample_timestamp_ms;
        if (age_ms >= STALE_AFTER_MS) return true;
        if (age_ms >= -5LL * 60LL * 1000LL) return false;
    }
    int64_t elapsed_us = esp_timer_get_time() - state->sample_observed_us;
    return elapsed_us < 0 || elapsed_us >= STALE_AFTER_US;
}

static uint8_t clamp_speed(uint8_t speed)
{
    if (speed < 1) return 1;
    if (speed > 100) return 100;
    return speed;
}

static uint32_t effect_period_ms(uint8_t speed, uint32_t slow_ms, uint32_t fast_ms)
{
    speed = clamp_speed(speed);
    return slow_ms - (uint64_t)(slow_ms - fast_ms) * (speed - 1U) / 99U;
}

static uint16_t effect_phase(uint32_t now_ms, uint8_t speed,
                             uint32_t slow_ms, uint32_t fast_ms, bool reverse)
{
    uint32_t period_ms = effect_period_ms(speed, slow_ms, fast_ms);
    uint16_t phase = (uint32_t)(now_ms % period_ms) * 65536U / period_ms;
    return reverse ? (uint16_t)(0U - phase) : phase;
}

static uint8_t triangle8(uint16_t phase)
{
    if (phase & 0x8000U) phase = 0xFFFFU - phase;
    return (uint8_t)(phase >> 7);
}

static uint8_t smoothstep8(uint8_t value)
{
    uint32_t x = value;
    return (uint8_t)((x * x * (765U - 2U * x) + 32512U) / 65025U);
}

static uint8_t pulse_envelope(uint16_t position, uint16_t start, uint16_t end)
{
    if (position < start || position >= end || end <= start + 1U) return 0;
    uint16_t local = (uint32_t)(position - start) * 65535U / (end - start - 1U);
    return smoothstep8(triangle8(local));
}

static uint8_t double_pulse_wave(uint32_t now_ms, uint8_t speed)
{
    uint32_t period_ms = effect_period_ms(speed, 4200, 1100);
    uint16_t position = (uint32_t)(now_ms % period_ms) * 1000U / period_ms;
    uint8_t first = pulse_envelope(position, 0, 235);
    uint8_t second = pulse_envelope(position, 285, 535);
    return first > second ? first : second;
}

static void render_solid(uint16_t count, rgb_t color)
{
    for (uint16_t i = 0; i < count; ++i) set_pixel(i, color, 255);
}

static void render_soft_breathe(uint16_t count, rgb_t color, uint32_t now_ms, uint8_t speed)
{
    uint16_t phase = effect_phase(now_ms, speed, 7000, 1400, false);
    uint8_t eased = smoothstep8(triangle8(phase));
    uint8_t level = COLOR_EFFECT_FLOOR +
                    (uint32_t)eased * (COLOR_EFFECT_PEAK - COLOR_EFFECT_FLOOR) / 255U;
    for (uint16_t i = 0; i < count; ++i) set_pixel(i, color, level);
}

static void render_double_pulse(uint16_t count, rgb_t color, uint32_t now_ms, uint8_t speed)
{
    uint8_t peak = double_pulse_wave(now_ms, speed);
    uint8_t level = 3U + (uint32_t)peak * 22U / 255U;
    for (uint16_t i = 0; i < count; ++i) set_pixel(i, color, level);
}

static void render_gentle_rainbow_flow(uint32_t now_ms, bool night)
{
    uint8_t base_hue = (uint8_t)(now_ms / 14U);
    uint16_t wave_phase = effect_phase(now_ms, 45, 5000, 1800, false);
    uint8_t floor_lvl = night ? 10U : 16U;
    uint8_t span_lvl = night ? 12U : 18U;
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            uint8_t hue = (uint8_t)(base_hue - (x + y) * 15);
            rgb_t rc = rainbow_wheel(hue);
            uint16_t local_ph = wave_phase - (uint16_t)((x + y) * 3200U);
            uint8_t wave = smoothstep8(triangle8(local_ph));
            uint8_t level = (uint8_t)(floor_lvl + (uint32_t)wave * span_lvl / 255U);
            set_matrix_xy(x, y, scale_rgb(rc, level));
        }
    }
}

// =========================================================================
// 8x8 像素渲染引擎（氛围灯统一上下走势 + 6x6 大箭头 + 智能像素数字）
// =========================================================================
static void render_matrix_ambient_style(int glucose_mgdl, const char *direction,
                                        uint32_t now_ms, bool night, bool alert_now,
                                        bool *out_dynamic)
{
    if (glucose_mgdl >= 270) {
        render_gentle_rainbow_flow(now_ms, night);
        *out_dynamic = true;
        return;
    }

    rgb_t color = glucose_color(glucose_mgdl);
    if (glucose_mgdl < 60) {
        render_double_pulse(APP_MATRIX_LED_COUNT, color, now_ms, 100);
        *out_dynamic = true;
        return;
    }

    trend_dir_t dir = parse_trend_direction(direction);
    bool is_up = (dir == TREND_FORTY_FIVE_UP || dir == TREND_SINGLE_UP || dir == TREND_DOUBLE_UP);
    bool is_down = (dir == TREND_FORTY_FIVE_DOWN || dir == TREND_SINGLE_DOWN || dir == TREND_DOUBLE_DOWN);

    if (is_up) {
        uint32_t cycle_ms = (dir == TREND_DOUBLE_UP) ? 1050U : (dir == TREND_SINGLE_UP ? 1450U : 1950U);
        uint32_t prog = (uint32_t)(((uint64_t)(now_ms % cycle_ms) * 10U * 256U) / cycle_ms);
        int center_fp = (8 * 256 + 128) - (int)prog;
        const int half_width = 560;

        for (int y = 0; y < 8; ++y) {
            int dist = y * 256 - center_fp;
            if (dist < 0) dist = -dist;
            uint8_t level = 78U;
            if (dist < half_width) {
                uint8_t t = (uint8_t)(255U - (uint32_t)dist * 255U / (uint32_t)half_width);
                level = (uint8_t)(78U + (uint32_t)smoothstep8(t) * 177U / 255U);
            }
            rgb_t row_c = scale_rgb(color, level);
            for (int x = 0; x < 8; ++x) set_matrix_xy(x, y, row_c);
        }
        *out_dynamic = true;
        return;
    }

    if (is_down) {
        uint32_t cycle_ms = (dir == TREND_DOUBLE_DOWN) ? 1050U : (dir == TREND_SINGLE_DOWN ? 1450U : 1950U);
        uint32_t prog = (uint32_t)(((uint64_t)(now_ms % cycle_ms) * 10U * 256U) / cycle_ms);
        int center_fp = -384 + (int)prog;
        const int half_width = 480;

        for (int y = 0; y < 8; ++y) {
            int dist = y * 256 - center_fp;
            if (dist < 0) dist = -dist;
            uint8_t level = 255U;
            if (dist < half_width) {
                uint8_t t = (uint8_t)(255U - (uint32_t)dist * 255U / (uint32_t)half_width);
                level = (uint8_t)(255U - (uint32_t)smoothstep8(t) * 233U / 255U);
            }
            rgb_t row_c = scale_rgb(color, level);
            for (int x = 0; x < 8; ++x) set_matrix_xy(x, y, row_c);
        }
        *out_dynamic = true;
        return;
    }

    if (night && alert_now) {
        render_soft_breathe(APP_MATRIX_LED_COUNT, color, now_ms, 65);
        *out_dynamic = true;
    } else {
        render_solid(APP_MATRIX_LED_COUNT, color);
        *out_dynamic = false;
    }
}

static void draw_digit_3x5(int digit, int ox, int oy, rgb_t c)
{
    if (digit < 0 || digit > 9) return;
    for (int r = 0; r < 5; ++r) {
        uint8_t row = FONT_3X5[digit][r];
        for (int col = 0; col < 3; ++col) {
            if (row & (1U << (2 - col))) set_matrix_xy(ox + col, oy + r, c);
        }
    }
}

static void draw_digit_3x5_rainbow(int digit, int ox, int oy, uint8_t base_hue, uint8_t scale)
{
    if (digit < 0 || digit > 9) return;
    for (int r = 0; r < 5; ++r) {
        uint8_t row = FONT_3X5[digit][r];
        for (int col = 0; col < 3; ++col) {
            if (row & (1U << (2 - col))) {
                int x = ox + col;
                int y = oy + r;
                if (x >= 0 && x < 8 && y >= 0 && y < 8) {
                    rgb_t rc = rainbow_wheel((uint8_t)(base_hue - (x + y) * 18));
                    set_matrix_xy(x, y, scale_rgb(rc, scale));
                }
            }
        }
    }
}

static void render_matrix_arrow_style(int glucose_mgdl, const char *direction, uint32_t now_ms)
{
    memset(s_pixels, 0, sizeof(s_pixels));
    trend_dir_t dir = parse_trend_direction(direction);
    const trend_arrow_gfx_t *g = &TREND_ARROWS[dir];

    if (glucose_mgdl >= 270) {
        uint8_t base_hue = (uint8_t)(now_ms / 10U);
        uint32_t cycle_ms = 850U;
        uint32_t wave_fp = (uint32_t)(((uint64_t)(now_ms % cycle_ms) * 11U * 256U) / cycle_ms);
        int wave_center = (int)wave_fp - 2 * 256;

        for (int y = 0; y < 8; ++y) {
            for (int x = 0; x < 8; ++x) {
                if (g->rows[y] & (1U << (7 - x))) {
                    int proj_fp = 0;
                    if (g->flow_dx > 0) proj_fp += x * 256;
                    else if (g->flow_dx < 0) proj_fp += (7 - x) * 256;
                    if (g->flow_dy > 0) proj_fp += y * 256;
                    else if (g->flow_dy < 0) proj_fp += (7 - y) * 256;
                    if (g->flow_dx != 0 && g->flow_dy != 0) proj_fp /= 2;

                    rgb_t rc = rainbow_wheel((uint8_t)(base_hue - (proj_fp >> 4)));
                    int dist = proj_fp - wave_center;
                    if (dist < 0) dist = -dist;
                    uint8_t boost = 15U;
                    if (dist < 560) {
                        boost = (uint8_t)(34U - (uint32_t)dist * 19U / 560U);
                    }
                    set_matrix_xy(x, y, scale_rgb(rc, boost));
                }
            }
        }
        return;
    }

    rgb_t color = pixel_glucose_color(glucose_mgdl);
    bool is_moving = (dir != TREND_FLAT && dir != TREND_UNKNOWN);
    bool is_fast = (dir == TREND_DOUBLE_UP || dir == TREND_DOUBLE_DOWN);
    bool is_mid = (dir == TREND_SINGLE_UP || dir == TREND_SINGLE_DOWN);

    uint8_t global_mul = 255;
    if (glucose_mgdl < 60) {
        global_mul = (uint8_t)(75U + (uint32_t)double_pulse_wave(now_ms, 100) * 180U / 255U);
    }

    uint32_t wave_cycle_ms = is_fast ? 1000U : (is_mid ? 1400U : 1950U);
    uint32_t wave_fp = (uint32_t)(((uint64_t)(now_ms % wave_cycle_ms) * 11U * 256U) / wave_cycle_ms);
    int wave_center = (int)wave_fp - 2 * 256;

    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            if (g->rows[y] & (1U << (7 - x))) {
                uint8_t boost = 230;
                if (is_moving) {
                    int proj_fp = 0;
                    if (g->flow_dx > 0) proj_fp += x * 256;
                    else if (g->flow_dx < 0) proj_fp += (7 - x) * 256;
                    if (g->flow_dy > 0) proj_fp += y * 256;
                    else if (g->flow_dy < 0) proj_fp += (7 - y) * 256;
                    if (g->flow_dx != 0 && g->flow_dy != 0) proj_fp /= 2;

                    int dist = proj_fp - wave_center;
                    if (dist < 0) dist = -dist;
                    const uint8_t base_lvl = 105U;
                    boost = base_lvl;
                    if (dist < 560) {
                        boost = (uint8_t)(255U - (uint32_t)dist * (255U - base_lvl) / 560U);
                    }
                }
                uint8_t total = (uint8_t)((uint16_t)boost * global_mul / 255U);
                set_matrix_xy(x, y, scale_rgb(color, total));
            }
        }
    }
}

static bool resolve_use_mgdl(const display_state_t *state)
{
    if (state->unit_mode == APP_UNIT_MGDL) return true;
    if (state->unit_mode == APP_UNIT_MMOL) return false;
    return state->server_units_known && state->server_units_mgdl;
}

static void render_matrix_digits_style(const display_state_t *state, uint32_t now_ms)
{
    memset(s_pixels, 0, sizeof(s_pixels));
    int mgdl = state->glucose_mgdl;
    rgb_t c = pixel_glucose_color(mgdl);
    bool use_mgdl = resolve_use_mgdl(state);
    bool is_rainbow_high = (mgdl >= 270);
    uint8_t base_hue = (uint8_t)(now_ms / 12U);

    if (use_mgdl) {
        if (mgdl < 100) {
            uint8_t mul = 255;
            if (mgdl < 60) {
                mul = (uint8_t)(85U + (uint32_t)double_pulse_wave(now_ms, 100) * 170U / 255U);
            } else if (mgdl < 80) {
                uint16_t ph = effect_phase(now_ms, 35, 5000, 1800, false);
                mul = (uint8_t)(175U + (uint32_t)smoothstep8(triangle8(ph)) * 80U / 255U);
            }
            rgb_t dc = scale_rgb(c, mul);
            draw_digit_3x5((mgdl / 10) % 10, 0, 1, dc);
            draw_digit_3x5(mgdl % 10, 4, 1, dc);
        } else {
            const uint32_t step_ms = 220;
            int col = (int)((now_ms / step_ms) % 23U);
            if (col < 19) {
                int cursor = 8 - col;
                int h = (mgdl / 100) % 10;
                int t = (mgdl / 10) % 10;
                int o = mgdl % 10;
                if (is_rainbow_high) {
                    draw_digit_3x5_rainbow(h, cursor, 1, base_hue, 28);
                    draw_digit_3x5_rainbow(t, cursor + 4, 1, base_hue, 28);
                    draw_digit_3x5_rainbow(o, cursor + 8, 1, base_hue, 28);
                } else {
                    draw_digit_3x5(h, cursor, 1, c);
                    draw_digit_3x5(t, cursor + 4, 1, c);
                    draw_digit_3x5(o, cursor + 8, 1, c);
                }
            }
        }
        return;
    }

    int tenths = (mgdl * 10 + 9) / 18;
    if (tenths < 0) tenths = 0;
    if (tenths > 999) tenths = 999;
    int int_part = tenths / 10;
    int frac_part = tenths % 10;

    if (int_part >= 10) {
        const uint32_t step_ms = 215;
        int scroll_col = (int)((now_ms / step_ms) % 23U);
        int cursor = 8 - scroll_col;
        int oy = 1;

        if (is_rainbow_high) {
            draw_digit_3x5_rainbow((int_part / 10) % 10, cursor, oy, base_hue, 28);
            cursor += 4;
            draw_digit_3x5_rainbow(int_part % 10, cursor, oy, base_hue, 28);
            cursor += 4;
            if (cursor >= 0 && cursor < 8) {
                rgb_t dc = rainbow_wheel((uint8_t)(base_hue - (cursor + oy + 4) * 18));
                set_matrix_xy(cursor, oy + 4, scale_rgb(dc, 28));
            }
            cursor += 2;
            draw_digit_3x5_rainbow(frac_part, cursor, oy, base_hue, 28);
        } else {
            draw_digit_3x5((int_part / 10) % 10, cursor, oy, c);
            cursor += 4;
            draw_digit_3x5(int_part % 10, cursor, oy, c);
            cursor += 4;
            set_matrix_xy(cursor, oy + 4, c);
            cursor += 2;
            draw_digit_3x5(frac_part, cursor, oy, c);
        }
    } else {
        uint8_t mul = 255;
        if (mgdl < 60) {
            mul = (uint8_t)(85U + (uint32_t)double_pulse_wave(now_ms, 100) * 170U / 255U);
        } else if (mgdl >= 153 || mgdl < 80) {
            uint16_t ph = effect_phase(now_ms, 35, 5000, 1800, false);
            mul = (uint8_t)(175U + (uint32_t)smoothstep8(triangle8(ph)) * 80U / 255U);
        }
        rgb_t dc = scale_rgb(c, mul);
        draw_digit_3x5(int_part, 0, 1, dc);
        set_matrix_xy(3, 6, dc);
        draw_digit_3x5(frac_part, 5, 2, dc);
    }
}

static void render_snooze_ack(int64_t remaining_us, bool night)
{
    memset(s_pixels, 0, sizeof(s_pixels));
    uint8_t lvl = (uint8_t)(remaining_us * (night ? 14LL : 24LL) / SNOOZE_ACK_DURATION_US);
    rgb_t w = {lvl, lvl, lvl};
    set_matrix_xy(3, 3, w);
    set_matrix_xy(4, 3, w);
    set_matrix_xy(3, 4, w);
    set_matrix_xy(4, 4, w);
}

static void render_identify_flash(uint16_t count, uint32_t now_ms)
{
    bool on = ((now_ms / 220U) & 1U) == 0U;
    rgb_t white = {.red = 255, .green = 255, .blue = 255};
    if (on) {
        for (uint16_t i = 0; i < count; ++i) set_pixel(i, white, 42);
    } else {
        memset(s_pixels, 0, sizeof(s_pixels));
    }
}

static void render_config_chase(uint16_t count, uint32_t now_ms)
{
    memset(s_pixels, 0, sizeof(s_pixels));
    if (count == 0) return;
    uint16_t head = (now_ms / 80U) % count;
    static const uint8_t tail_scale[] = {CONFIG_CHASE_WHITE, 26, 12, 5};
    rgb_t white = {.red = 255, .green = 255, .blue = 255};
    for (size_t tail = 0; tail < sizeof(tail_scale); ++tail) {
        uint16_t pixel = (head + count - (tail % count)) % count;
        set_pixel(pixel, white, tail_scale[tail]);
    }
}

static void render_no_data_breathing(uint16_t count, uint32_t now_ms, bool night)
{
    uint16_t phase = effect_phase(now_ms, 42, 6500, 1800, false);
    uint8_t floor_l = night ? 1U : 2U;
    uint8_t span_l = night ? 5U : 11U;
    uint8_t level = floor_l + (uint32_t)smoothstep8(triangle8(phase)) * span_l / 255U;
    rgb_t white = {.red = 255, .green = 255, .blue = 255};
    for (uint16_t i = 0; i < count; ++i) set_pixel(i, white, level);
}

static bool render_reset_feedback(uint16_t count, int64_t started_us)
{
    int64_t elapsed_ms = (esp_timer_get_time() - started_us) / 1000;
    int64_t total_ms = RESET_PULSE_COUNT * RESET_PULSE_MS;
    rgb_t white = {.red = 255, .green = 255, .blue = 255};
    if (elapsed_ms >= total_ms) {
        for (uint16_t i = 0; i < count; ++i) set_pixel(i, white, 4);
        return true;
    }
    int32_t within = elapsed_ms % RESET_PULSE_MS;
    int32_t half = RESET_PULSE_MS / 2;
    int32_t ramp = within < half ? within : RESET_PULSE_MS - within;
    uint8_t level = 2 + (uint32_t)ramp * 20 / half;
    for (uint16_t i = 0; i < count; ++i) set_pixel(i, white, level);
    return false;
}

static void render_live_glucose(const display_state_t *state,
                                int64_t now_us, uint32_t now_ms,
                                bool *out_night, bool *out_dynamic)
{
    if (now_us < state->remote_snooze_until_us) {
        memset(s_pixels, 0, sizeof(s_pixels));
        *out_dynamic = false;
        return;
    }

    bool night = false;
    bool dnd_active = is_dnd_active_now(state, &night);
    if (out_night != NULL) *out_night = night;

    bool alert_now = is_alert_reading(state->glucose_mgdl);
    bool snoozed = now_us < state->snooze_until_us;
    bool peeking = now_us < state->peek_until_us;

    if (dnd_active && !peeking && (!alert_now || snoozed)) {
        memset(s_pixels, 0, sizeof(s_pixels));
        *out_dynamic = false;
        return;
    }

    // 夜间勿扰触发高/低血糖（或手动查看）时，自动切换为整屏清晰醒目纯色
    if (night) {
        render_matrix_ambient_style(state->glucose_mgdl, state->direction,
                                    now_ms, true, alert_now, out_dynamic);
        return;
    }

    // 开启勿扰模式时，白天高/低血糖触发或手动查看 1 分钟，直接固定显示像素数字
    if (dnd_active) {
        render_matrix_digits_style(state, now_ms);
        *out_dynamic = true;
        return;
    }

    switch (state->display_style) {
    case APP_STYLE_ARROW:
        render_matrix_arrow_style(state->glucose_mgdl, state->direction, now_ms);
        *out_dynamic = true;
        break;
    case APP_STYLE_DIGITS:
        render_matrix_digits_style(state, now_ms);
        *out_dynamic = true;
        break;
    case APP_STYLE_AMBIENT:
    default:
        render_matrix_ambient_style(state->glucose_mgdl, state->direction,
                                    now_ms, false, alert_now, out_dynamic);
        break;
    }
}

static void led_task(void *arg)
{
    (void)arg;
    bool reset_notified = false;

    vTaskDelay(pdMS_TO_TICKS(20));
    memset(s_pixels, 0, sizeof(s_pixels));
    esp_err_t clear_err = transmit_pixels();
    if (clear_err != ESP_OK) {
        ESP_LOGW(TAG, "Initial LED clear skipped: %s", esp_err_to_name(clear_err));
    }

    TickType_t last_wake = xTaskGetTickCount();

    while (true) {
        int64_t now_us = esp_timer_get_time();
        uint32_t now_ms = (uint32_t)(now_us / 1000);
        display_state_t state;
        portENTER_CRITICAL(&s_state_lock);
        state = s_state;
        portEXIT_CRITICAL(&s_state_lock);

        const uint16_t count = APP_MATRIX_LED_COUNT;
        bool night = is_night_active_now(&state);
        bool dynamic_effect = false;
        bool feedback_done = false;

        if (state.mode == DISPLAY_RESET_FEEDBACK) {
            memset(s_pixels, 0, sizeof(s_pixels));
            feedback_done = render_reset_feedback(count, state.reset_started_us);
            if (feedback_done && !reset_notified) {
                xSemaphoreGive(s_reset_done);
                reset_notified = true;
            }
            night = false;
        } else if (now_us < state.identify_until_us) {
            render_identify_flash(count, now_ms);
            dynamic_effect = true;
            reset_notified = false;
            night = false;
        } else if (state.mode == DISPLAY_CONFIG) {
            render_config_chase(count, now_ms);
            dynamic_effect = true;
            reset_notified = false;
            night = false;
        } else if (now_us < state.snooze_ack_until_us) {
            render_snooze_ack(state.snooze_ack_until_us - now_us, night);
            dynamic_effect = true;
            reset_notified = false;
        } else {
            switch (state.mode) {
            case DISPLAY_GLUCOSE:
                if (sample_is_stale(&state)) {
                    render_no_data_breathing(count, now_ms, night);
                    dynamic_effect = true;
                } else {
                    render_live_glucose(&state, now_us, now_ms, &night, &dynamic_effect);
                }
                reset_notified = false;
                break;
            case DISPLAY_NO_DATA:
            default:
                render_no_data_breathing(count, now_ms, night);
                dynamic_effect = true;
                reset_notified = false;
                break;
            }
        }

        apply_power_budget(count, night ? NIGHT_MAX_CHANNEL_BUDGET : DAY_MAX_CHANNEL_BUDGET);
        esp_err_t err = transmit_pixels();
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "LED transmit failed: %s", esp_err_to_name(err));
        }

        uint32_t refresh_ms = dynamic_effect ? DYNAMIC_REFRESH_MS : EFFECT_FRAME_MS;
        xTaskDelayUntil(&last_wake, pdMS_TO_TICKS(refresh_ms));
    }
}

esp_err_t led_controller_init(uint16_t led_count)
{
    (void)led_count;
    rmt_tx_channel_config_t channel_config = {
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .gpio_num = LED_DATA_GPIO,
        .mem_block_symbols = 64,
        .resolution_hz = RMT_RESOLUTION_HZ,
        .trans_queue_depth = 2,
    };
    ESP_RETURN_ON_ERROR(rmt_new_tx_channel(&channel_config, &s_led_channel), TAG,
                        "Could not create RMT channel");

    rmt_simple_encoder_config_t encoder_config = {
        .callback = ws2812_encoder_callback,
        .min_chunk_size = 64,
    };
    ESP_RETURN_ON_ERROR(rmt_new_simple_encoder(&encoder_config, &s_led_encoder), TAG,
                        "Could not create WS2812 encoder");
    ESP_RETURN_ON_ERROR(rmt_enable(s_led_channel), TAG, "Could not enable RMT channel");

    s_reset_done = xSemaphoreCreateBinary();
    if (s_reset_done == NULL) return ESP_ERR_NO_MEM;

    memset(s_pixels, 0, sizeof(s_pixels));

    if (xTaskCreate(led_task, "led_effects", 5120, NULL, 5, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

void led_controller_apply_matrix_settings(const led_matrix_settings_t *settings)
{
    if (settings == NULL) return;
    portENTER_CRITICAL(&s_state_lock);
    if (settings->display_style < APP_STYLE_COUNT) s_state.display_style = settings->display_style;
    if (settings->unit_mode <= APP_UNIT_MGDL) s_state.unit_mode = settings->unit_mode;
    s_state.scene_enabled = settings->scene_enabled;
    if (settings->day_snooze_min == 10U || settings->day_snooze_min == 15U || settings->day_snooze_min == 30U) {
        s_state.day_snooze_min = settings->day_snooze_min;
    }
    s_state.night_enabled = settings->night_enabled;
    if (settings->night_start_min < 1440U) s_state.night_start_min = settings->night_start_min;
    if (settings->night_end_min < 1440U) s_state.night_end_min = settings->night_end_min;
    if (settings->night_snooze_min == 15U || settings->night_snooze_min == 30U ||
        settings->night_snooze_min == 45U || settings->night_snooze_min == 60U) {
        s_state.night_snooze_min = settings->night_snooze_min;
    }
    if (settings->tz_offset_min >= -720 && settings->tz_offset_min <= 840) {
        s_state.tz_offset_min = settings->tz_offset_min;
    }
    portEXIT_CRITICAL(&s_state_lock);
}

void led_controller_set_display_style(uint8_t display_style)
{
    if (display_style >= APP_STYLE_COUNT) return;
    portENTER_CRITICAL(&s_state_lock);
    s_state.display_style = display_style;
    s_state.snooze_until_us = 0;
    s_state.remote_snooze_until_us = 0;
    s_state.peek_until_us = 0;
    portEXIT_CRITICAL(&s_state_lock);
}

uint8_t led_controller_get_display_style(void)
{
    portENTER_CRITICAL(&s_state_lock);
    uint8_t style = s_state.display_style;
    portEXIT_CRITICAL(&s_state_lock);
    return style;
}

void led_controller_set_server_units(bool units_known, bool units_mgdl)
{
    portENTER_CRITICAL(&s_state_lock);
    s_state.server_units_known = units_known;
    s_state.server_units_mgdl = units_mgdl;
    portEXIT_CRITICAL(&s_state_lock);
}

void led_controller_start_identify(void)
{
    int64_t now_us = esp_timer_get_time();
    portENTER_CRITICAL(&s_state_lock);
    s_state.identify_until_us = now_us + IDENTIFY_DURATION_US;
    portEXIT_CRITICAL(&s_state_lock);
    ESP_LOGI(TAG, "Identify flash triggered for 4s");
}

void led_controller_remote_snooze(uint16_t minutes)
{
    int64_t now_us = esp_timer_get_time();
    uint16_t eff_min = minutes;
    portENTER_CRITICAL(&s_state_lock);
    if (eff_min == 0) {
        bool night = is_night_active_now(&s_state);
        eff_min = night ? s_state.night_snooze_min : s_state.day_snooze_min;
    }
    if (eff_min < 1) eff_min = 1;
    if (eff_min > 120) eff_min = 120;
    s_state.remote_snooze_until_us = now_us + (int64_t)eff_min * 60LL * 1000000LL;
    s_state.snooze_ack_until_us = now_us + SNOOZE_ACK_DURATION_US;
    s_state.peek_until_us = 0;
    portEXIT_CRITICAL(&s_state_lock);
    ESP_LOGI(TAG, "Remote snooze active for %u min", eff_min);
}

void led_controller_remote_unsnooze(void)
{
    portENTER_CRITICAL(&s_state_lock);
    s_state.remote_snooze_until_us = 0;
    s_state.snooze_until_us = 0;
    s_state.snooze_ack_until_us = 0;
    portEXIT_CRITICAL(&s_state_lock);
    ESP_LOGI(TAG, "Remote snooze cleared");
}

void led_controller_handle_short_press(bool *style_changed, uint8_t *new_style)
{
    if (style_changed != NULL) *style_changed = false;
    if (new_style != NULL) *new_style = APP_STYLE_AMBIENT;

    int64_t now_us = esp_timer_get_time();
    display_state_t snap;
    portENTER_CRITICAL(&s_state_lock);
    snap = s_state;
    portEXIT_CRITICAL(&s_state_lock);

    if (now_us < snap.remote_snooze_until_us) {
        led_controller_remote_unsnooze();
        return;
    }

    bool night = false;
    bool dnd_active = is_dnd_active_now(&snap, &night);

    if (dnd_active) {
        bool alert_now = snap.has_live_glucose &&
                         !sample_is_stale(&snap) &&
                         is_alert_reading(snap.glucose_mgdl);
        bool snoozed = now_us < snap.snooze_until_us;
        bool peeking = now_us < snap.peek_until_us;
        uint8_t snooze_mins = night ? snap.night_snooze_min : snap.day_snooze_min;
        int action = 0;

        portENTER_CRITICAL(&s_state_lock);
        if (snoozed) {
            s_state.snooze_until_us = 0;
            s_state.snooze_ack_until_us = 0;
            s_state.peek_until_us = alert_now ? 0 : (now_us + PEEK_DURATION_US);
            action = 2;
        } else if (alert_now && !peeking) {
            s_state.snooze_until_us = now_us + (int64_t)snooze_mins * 60LL * 1000000LL;
            s_state.snooze_ack_until_us = now_us + SNOOZE_ACK_DURATION_US;
            s_state.peek_until_us = 0;
            action = 1;
        } else if (peeking) {
            s_state.peek_until_us = 0;
            action = 3;
        } else {
            s_state.peek_until_us = now_us + PEEK_DURATION_US;
            action = 4;
        }
        portEXIT_CRITICAL(&s_state_lock);

        if (action == 1) ESP_LOGI(TAG, "Alert snoozed for %u min (%s)", snooze_mins, night ? "night" : "day");
        else if (action == 2) ESP_LOGI(TAG, "Alert snooze cancelled by short press");
        else if (action == 3) ESP_LOGI(TAG, "Peek dismissed by short press");
        else if (action == 4) ESP_LOGI(TAG, "Peek current glucose for 60s");
        return;
    }

    uint8_t next = (snap.display_style + 1U) % APP_STYLE_COUNT;
    led_controller_set_display_style(next);
    if (style_changed != NULL) *style_changed = true;
    if (new_style != NULL) *new_style = next;
}

void led_controller_show_config(void)
{
    portENTER_CRITICAL(&s_state_lock);
    s_state.identify_until_us = 0;
    s_state.mode = DISPLAY_CONFIG;
    portEXIT_CRITICAL(&s_state_lock);
}

void led_controller_show_no_data(void)
{
    portENTER_CRITICAL(&s_state_lock);
    s_state.mode = DISPLAY_NO_DATA;
    portEXIT_CRITICAL(&s_state_lock);
}

void led_controller_show_glucose(int glucose_mgdl, int64_t sample_timestamp_ms,
                                 const char *direction, bool reported_stale)
{
    int64_t observed_us = esp_timer_get_time();
    portENTER_CRITICAL(&s_state_lock);
    if (s_state.sample_timestamp_ms != sample_timestamp_ms) {
        s_state.sample_timestamp_ms = sample_timestamp_ms;
        s_state.sample_observed_us = observed_us;
        s_state.sample_reported_stale = reported_stale;
    } else if (reported_stale) {
        s_state.sample_reported_stale = true;
    }
    if (!is_alert_reading(glucose_mgdl)) {
        s_state.snooze_until_us = 0;
    }
    s_state.mode = DISPLAY_GLUCOSE;
    s_state.glucose_mgdl = glucose_mgdl;
    s_state.has_live_glucose = true;
    strlcpy(s_state.direction, direction != NULL ? direction : "Unknown",
            sizeof(s_state.direction));
    portEXIT_CRITICAL(&s_state_lock);
}

void led_controller_start_reset_feedback(void)
{
    xSemaphoreTake(s_reset_done, 0);
    portENTER_CRITICAL(&s_state_lock);
    s_state.identify_until_us = 0;
    s_state.mode = DISPLAY_RESET_FEEDBACK;
    s_state.reset_started_us = esp_timer_get_time();
    portEXIT_CRITICAL(&s_state_lock);
}

bool led_controller_wait_reset_feedback(uint32_t timeout_ms)
{
    return xSemaphoreTake(s_reset_done, pdMS_TO_TICKS(timeout_ms)) == pdTRUE;
}
