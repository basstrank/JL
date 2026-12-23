#include "inspection.hpp"

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <algorithm>
#include <cstdio>

namespace {
constexpr char kTag[] = "inspection_car";
int64_t NowMs() { return esp_timer_get_time() / 1000; }
}

void Stats::Reset() {
    samples_.clear();
    samples_.reserve(config::kPointCount);
}
void Stats::Add(const EnvSample& sample) {
    samples_.push_back(sample);
}
Summary Stats::GetSummary() const {
    Summary result{};
    if (samples_.empty()) return result;
    result.count = samples_.size();
    result.min_temp = result.max_temp = samples_[0].temperature;
    result.min_humidity = result.max_humidity = samples_[0].humidity;
    for (const auto& sample : samples_) {
        result.min_temp = std::min(result.min_temp, sample.temperature);
        result.max_temp = std::max(result.max_temp, sample.temperature);
        result.min_humidity = std::min(result.min_humidity, sample.humidity);
        result.max_humidity = std::max(result.max_humidity, sample.humidity);
        result.avg_temp += sample.temperature;
        result.avg_humidity += sample.humidity;
    }
    result.avg_temp /= result.count;
    result.avg_humidity /= result.count;
    return result;
}

esp_err_t InspectionTask::Init() {
    // 电机首先初始化为停车状态，其它硬件失败时也不会自动行驶。
    auto err = motion_.Init();
    if (err != ESP_OK) return err;
    err = key_.Init();
    if (err != ESP_OK) return err;
    err = sensor_.Init();
    if (err != ESP_OK) return err;
    err = display_.Init();
    if (err != ESP_OK) return err;
    err = alarm_.Init();
    if (err != ESP_OK) return err;
    // 联调时上电检查一次，巡检统计仍使用各点停车期间的样本。
    last_sample_ms_ = NowMs();
    if constexpr (!config::kEnableMotors) {
        vTaskDelay(pdMS_TO_TICKS(config::kSampleIntervalMs));
        last_sample_ms_ = NowMs();
        float temperature = 0.0f, humidity = 0.0f;
        if (sensor_.Read(temperature, humidity)) {
            ESP_LOGI(kTag, "Bench DHT11 check: temp=%.1f C humidity=%.1f %%RH", temperature, humidity);
        } else {
            ESP_LOGW(kTag, "Bench DHT11 check could not get a sample");
        }
    }
    stats_.Reset();
    Refresh(NowMs());
    if (state_ == State::Fault) return ESP_FAIL;
    ESP_LOGI(kTag, "Motor output: %s", config::kEnableMotors ? "enabled" : "disabled (bench test)");
    ESP_LOGI(kTag, "Ready: short=gear, double=start, long=stop");
    return ESP_OK;
}

void InspectionTask::Start(int64_t now) {
    stats_.Reset();
    started_ms_ = now;
    point_ = completed_ = 0;
    warning_ = false;
    sensor_failed_ = false;
    stopped_by_key_ = false;
    alarm_.Clear();
    ESP_LOGI(kTag, "Start patrol, gear=%s, points=%d", config::kGears[gear_].name, config::kPointCount);
    StartPoint();
}

void InspectionTask::StartPoint() {
    if (display_.Probe() != ESP_OK) {
        StopForDisplayFault();
        return;
    }
    const auto& point = config::kPoints[point_];
    const auto& mode = config::kGears[gear_];
    point_has_sample_ = false;
    sensor_failed_ = false;
    state_ = State::Moving;
    ESP_LOGI(kTag, "Move to %s: L=%d%% R=%d%%, %d ms", point.name,
             std::clamp(mode.speed_percent + mode.left_trim, 0, 100),
             std::clamp(mode.speed_percent + mode.right_trim, 0, 100),
             point.drive_ms[gear_]);
    motion_.Forward(mode.speed_percent, mode.left_trim, mode.right_trim);
    timer_.Start(NowMs(), point.drive_ms[gear_]);
}

