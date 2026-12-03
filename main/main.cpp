#include "esp_log.h"

namespace {
constexpr char kTag[] = "inspection_car";
}

extern "C" void app_main()
{
    ESP_LOGI(kTag, "Smart inspection car firmware ready.");
}
