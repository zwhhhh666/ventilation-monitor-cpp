// Sensor.h  —— 只放被测的核心逻辑，不含 main / 不含 wcout 打印
#pragma once
#include <string>
#include <vector>
#include <algorithm>

using namespace std;

// 状态枚举
enum class SensorState { NORMAL = 0, WARNING = 1, ACCIDENT = 2 };

// 数据生成策略（Strategy）
class DataStrategy {
public:
    virtual double getValue() = 0;
};

// 传感器类（被测主体）
class Sensor {
public:
    Sensor(const wstring& name, double warn, double acc, const wstring& unit)
        : name(name), warningThreshold(warn), accidentThreshold(acc), unit(unit) {}

    void setManualValue(double val) {
        currentValue = val;
        updateState();
        updateStats(currentValue);
    }

    void updateState() {
        if (accidentThreshold > 0 && currentValue > accidentThreshold) state = SensorState::ACCIDENT;
        else if (warningThreshold > 0 && currentValue > warningThreshold) state = SensorState::WARNING;
        else state = SensorState::NORMAL;
    }

    void updateStats(double val) const {
        if (count == 0) minVal = maxVal = val;
        sum += val; count++;
        minVal = min(minVal, val);
        maxVal = max(maxVal, val);
    }

    wstring getName() const { return name; }
    double getValue() const { return currentValue; }
    SensorState getState() const { return state; }
    double getAverage() const { return count > 0 ? sum / count : 0; }
    double getMin() const { return minVal; }
    double getMax() const { return maxVal; }
    double getWarningThreshold() const { return warningThreshold; }
    double getAccidentThreshold() const { return accidentThreshold; }

private:
    wstring name;
    double warningThreshold;
    double accidentThreshold;
    wstring unit;
    double currentValue = 0.0;
    SensorState state = SensorState::NORMAL;
    mutable double sum = 0.0;
    mutable int count = 0;
    mutable double minVal = 0.0;
    mutable double maxVal = 0.0;
};