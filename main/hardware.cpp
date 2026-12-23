#include "hardware.hpp"

#include "driver/ledc.h"
#include "driver/rmt_encoder.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <algorithm>
#include <cstring>

namespace {
constexpr char kTag[] = "hardware";
constexpr gpio_num_t kMotorPins[] = {
    config::kMotorLeftForward, config::kMotorLeftBackward,
    config::kMotorRightForward, config::kMotorRightBackward
};
constexpr int kDutyMax = 255;

// 5×7 点阵，按列存储。界面仅使用数字、大写字母和少量符号。
const uint8_t kDigits[10][5] = {
    {0x3E,0x51,0x49,0x45,0x3E}, {0x00,0x42,0x7F,0x40,0x00},
    {0x42,0x61,0x51,0x49,0x46}, {0x21,0x41,0x45,0x4B,0x31},
    {0x18,0x14,0x12,0x7F,0x10}, {0x27,0x45,0x45,0x45,0x39},
    {0x3C,0x4A,0x49,0x49,0x30}, {0x01,0x71,0x09,0x05,0x03},
    {0x36,0x49,0x49,0x49,0x36}, {0x06,0x49,0x49,0x29,0x1E}
};
const uint8_t kLetters[26][5] = {
    {0x7E,0x11,0x11,0x11,0x7E}, {0x7F,0x49,0x49,0x49,0x36},
    {0x3E,0x41,0x41,0x41,0x22}, {0x7F,0x41,0x41,0x22,0x1C},
    {0x7F,0x49,0x49,0x49,0x41}, {0x7F,0x09,0x09,0x09,0x01},
    {0x3E,0x41,0x49,0x49,0x7A}, {0x7F,0x08,0x08,0x08,0x7F},
    {0x00,0x41,0x7F,0x41,0x00}, {0x20,0x40,0x41,0x3F,0x01},
    {0x7F,0x08,0x14,0x22,0x41}, {0x7F,0x40,0x40,0x40,0x40},
    {0x7F,0x02,0x0C,0x02,0x7F}, {0x7F,0x04,0x08,0x10,0x7F},
    {0x3E,0x41,0x41,0x41,0x3E}, {0x7F,0x09,0x09,0x09,0x06},
    {0x3E,0x41,0x51,0x21,0x5E}, {0x7F,0x09,0x19,0x29,0x46},
    {0x46,0x49,0x49,0x49,0x31}, {0x01,0x01,0x7F,0x01,0x01},
    {0x3F,0x40,0x40,0x40,0x3F}, {0x1F,0x20,0x40,0x20,0x1F},
    {0x3F,0x40,0x38,0x40,0x3F}, {0x63,0x14,0x08,0x14,0x63},
    {0x07,0x08,0x70,0x08,0x07}, {0x61,0x51,0x49,0x45,0x43}
};

const uint8_t* Glyph(char c) {
    if (c >= '0' && c <= '9') return kDigits[c - '0'];
    if (c >= 'a' && c <= 'z') c = c - 'a' + 'A';
    if (c >= 'A' && c <= 'Z') return kLetters[c - 'A'];
    static constexpr uint8_t space[] = {0,0,0,0,0};
    static constexpr uint8_t colon[] = {0,0x36,0x36,0,0};
    static constexpr uint8_t dot[] = {0,0x60,0x60,0,0};
    static constexpr uint8_t dash[] = {8,8,8,8,8};
    static constexpr uint8_t slash[] = {0x20,0x10,8,4,2};
    static constexpr uint8_t percent[] = {0x63,0x13,8,0x64,0x63};
    static constexpr uint8_t bang[] = {0,0,0x5F,0,0};
    static constexpr uint8_t question[] = {2,1,0x51,9,6};
    switch (c) {
        case ' ': return space;
        case ':': return colon;
        case '.': return dot;
        case '-': return dash;
        case '/': return slash;
        case '%': return percent;
        case '!': return bang;
        default: return question;
    }
}
}

esp_err_t Key::Init() {
    gpio_config_t cfg{};
    cfg.pin_bit_mask = 1ULL << config::kBootPin;
    cfg.mode = GPIO_MODE_INPUT;
    cfg.pull_up_en = GPIO_PULLUP_ENABLE;
    const esp_err_t result = gpio_config(&cfg);
    raw_ = stable_ = gpio_get_level(config::kBootPin) == 0;
    // 上电时 BOOT 已被按下，必须先松开才识别事件。
    armed_ = !stable_;
    return result;
}

