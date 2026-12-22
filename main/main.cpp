#include "inspection.hpp"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

extern "C" void app_main()
{
    static InspectionTask task;
    esp_err_t err = task.Init();
    if (err != ESP_OK) {
        ESP_LOGE("inspection_car", "Init failed: %s", esp_err_to_name(err));
        return;
    }

    // 按键、行驶和倒计时由同一状态机管理。
    // 不在运行流程中使用整段延时，便于及时响应急停。
    while (true) {
        task.Run();
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
