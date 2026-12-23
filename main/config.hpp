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
inline constexpr int kPwmFrequency = 2000;
inline constexpr int kBrakeMs = 80; // TC1508A 双高能耗制动时长，抑制停转滑行差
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
    int left_trim;  // 左轮分档占空比补偿
    int right_trim; // 右轮分档占空比补偿
};

// 按实车地面测试分档补偿，抵消不同占空比下的电机非线性差速。
inline constexpr Gear kGears[] = {
    {"SLOW", 78, 8000, 11, 0},  // 左 89% / 右 78%（二分取中：+9 左偏 / +13 右偏）
    {"NORMAL", 88, 6000, 5, 0}, // 左 93% / 右 88%（已验证特别好，保持不变）
    {"FAST", 95, 4000, 4, 0}    // 左 99% / 右 95%（二分取中：+3 左偏 / +5 右偏）
};

struct InspectionPoint {
    const char* name;
    int drive_ms[3]; // 慢速、标准、快速各自的前进时间
    int stay_ms;     // 附加停留时间，通常为 0
};

// 小场地演示标定值：三档均以 10 / 15 / 20 cm 为目标停靠距离。
inline constexpr InspectionPoint kPoints[] = {
    {"P1", {590, 500, 410}, 0},
    {"P2", {840, 725, 575}, 0},
    {"P3", {1090, 985, 740}, 0}
};

inline constexpr int kGearCount = sizeof(kGears) / sizeof(kGears[0]);
inline constexpr int kPointCount = sizeof(kPoints) / sizeof(kPoints[0]);

}