KeyEvent Key::Scan(int64_t now) {
    const bool raw = gpio_get_level(config::kBootPin) == 0;
    if (raw != raw_) {
        raw_ = raw;
        raw_changed_ = now;
    }
    // 如果第二次按下已经超过双击窗口，先交付前一次短按。
    if (waiting_second_ && !stable_ && raw_ &&
        raw_changed_ - released_at_ > config::kDoubleClickMs) {
        waiting_second_ = false;
        return KeyEvent::Short;
    }
    if (raw_ != stable_ && now - raw_changed_ >= config::kDebounceMs) {
        stable_ = raw_;
        if (!armed_) {
            if (!stable_) armed_ = true;
            return KeyEvent::None;
        }
        if (stable_) {
            pressed_at_ = now;
            long_sent_ = false;
            second_press_ = waiting_second_ && raw_changed_ - released_at_ <= config::kDoubleClickMs;
            if (second_press_) waiting_second_ = false;
        } else if (!long_sent_) {
            if (second_press_) {
                second_press_ = false;
                return KeyEvent::Double;
            }
            waiting_second_ = true;
            released_at_ = now;
        }
    }
    if (!armed_) return KeyEvent::None;
    if (stable_ && !long_sent_ && now - pressed_at_ >= config::kLongPressMs) {
        long_sent_ = true;
        waiting_second_ = second_press_ = false;
        return KeyEvent::Long;
    }
    if (waiting_second_ && !stable_ && !raw_ && now - released_at_ >= config::kDoubleClickMs) {
        waiting_second_ = false;
        return KeyEvent::Short;
    }
    return KeyEvent::None;
}

esp_err_t Motion::Init() {
    gpio_config_t gpio{};
    for (auto pin : kMotorPins) gpio.pin_bit_mask |= 1ULL << pin;
    gpio.mode = GPIO_MODE_OUTPUT;
    esp_err_t err = gpio_config(&gpio);
    if (err != ESP_OK) return err;
    for (auto pin : kMotorPins) gpio_set_level(pin, 0);
    if constexpr (!config::kEnableMotors) return ESP_OK;

    ledc_timer_config_t timer{};
    timer.speed_mode = LEDC_LOW_SPEED_MODE;
    timer.duty_resolution = LEDC_TIMER_8_BIT;
    timer.timer_num = LEDC_TIMER_0;
    timer.freq_hz = config::kPwmFrequency;
    timer.clk_cfg = LEDC_AUTO_CLK;
    err = ledc_timer_config(&timer);
    if (err != ESP_OK) return err;
    for (int i = 0; i < 4; ++i) {
        ledc_channel_config_t channel{};
        channel.gpio_num = kMotorPins[i];
        channel.speed_mode = LEDC_LOW_SPEED_MODE;
        channel.channel = static_cast<ledc_channel_t>(i);
        channel.timer_sel = LEDC_TIMER_0;
        channel.duty = 0;
        err = ledc_channel_config(&channel);
        if (err != ESP_OK) return err;
    }
    Stop();
    return ESP_OK;
}

void Motion::SetWheel(int first, int percent) {
    if constexpr (!config::kEnableMotors) return;

    percent = std::clamp(percent, -100, 100);
    const auto forward = static_cast<ledc_channel_t>(first);
    const auto backward = static_cast<ledc_channel_t>(first + 1);
    // 先关闭反方向，避免同一侧驱动器两路同时导通。
    const auto set_duty = [](ledc_channel_t ch, int duty) {
        ESP_ERROR_CHECK(ledc_set_duty(LEDC_LOW_SPEED_MODE, ch, duty));
        ESP_ERROR_CHECK(ledc_update_duty(LEDC_LOW_SPEED_MODE, ch));
    };
    if (percent >= 0) {
        set_duty(backward, 0);
        set_duty(forward, percent * kDutyMax / 100);
    } else {
        set_duty(forward, 0);
        set_duty(backward, -percent * kDutyMax / 100);
    }
}
void Motion::SetLeftSpeed(int percent) {
    SetWheel(0, config::kReverseLeft ? -percent : percent);
}
void Motion::SetRightSpeed(int percent) {
    SetWheel(2, config::kReverseRight ? -percent : percent);
}
void Motion::Forward(int percent, int left_trim, int right_trim) {
    SetLeftSpeed(std::clamp(percent + left_trim, 0, 100));
    SetRightSpeed(std::clamp(percent + right_trim, 0, 100));
}
void Motion::Brake(int duration_ms) {
    if constexpr (!config::kEnableMotors) return;
    // TC1508A 真值表：IN1=IN2=1 为能耗制动，短接电机两端消除惯性滑行。
    for (int i = 0; i < 4; ++i) {
        const auto ch = static_cast<ledc_channel_t>(i);
        ESP_ERROR_CHECK(ledc_set_duty(LEDC_LOW_SPEED_MODE, ch, kDutyMax));
        ESP_ERROR_CHECK(ledc_update_duty(LEDC_LOW_SPEED_MODE, ch));
    }
    if (duration_ms > 0) vTaskDelay(pdMS_TO_TICKS(duration_ms));
    Stop();
}
void Motion::Stop() {
    SetLeftSpeed(0);
    SetRightSpeed(0);
}