void InspectionTask::Arrive() {
    motion_.Brake(config::kBrakeMs);
    state_ = State::Staying;
    int duration = config::kGears[gear_].stay_ms + config::kPoints[point_].stay_ms;
    timer_.Start(NowMs(), duration);
    ESP_LOGI(kTag, "Arrived %s, stay=%d ms", config::kPoints[point_].name, duration);
}

void InspectionTask::ReadSensor(int64_t now) {
    last_sample_ms_ = now;
    float temperature = 0.0f, humidity = 0.0f;
    if (!sensor_.Read(temperature, humidity)) {
        sensor_failed_ = true;
        ESP_LOGW(kTag, "%s DHT11 read failed; retry at next sample", config::kPoints[point_].name);
        return;
    }
    sensor_failed_ = false;
    point_has_sample_ = true;
    latest_ = {point_, temperature, humidity, NowMs() - started_ms_};
    warning_ = temperature > config::kTemperatureLimit || humidity > config::kHumidityLimit;
    ESP_LOGI(kTag, "%s temp=%.1f C humidity=%.1f %%RH alarm=%s",
             config::kPoints[point_].name, temperature, humidity, warning_ ? "ON" : "OFF");
}

void InspectionTask::FinishPoint(int64_t now) {
    motion_.Stop();
    // 每个点仅将最后一次有效读数计入统计，避免慢档采样次数影响权重。
    if (point_has_sample_) {
        stats_.Add(latest_);
        ESP_LOGI(kTag, "Recorded point %s: temp=%.1f C humidity=%.1f %%RH alarm=%s",
                 config::kPoints[point_].name, latest_.temperature, latest_.humidity,
                 warning_ ? "ON" : "OFF");
    } else {
        ESP_LOGW(kTag, "Point %s has no valid sample", config::kPoints[point_].name);
    }
    ++completed_;
    if (completed_ == config::kPointCount) {
        state_ = State::Complete;
        finished_ms_ = now;
        PrintSummary();
    } else {
        ++point_;
        StartPoint();
    }
}

void InspectionTask::EmergencyStop() {
    motion_.Stop();
    alarm_.Clear();
    warning_ = false;
    stopped_by_key_ = true;
    state_ = State::Idle;
    ESP_LOGW(kTag, "Emergency stop. Completed points: %d", completed_);
}

void InspectionTask::StopForDisplayFault() {
    motion_.Stop();
    alarm_.Clear();
    warning_ = false;
    state_ = State::Fault;
    ESP_LOGE(kTag, "OLED communication failed, motor stopped; reset after checking wiring");
}

void InspectionTask::PrintSummary() const {
    const auto result = stats_.GetSummary();
    ESP_LOGI(kTag, "Patrol complete: points=%d, valid=%d, elapsed=%lld ms",
             completed_, result.count, static_cast<long long>(finished_ms_ - started_ms_));
    if (result.count > 0) {
        ESP_LOGI(kTag, "Temp min/avg/max = %.1f / %.1f / %.1f C",
                 result.min_temp, result.avg_temp, result.max_temp);
        ESP_LOGI(kTag, "Humidity min/avg/max = %.1f / %.1f / %.1f %%RH",
                 result.min_humidity, result.avg_humidity, result.max_humidity);
    } else {
        ESP_LOGW(kTag, "No valid DHT11 samples");
    }
}

