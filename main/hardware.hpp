#pragma once

#include "config.hpp"
#include "driver/i2c_master.h"
#include "driver/rmt_tx.h"
#include "esp_err.h"
#include <array>
#include <cstdint>

enum class KeyEvent { None, Short, Double, Long };

class Key {
public:
    esp_err_t Init();
    KeyEvent Scan(int64_t now_ms);
private:
    bool raw_ = false;
    bool stable_ = false;
    bool armed_ = false;
    bool long_sent_ = false;
    bool waiting_second_ = false;
    bool second_press_ = false;
    int64_t raw_changed_ = 0;
    int64_t pressed_at_ = 0;
    int64_t released_at_ = 0;
};

class Motion {
public:
    esp_err_t Init();
    void SetLeftSpeed(int percent);
    void SetRightSpeed(int percent);
    void Forward(int percent, int left_trim = 0, int right_trim = 0);
    void Brake(int duration_ms);
    void Stop();
private:
    void SetWheel(int first_channel, int percent);
};

class Dht11 {
public:
    esp_err_t Init();
    bool Read(float& temp, float& humidity);
private:
    bool WaitWhile(int level, int timeout_us);
    const char* ReadFrame(std::array<uint8_t, 5>& bytes);
};

class Display {
public:
    esp_err_t Init();
    esp_err_t Probe();
    // 128x64 的 SSD1306，每行最多 21 个 ASCII 字符。
    bool Show(const std::array<const char*, 8>& lines);
private:
    esp_err_t Command(const uint8_t* commands, size_t size);
    bool DrawPage(int page, const uint8_t* pixels);
    i2c_master_bus_handle_t bus_ = nullptr;
    i2c_master_dev_handle_t device_ = nullptr;
    std::array<uint8_t, 1024> previous_{};
    bool first_frame_ = true;
};

class Alarm {
public:
    esp_err_t Init();
    void Update(bool warning, int64_t now_ms);
    void Clear();
private:
    void Color(uint8_t red, uint8_t green, uint8_t blue);
    rmt_channel_handle_t channel_ = nullptr;
    rmt_encoder_handle_t encoder_ = nullptr;
    bool lit_ = false;
    uint8_t grb_[3]{};
};