esp_err_t Dht11::Init() {
    gpio_config_t cfg{};
    cfg.pin_bit_mask = 1ULL << config::kDhtPin;
    cfg.mode = GPIO_MODE_INPUT_OUTPUT_OD;
    cfg.pull_up_en = GPIO_PULLUP_ENABLE;
    const auto err = gpio_config(&cfg);
    if (err == ESP_OK) gpio_set_level(config::kDhtPin, 1);
    return err;
}
bool Dht11::WaitWhile(int level, int timeout_us) {
    const int64_t end = esp_timer_get_time() + timeout_us;
    while (gpio_get_level(config::kDhtPin) == level) {
        if (esp_timer_get_time() >= end) return false;
    }
    return true;
}

const char* Dht11::ReadFrame(std::array<uint8_t, 5>& bytes) {
    gpio_set_level(config::kDhtPin, 1); // 开漏释放总线
    if (!WaitWhile(0, 20)) return "DATA stayed low after release";
    if (!WaitWhile(1, 120)) return "no sensor response";
    if (!WaitWhile(0, 120) || !WaitWhile(1, 120)) return "incomplete response pulse";

    for (size_t bit = 0; bit < bytes.size() * 8; ++bit) {
        if (!WaitWhile(0, 100)) return "data bit did not rise";
        const int64_t start = esp_timer_get_time();
        if (!WaitWhile(1, 120)) return "data bit did not fall";
        auto& byte = bytes[bit / 8];
        byte = (byte << 1) | (esp_timer_get_time() - start > 45 ? 1 : 0);
    }
    return nullptr;
}

bool Dht11::Read(float& temp, float& humidity) {
    if (gpio_get_level(config::kDhtPin) == 0) {
        ESP_LOGW(kTag, "DHT11 GPIO%d: DATA held low while idle", config::kDhtPin);
        return false;
    }

    std::array<uint8_t, 5> bytes{};
    gpio_set_level(config::kDhtPin, 0);
    vTaskDelay(pdMS_TO_TICKS(25));
    // 在临界区内测量有超时上限的脉冲，减少任务切换造成的时序误差。
    static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
    portENTER_CRITICAL(&mux);
    const char* error = ReadFrame(bytes);
    portEXIT_CRITICAL(&mux);

    if (error) {
        ESP_LOGW(kTag, "DHT11 GPIO%d: %s", config::kDhtPin, error);
        return false;
    }
    if (static_cast<uint8_t>(bytes[0] + bytes[1] + bytes[2] + bytes[3]) != bytes[4]) {
        ESP_LOGW(kTag, "DHT11 GPIO%d: checksum mismatch", config::kDhtPin);
        return false;
    }

    const float measured_humidity = bytes[0] + bytes[1] / 10.0f;
    const float measured_temp = bytes[2] + bytes[3] / 10.0f;
    if (bytes[1] > 9 || bytes[3] > 9 || measured_humidity > 100 || measured_temp > 60) {
        ESP_LOGW(kTag, "DHT11 GPIO%d: sample out of range", config::kDhtPin);
        return false;
    }
    humidity = measured_humidity;
    temp = measured_temp;
    return true;
}