void InspectionTask::Refresh(int64_t now) {
    char rows[8][24]{};
    const char* mode = config::kGears[gear_].name;
    const char* status = "READY";
    if (state_ == State::Moving) status = config::kEnableMotors ? "MOVING" : "SIM MOVE";
    if (state_ == State::Staying) status = "STAY";
    if (state_ == State::Complete) status = "DONE";
    std::snprintf(rows[0], sizeof(rows[0]), "%s %s", mode, status);

    if (Running()) {
        std::snprintf(rows[1], sizeof(rows[1]), "%s %d/%d LEFT %dS",
                      config::kPoints[point_].name, point_ + 1, config::kPointCount, timer_.Remain(now));
        if (state_ == State::Moving) {
            std::snprintf(rows[3], sizeof(rows[3]), "SPEED %d%%", config::kGears[gear_].speed_percent);
        } else if (point_has_sample_) {
            std::snprintf(rows[3], sizeof(rows[3]), "TEMP %.1f C", latest_.temperature);
            std::snprintf(rows[4], sizeof(rows[4]), "HUM  %.1f %%RH", latest_.humidity);
            if (sensor_failed_) std::snprintf(rows[5], sizeof(rows[5]), "LAST VALID / RETRY");
        } else {
            std::snprintf(rows[3], sizeof(rows[3]), "%s", sensor_failed_ ? "DHT11 RETRY" : "DHT11 WAIT");
        }
        std::snprintf(rows[7], sizeof(rows[7]), "LONG: STOP");
    } else if (state_ == State::Complete) {
        const auto summary = stats_.GetSummary();
        std::snprintf(rows[1], sizeof(rows[1]), "POINTS %d VALID %d", completed_, summary.count);
        if (summary.count > 0) {
            std::snprintf(rows[2], sizeof(rows[2]), "T MIN %.1f MAX %.1f", summary.min_temp, summary.max_temp);
            std::snprintf(rows[3], sizeof(rows[3]), "T AVG %.1f C", summary.avg_temp);
            std::snprintf(rows[4], sizeof(rows[4]), "H MIN %.1f MAX %.1f", summary.min_humidity, summary.max_humidity);
            std::snprintf(rows[5], sizeof(rows[5]), "H AVG %.1f %%RH", summary.avg_humidity);
        } else {
            std::snprintf(rows[3], sizeof(rows[3]), "NO VALID DATA");
        }
        std::snprintf(rows[7], sizeof(rows[7]), "DOUBLE: RESTART");
    } else {
        std::snprintf(rows[1], sizeof(rows[1]), "STAY %dS SPEED %d%%",
                      config::kGears[gear_].stay_ms / 1000, config::kGears[gear_].speed_percent);
        if (stopped_by_key_) std::snprintf(rows[3], sizeof(rows[3]), "STOPPED BY KEY");
        std::snprintf(rows[6], sizeof(rows[6]), "SHORT: GEAR");
        std::snprintf(rows[7], sizeof(rows[7]), "DOUBLE: START");
    }
    if (warning_) std::snprintf(rows[6], sizeof(rows[6]), "ALERT: HIGH T/H");
    const std::array<const char*, 8> display_rows = {
        rows[0],rows[1],rows[2],rows[3],rows[4],rows[5],rows[6],rows[7]
    };
    if (!display_.Show(display_rows)) StopForDisplayFault();
}

void InspectionTask::Run() {
    if (state_ == State::Fault) return;
    int64_t now = NowMs();
    const auto event = key_.Scan(now);
    if (event == KeyEvent::Long) {
        EmergencyStop();
    } else if (!Running() && event == KeyEvent::Short) {
        gear_ = (gear_ + 1) % config::kGearCount;
        state_ = State::Idle;
        stopped_by_key_ = warning_ = false;
        ESP_LOGI(kTag, "Gear: %s", config::kGears[gear_].name);
    } else if (!Running() && event == KeyEvent::Double) {
        Start(now);
    }

    now = NowMs();
    if (state_ == State::Moving && timer_.Expired(now)) {
        Arrive();
    }
    if (state_ == State::Staying) {
        if (!timer_.Expired(now) && now - last_sample_ms_ >= config::kSampleIntervalMs) {
            ReadSensor(now);
            now = NowMs();
        }
        if (timer_.Expired(now)) FinishPoint(now);
    }

    alarm_.Update(warning_, now);
    if (state_ != State::Fault && (event != KeyEvent::None || now - last_display_ms_ >= 150)) {
        Refresh(now);
        last_display_ms_ = now;
    }
}
