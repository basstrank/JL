#pragma once

#include "hardware.hpp"
#include <vector>

class Timer {
public:
    void Start(int64_t now, int duration_ms) { deadline_ = now + duration_ms; }
    bool Expired(int64_t now) const { return now >= deadline_; }
    int Remain(int64_t now) const {
        return Expired(now) ? 0 : static_cast<int>((deadline_ - now + 999) / 1000);
    }
private:
    int64_t deadline_ = 0;
};

struct EnvSample {
    int point_index;
    float temperature;
    float humidity;
    int64_t time_ms;
};

struct Summary {
    int count = 0;
    float min_temp = 0, max_temp = 0, avg_temp = 0;
    float min_humidity = 0, max_humidity = 0, avg_humidity = 0;
};

class Stats {
public:
    void Reset();
    void Add(const EnvSample& sample);
    Summary GetSummary() const;
private:
    std::vector<EnvSample> samples_;
};

class InspectionTask {
public:
    esp_err_t Init();
    void Run();
private:
    enum class State { Idle, Moving, Staying, Complete, Fault };
    void Start(int64_t now);
    void StartPoint();
    void Arrive();
    void FinishPoint(int64_t now);
    void ReadSensor(int64_t now);
    void EmergencyStop();
    void StopForDisplayFault();
    void Refresh(int64_t now);
    bool Running() const { return state_ == State::Moving || state_ == State::Staying; }
    void PrintSummary() const;

    Key key_;
    Motion motion_;
    Dht11 sensor_;
    Display display_;
    Alarm alarm_;
    Timer timer_;
    Stats stats_;
    State state_ = State::Idle;
    int gear_ = 1;
    int point_ = 0;
    int completed_ = 0;
    int64_t last_sample_ms_ = 0;
    int64_t last_display_ms_ = 0;
    int64_t started_ms_ = 0;
    int64_t finished_ms_ = 0;
    EnvSample latest_{};
    bool point_has_sample_ = false;
    bool sensor_failed_ = false;
    bool warning_ = false;
    bool stopped_by_key_ = false;
};