esp_err_t Display::Command(const uint8_t* commands, size_t size) {
    uint8_t data[32]{};
    if (size > sizeof(data) - 1) return ESP_ERR_INVALID_SIZE;
    std::memcpy(data + 1, commands, size);
    return i2c_master_transmit(device_, data, size + 1, 15);
}
esp_err_t Display::Init() {
    i2c_master_bus_config_t bus{};
    bus.i2c_port = I2C_NUM_0;
    bus.sda_io_num = config::kOledSda;
    bus.scl_io_num = config::kOledScl;
    bus.clk_source = I2C_CLK_SRC_DEFAULT;
    bus.glitch_ignore_cnt = 7;
    bus.flags.enable_internal_pullup = true;
    auto err = i2c_new_master_bus(&bus, &bus_);
    if (err != ESP_OK) return err;
    i2c_device_config_t device{};
    device.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    device.device_address = config::kOledAddress;
    device.scl_speed_hz = 400000;
    err = i2c_master_bus_add_device(bus_, &device, &device_);
    if (err != ESP_OK) return err;
    err = Probe();
    if (err != ESP_OK) return err;
    const uint8_t init[] = {
        0xAE,0xD5,0x80,0xA8,0x3F,0xD3,0,0x40,0x8D,0x14,0x20,0x02,
        static_cast<uint8_t>(config::kOledRotate180 ? 0xA1 : 0xA0),
        static_cast<uint8_t>(config::kOledRotate180 ? 0xC8 : 0xC0),
        0xDA,0x12,0x81,0x7F,0xD9,0xF1,0xDB,0x40,0xA4,0xA6,0xAF
    };
    return Command(init, sizeof(init));
}
esp_err_t Display::Probe() {
    return i2c_master_probe(bus_, config::kOledAddress, 20);
}
bool Display::DrawPage(int page, const uint8_t* pixels) {
    const uint8_t cmd[] = {static_cast<uint8_t>(0xB0 | page),0x00,0x10};
    if (Command(cmd, sizeof(cmd)) != ESP_OK) return false;
    uint8_t packet[129]{0x40};
    std::memcpy(packet + 1, pixels, 128);
    return i2c_master_transmit(device_, packet, sizeof(packet), 15) == ESP_OK;
}
bool Display::Show(const std::array<const char*, 8>& lines) {
    // 画面沿用缓存时也检查屏幕是否还在总线上。
    if (Probe() != ESP_OK) return false;

    std::array<uint8_t, 1024> frame{};
    for (int page = 0; page < 8; ++page) {
        const char* text = lines[page];
        if (!text) continue;
        for (int i = 0; i < 21 && text[i] != '\0'; ++i)
            std::memcpy(frame.data() + page * 128 + i * 6, Glyph(text[i]), 5);
    }
    for (int page = 0; page < 8; ++page) {
        const auto offset = page * 128;
        if (first_frame_ || std::memcmp(frame.data() + offset, previous_.data() + offset, 128) != 0) {
            if (!DrawPage(page, frame.data() + offset)) {
                ESP_LOGE(kTag, "OLED page write failed");
                return false;
            }
            std::memcpy(previous_.data() + offset, frame.data() + offset, 128);
        }
    }
    first_frame_ = false;
    return true;
}

esp_err_t Alarm::Init() {
    rmt_tx_channel_config_t cfg{};
    cfg.gpio_num = config::kAlarmLed;
    cfg.clk_src = RMT_CLK_SRC_DEFAULT;
    cfg.resolution_hz = 10000000;
    cfg.mem_block_symbols = 48;
    cfg.trans_queue_depth = 1;
    auto err = rmt_new_tx_channel(&cfg, &channel_);
    if (err != ESP_OK) return err;
    rmt_bytes_encoder_config_t encoding{};
    // WS2812 10 MHz 时钟，1.2 us 每位，GRB，MSB first。
    encoding.bit0.level0 = 1;
    encoding.bit0.duration0 = 3;
    encoding.bit0.level1 = 0;
    encoding.bit0.duration1 = 9;
    encoding.bit1.level0 = 1;
    encoding.bit1.duration0 = 9;
    encoding.bit1.level1 = 0;
    encoding.bit1.duration1 = 3;
    encoding.flags.msb_first = 1;
    err = rmt_new_bytes_encoder(&encoding, &encoder_);
    if (err != ESP_OK) return err;
    err = rmt_enable(channel_);
    if (err == ESP_OK) Color(0,0,0);
    return err;
}
void Alarm::Color(uint8_t red, uint8_t green, uint8_t blue) {
    if (!channel_ || !encoder_) return;
    if (rmt_tx_wait_all_done(channel_, 10) != ESP_OK) return;
    grb_[0] = green;
    grb_[1] = red;
    grb_[2] = blue;
    rmt_transmit_config_t tx{};
    tx.loop_count = 0;
    if (rmt_transmit(channel_, encoder_, grb_, sizeof(grb_), &tx) == ESP_OK) {
        // 数据仅 24 位。结束后保持低电平，下一次刷新间隔至少 10ms。
        if (rmt_tx_wait_all_done(channel_, 10) != ESP_OK) ESP_LOGW(kTag, "LED transmission timed out");
    }
}
void Alarm::Update(bool warning, int64_t now_ms) {
    const bool on = warning && (now_ms / 300) % 2 == 0;
    if (on != lit_) {
        Color(on ? 32 : 0, 0, 0);
        lit_ = on;
    }
}
void Alarm::Clear() {
    if (lit_) Color(0,0,0);
    lit_ = false;
}
