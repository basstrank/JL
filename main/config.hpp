#pragma once

#include "driver/gpio.h"

namespace config {

// 与课程 qebabe-xiaoche 主板一致，调试前逐项核对实际接线。
inline constexpr gpio_num_t kBootPin = GPIO_NUM_0;
inline constexpr gpio_num_t kMotorLeftForward = GPIO_NUM_12;
inline constexpr gpio_num_t kMotorLeftBackward = GPIO_NUM_13;
inline constexpr gpio_num_t kMotorRightForward = GPIO_NUM_14;
inline constexpr gpio_num_t kMotorRightBackward = GPIO_NUM_21;
inline constexpr gpio_num_t kOledSda = GPIO_NUM_41;
inline constexpr gpio_num_t kOledScl = GPIO_NUM_42;
inline constexpr gpio_num_t kDhtPin = GPIO_NUM_10;
inline constexpr gpio_num_t kAlarmLed = GPIO_NUM_48; // 板载 WS2812 RGB
inline constexpr int kOledAddress = 0x3C;
inline constexpr bool kOledRotate180 = true;

// 接线、电机方向或实车跑偏时，在这里调节。
#ifdef JL_BENCH_TEST
inline constexpr bool kEnableMotors = false;
#else
inline constexpr bool kEnableMotors = true; // false 时仅演练巡检流程，不驱动电机
#endif
inline constexpr bool kReverseLeft = false;
inline constexpr bool kReverseRight = false;
inline constexpr int kLeftTrim = 0;
inline constexpr int kRightTrim = 0;
inline constexpr int kPwmFrequency = 2000;
inline constexpr int kDebounceMs = 30;
inline constexpr int kDoubleClickMs = 350;
inline constexpr int kLongPressMs = 800;
inline constexpr int kSampleIntervalMs = 2200;
inline constexpr float kTemperatureLimit = 30.0f;
inline constexpr float kHumidityLimit = 70.0f;

struct Gear {
    const char* name;
    int speed_percent;
    int stay_ms;
};

inline constexpr Gear kGears[] = {
    {"SLOW", 60, 8000},
    {"NORMAL", 70, 6000},
    {"FAST", 80, 4000}
};

struct InspectionPoint {
    const char* name;
    int drive_ms[3]; // 慢速、标准、快速各自的前进时间
    int stay_ms;     // 附加停留时间，通常为 0
};

// 初始试车值，按地面实测距离和速度标定后再修改。
inline constexpr InspectionPoint kPoints[] = {
    {"P1", {600, 500, 450}, 0},
    {"P2", {850, 750, 650}, 0},
    {"P3", {1050, 900, 800}, 0}
};

inline constexpr int kGearCount = sizeof(kGears) / sizeof(kGears[0]);
inline constexpr int kPointCount = sizeof(kPoints) / sizeof(kPoints[0]);

}
