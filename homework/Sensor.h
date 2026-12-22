// Sensor.h
// Основная доменная логика системы мониторинга вентиляции.
// 通风监控系统核心领域逻辑。
//
// Файл не содержит main и может использоваться как консольным приложением,
// так и модульными тестами GoogleTest.

#pragma once

#include <algorithm>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <numeric>
#include <sstream>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

// ==================== Кодировки и время / 编码与时间 ====================

inline std::wstring utf8ToWide(const std::string& value) {
    if (value.empty()) return L"";
#ifdef _WIN32
    int size = MultiByteToWideChar(CP_UTF8, 0, value.c_str(),
                                   static_cast<int>(value.size()), nullptr, 0);
    if (size <= 0) return L"";
    std::wstring result(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, value.c_str(), static_cast<int>(value.size()),
                        result.data(), size);
    return result;
#else
    return std::wstring(value.begin(), value.end());
#endif
}

inline std::string wideToUtf8(const std::wstring& value) {
    if (value.empty()) return "";
#ifdef _WIN32
    int size = WideCharToMultiByte(CP_UTF8, 0, value.c_str(),
                                  static_cast<int>(value.size()),
                                  nullptr, 0, nullptr, nullptr);
    if (size <= 0) return "";
    std::string result(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.c_str(), static_cast<int>(value.size()),
                        result.data(), size, nullptr, nullptr);
    return result;
#else
    return std::string(value.begin(), value.end());
#endif
}

inline std::string currentTimestamp() {
    std::time_t now = std::time(nullptr);
    std::tm localTime{};
#ifdef _WIN32
    localtime_s(&localTime, &now);
#else
    localtime_r(&now, &localTime);
#endif
    std::ostringstream oss;
    oss << std::put_time(&localTime, "%Y-%m-%d %H:%M:%S");
    return oss.str();
}

// ==================== Состояния / 状态枚举 ====================

enum class SensorState {
    NORMAL = 0,
    WARNING = 1,
    ACCIDENT = 2
};

inline std::wstring sensorStateName(SensorState state) {
    switch (state) {
        case SensorState::NORMAL: return L"NORMAL / 正常";
        case SensorState::WARNING: return L"WARNING / 预警";
        case SensorState::ACCIDENT: return L"ACCIDENT / 事故";
    }
    return L"UNKNOWN";
}

// ==================== Стратегии получения данных / 数据策略 ====================

class DataStrategy {
public:
    virtual ~DataStrategy() = default;
    virtual double getValue() = 0;
};

class RandomStrategy : public DataStrategy {
public:
    RandomStrategy(double minValue = 0.0, double maxValue = 100.0)
        : minValue_(minValue), maxValue_(maxValue) {
        if (minValue_ > maxValue_) std::swap(minValue_, maxValue_);
    }

    double getValue() override {
        const double scale = static_cast<double>(std::rand()) / RAND_MAX;
        return minValue_ + scale * (maxValue_ - minValue_);
    }

private:
    double minValue_;
    double maxValue_;
};

// Стратегия чтения значений из текстового лог-файла.
// 从文本日志读取测量值的策略。
class LogFileStrategy : public DataStrategy {
public:
    explicit LogFileStrategy(const std::filesystem::path& path,
                             std::string label = "")
        : path_(path), label_(std::move(label)), stream_(path) {}

    bool isOpen() const { return stream_.is_open(); }
    bool eof() const { return eof_; }

    bool nextValue(double& value) {
        std::string line;
        while (std::getline(stream_, line)) {
            if (extractValue(line, value)) return true;
        }
        eof_ = true;
        return false;
    }

    double getValue() override {
        double value = 0.0;
        if (nextValue(value)) return value;
        eof_ = true;
        return 0.0;
    }

private:
    static bool parseFirstNumberAfter(const std::string& text,
                                      std::size_t start,
                                      double& value) {
        for (std::size_t i = start; i < text.size(); ++i) {
            if ((text[i] >= '0' && text[i] <= '9') || text[i] == '-' || text[i] == '.') {
                try {
                    std::size_t used = 0;
                    value = std::stod(text.substr(i), &used);
                    return used > 0;
                } catch (...) {
                    // Продолжаем поиск следующего числа.
                }
            }
        }
        return false;
    }

    bool extractValue(const std::string& line, double& value) const {
        if (!label_.empty()) {
            std::size_t labelPos = line.find(label_);
            if (labelPos == std::string::npos) return false;

            std::size_t colonPos = line.find(':', labelPos + label_.size());
            std::size_t searchPos = colonPos == std::string::npos
                                        ? labelPos + label_.size()
                                        : colonPos + 1;
            return parseFirstNumberAfter(line, searchPos, value);
        }

        // Для строки вида "61.2" или "61.2 C".
        try {
            std::size_t used = 0;
            value = std::stod(line, &used);
            return used > 0;
        } catch (...) {
            return false;
        }
    }

    std::filesystem::path path_;
    std::string label_;
    std::ifstream stream_;
    bool eof_ = false;
};

// ==================== Наблюдатели / 观察者模式 ====================

class Sensor;

class Observer {
public:
    virtual ~Observer() = default;
    virtual void update(Sensor* sensor) = 0;
};

// ==================== Датчик / 传感器 ====================

class Sensor {
public:
    Sensor(const std::wstring& name,
           double warningThreshold,
           double accidentThreshold,
           const std::wstring& unit,
           std::wstring id = L"")
        : id_(std::move(id)),
          name_(name),
          unit_(unit),
          warningThreshold_(warningThreshold),
          accidentThreshold_(accidentThreshold) {}

    ~Sensor() = default;

    void setStrategy(DataStrategy* strategy) { strategy_ = strategy; }

    // Удобное владение стратегией внутри датчика.
    // 让传感器持有自动采集策略，避免调用方管理生命周期。
    void setOwnedStrategy(std::unique_ptr<DataStrategy> strategy) {
        ownedStrategy_ = std::move(strategy);
        strategy_ = ownedStrategy_.get();
    }

    void addObserver(Observer* observer) { observers_.push_back(observer); }

    // Считать новое значение от стратегии.
    // 从自动采集策略获取新值。
    void generateValue(double dtSeconds = 0.0) {
        if (!connected_ || !strategy_) return;
        recordReading(strategy_->getValue(), dtSeconds);
    }

    // Ручной ввод также означает восстановление связи и сброс аппаратной неисправности.
    // 手动输入视为传感器恢复连接并清除设备故障标记。
    void setManualValue(double value) {
        connected_ = true;
        criticalDisconnect_ = false;
        deviceFault_ = false;
        faultReason_.clear();
        recordReading(value, 0.0);
    }

    void recordReading(double value, double dtSeconds = 0.0) {
        currentValue_ = value;
        evaluateState();
        notifyObservers();
        updateStats(value);
        integrate(value, dtSeconds);
    }

    void updateState() { evaluateState(); }

    void updateStats(double value) const {
        if (sampleCount_ == 0) {
            minValue_ = maxValue_ = value;
        } else {
            minValue_ = std::min(minValue_, value);
            maxValue_ = std::max(maxValue_, value);
        }
        sum_ += value;
        ++sampleCount_;
    }

    void integrate(double value, double dtSeconds) {
        if (dtSeconds > 0.0) timeIntegral_ += value * dtSeconds;
    }

    void resetStatistics() {
        sum_ = 0.0;
        timeIntegral_ = 0.0;
        sampleCount_ = 0;
        minValue_ = maxValue_ = 0.0;
    }

    // Обрыв связи датчика. Критический обрыв может сразу считаться аварией.
    // 传感器断线；严重断线可直接判定为事故。
    void setConnected(bool connected, bool critical = false) {
        connected_ = connected;
        criticalDisconnect_ = connected ? false : critical;
        if (connected) {
            deviceFault_ = false;
            faultReason_.clear();
        }
        evaluateState();
        notifyObservers();
    }

    // Аппаратная неисправность, например отказ вентилятора или нагревателя.
    // 设备故障，例如风机或加热器故障。
    void setFault(bool active,
                  SensorState severity = SensorState::ACCIDENT,
                  const std::wstring& reason = L"") {
        applyFault(active, severity, reason);
        evaluateState();
        notifyObservers();
    }

    void applyFault(bool active,
                    SensorState severity = SensorState::ACCIDENT,
                    const std::wstring& reason = L"") {
        deviceFault_ = active;
        forcedFaultState_ = severity;
        faultReason_ = active ? reason : L"";
    }

    void clearFault() {
        deviceFault_ = false;
        faultReason_.clear();
        evaluateState();
    }

    void notifyObservers() {
        for (Observer* observer : observers_) {
            if (observer) observer->update(this);
        }
    }

    std::wstring getId() const { return id_; }
    std::string getUtf8Id() const { return wideToUtf8(id_); }
    std::wstring getName() const { return name_; }
    std::string getUtf8Name() const { return wideToUtf8(name_); }
    std::wstring getUnit() const { return unit_; }
    std::string getUtf8Unit() const { return wideToUtf8(unit_); }
    double getValue() const { return currentValue_; }
    SensorState getState() const { return state_; }
    double getAverage() const {
        return sampleCount_ > 0 ? sum_ / sampleCount_ : 0.0;
    }
    double getMin() const { return minValue_; }
    double getMax() const { return maxValue_; }
    double getTimeIntegral() const { return timeIntegral_; }
    int getSampleCount() const { return sampleCount_; }
    double getWarningThreshold() const { return warningThreshold_; }
    double getAccidentThreshold() const { return accidentThreshold_; }
    bool isConnected() const { return connected_; }
    bool hasFault() const { return deviceFault_; }
    std::wstring getFaultReason() const { return faultReason_; }

private:
    void evaluateState() {
        if (!connected_) {
            state_ = criticalDisconnect_ ? SensorState::ACCIDENT
                                         : SensorState::WARNING;
            return;
        }

        if (deviceFault_) {
            state_ = forcedFaultState_;
            return;
        }

        if (accidentThreshold_ > 0.0 && currentValue_ > accidentThreshold_) {
            state_ = SensorState::ACCIDENT;
        } else if (warningThreshold_ > 0.0 && currentValue_ > warningThreshold_) {
            state_ = SensorState::WARNING;
        } else {
            state_ = SensorState::NORMAL;
        }
    }

    std::wstring id_;
    std::wstring name_;
    std::wstring unit_;
    double warningThreshold_;
    double accidentThreshold_;

    double currentValue_ = 0.0;
    SensorState state_ = SensorState::NORMAL;

    bool connected_ = true;
    bool criticalDisconnect_ = false;
    bool deviceFault_ = false;
    SensorState forcedFaultState_ = SensorState::ACCIDENT;
    std::wstring faultReason_;

    DataStrategy* strategy_ = nullptr;
    std::unique_ptr<DataStrategy> ownedStrategy_;
    std::vector<Observer*> observers_;

    mutable double sum_ = 0.0;
    mutable double timeIntegral_ = 0.0;
    mutable int sampleCount_ = 0;
    mutable double minValue_ = 0.0;
    mutable double maxValue_ = 0.0;
};

// ==================== Логгер / 日志器（Singleton） ====================

class Logger {
public:
    static Logger& instance() {
        static Logger logger;
        return logger;
    }

    void setFile(const std::filesystem::path& path) {
        std::error_code error;
        if (path.has_parent_path()) {
            std::filesystem::create_directories(path.parent_path(), error);
        }
        path_ = path;
        stream_.open(path, std::ios::app);
        if (stream_.is_open()) {
            log("===== Program started / 程序启动 =====");
        }
    }

    void log(const std::string& message) {
        const std::string line = "[" + currentTimestamp() + "] " + message;
        if (stream_.is_open()) {
            stream_ << line << std::endl;
        } else {
            std::cerr << line << std::endl;
        }
    }

    void logWide(const std::wstring& message) { log(wideToUtf8(message)); }

    std::filesystem::path getPath() const { return path_; }

private:
    Logger() = default;
    ~Logger() = default;
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    std::filesystem::path path_;
    std::ofstream stream_;
};

class ConsoleObserver : public Observer {
public:
    void update(Sensor* sensor) override {
        if (!sensor) return;

        const SensorState state = sensor->getState();
        if (state == SensorState::WARNING || state == SensorState::ACCIDENT) {
            std::cout << "[ALARM / 警报] " << sensor->getUtf8Name()
                      << " = " << formatValue(sensor->getValue()) << " "
                      << sensor->getUtf8Unit() << " ["
                      << wideToUtf8(sensorStateName(state)) << "]";
            if (!sensor->isConnected()) {
                std::cout << " connection lost / 传感器断线";
            }
            if (sensor->hasFault() && !sensor->getFaultReason().empty()) {
                std::cout << " reason / 原因: "
                          << wideToUtf8(sensor->getFaultReason());
            }
            std::cout << std::endl;
        } else {
            std::cout << sensor->getUtf8Name() << ": "
                      << formatValue(sensor->getValue()) << " "
                      << sensor->getUtf8Unit() << " ["
                      << wideToUtf8(sensorStateName(state)) << "]" << std::endl;
        }
    }

private:
    static std::string formatValue(double value) {
        std::ostringstream oss;
        oss << std::fixed << std::setprecision(2) << value;
        return oss.str();
    }
};

class FileObserver : public Observer {
public:
    void update(Sensor* sensor) override {
        if (!sensor) return;

        const std::string id = sensor->getUtf8Id();
        const std::string name = sensor->getUtf8Name();
        const std::string unit = sensor->getUtf8Unit();
        const std::string state = std::to_string(static_cast<int>(sensor->getState()));

        std::ostringstream message;
        message << "sensor=" << (id.empty() ? name : id)
                << " name=\"" << name << "\""
                << " value=" << sensor->getValue()
                << " unit=\"" << unit << "\""
                << " state=" << state
                << " connected=" << (sensor->isConnected() ? 1 : 0)
                << " fault=" << (sensor->hasFault() ? 1 : 0);

        if (sensor->getState() == SensorState::WARNING ||
            sensor->getState() == SensorState::ACCIDENT) {
            Logger::instance().log("[ALARM] " + message.str());
        } else {
            Logger::instance().log(message.str());
        }
    }
};

// ==================== Конфигурация / 配置文件模型 ====================

struct SensorConfig {
    std::string id;
    std::wstring name;
    std::wstring unit;
    double warning = 0.0;
    double accident = 0.0;
    double minValue = 0.0;
    double maxValue = 100.0;
    bool hasRange = false;
    bool enabled = true;
};

struct AppConfig {
    double intervalSeconds = 60.0;
    double roomVolumeM3 = 120.0;
    double designSupplyFlowM3h = 1200.0;
    double designExhaustFlowM3h = 1100.0;
    double designFanRpm = 1450.0;
    double minimumOperatingFanRpm = 300.0;
    std::wstring logFile = L"log.txt";
    std::wstring reportFile = L"reports/monitoring-report.txt";
    std::wstring maintenanceFile = L"docs/filter-maintenance-log.csv";
    std::vector<SensorConfig> sensors;

    static AppConfig defaultConfig() {
        AppConfig config;
        config.sensors = {
            {"supply_temp", L"Supply air temperature / 送风温度", L"°C",
             60.0, 75.0, 20.0, 82.0, true, true},
            {"humidity", L"Supply humidity / 送风湿度", L"%",
             70.0, 85.0, 35.0, 92.0, true, true},
            {"filter_pressure", L"Filter differential pressure / 过滤器压差", L"Pa",
             250.0, 400.0, 80.0, 430.0, true, true},
            {"supply_fan_speed", L"Supply fan speed / 送风机转速", L"rpm",
             0.0, 0.0, 650.0, 1450.0, true, true},
            {"exhaust_fan_speed", L"Exhaust fan speed / 排风机转速", L"rpm",
             0.0, 0.0, 650.0, 1450.0, true, true},
            {"heater_temp", L"Heater temperature / 加热器温度", L"°C",
             60.0, 75.0, 25.0, 82.0, true, true}
        };
        return config;
    }
};

class ConfigLoader {
public:
    static AppConfig loadOrDefault(const std::filesystem::path& path,
                                   std::vector<std::string>* warnings = nullptr) {
        std::error_code error;
        if (!std::filesystem::exists(path, error)) {
            if (warnings) {
                warnings->push_back("Config file not found, defaults used: " +
                                     path.string());
            }
            return AppConfig::defaultConfig();
        }

        try {
            return load(path);
        } catch (const std::exception& ex) {
            if (warnings) {
                warnings->push_back(std::string("Config parse error, defaults used: ") +
                                     ex.what());
            }
            return AppConfig::defaultConfig();
        }
    }

    static AppConfig load(const std::filesystem::path& path) {
        std::ifstream file(path);
        if (!file.is_open()) {
            throw std::runtime_error("Cannot open config file: " + path.string());
        }

        AppConfig config;
        std::map<std::string, SensorConfig> sensors;
        std::string line;

        while (std::getline(file, line)) {
            line = trim(line);
            if (line.empty() || line[0] == '#' || line[0] == ';') continue;

            const std::size_t equalPos = line.find('=');
            if (equalPos == std::string::npos) continue;

            const std::string key = trim(line.substr(0, equalPos));
            const std::string value = trim(line.substr(equalPos + 1));

            if (key == "simulation.interval_seconds") {
                config.intervalSeconds = toDouble(value, config.intervalSeconds);
            } else if (key == "room.volume_m3") {
                config.roomVolumeM3 = toDouble(value, config.roomVolumeM3);
            } else if (key == "fan.design_supply_flow_m3h") {
                config.designSupplyFlowM3h = toDouble(value, config.designSupplyFlowM3h);
            } else if (key == "fan.design_exhaust_flow_m3h") {
                config.designExhaustFlowM3h = toDouble(value, config.designExhaustFlowM3h);
            } else if (key == "fan.design_rpm") {
                config.designFanRpm = toDouble(value, config.designFanRpm);
            } else if (key == "fan.minimum_operating_rpm") {
                config.minimumOperatingFanRpm =
                    toDouble(value, config.minimumOperatingFanRpm);
            } else if (key == "output.log_file") {
                config.logFile = utf8ToWide(value);
            } else if (key == "output.report_file") {
                config.reportFile = utf8ToWide(value);
            } else if (key == "output.maintenance_file") {
                config.maintenanceFile = utf8ToWide(value);
            } else if (key.rfind("sensor.", 0) == 0) {
                parseSensorKey(key, value, sensors);
            }
        }

        config.sensors.clear();
        for (const auto& [id, sensor] : sensors) {
            if (!sensor.name.empty()) config.sensors.push_back(sensor);
        }
        if (config.sensors.empty()) return AppConfig::defaultConfig();
        return config;
    }

private:
    static std::string trim(const std::string& value) {
        const std::size_t first = value.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) return "";
        const std::size_t last = value.find_last_not_of(" \t\r\n");
        std::string result = value.substr(first, last - first + 1);
        if (!result.empty() && result.front() == '\xEF' &&
            static_cast<unsigned char>(result[1]) == 0xBB &&
            static_cast<unsigned char>(result[2]) == 0xBF) {
            result.erase(0, 3);
        }
        return result;
    }

    static double toDouble(const std::string& value, double fallback) {
        try {
            return std::stod(value);
        } catch (...) {
            return fallback;
        }
    }

    static bool toBool(const std::string& value, bool fallback) {
        std::string lower;
        lower.reserve(value.size());
        for (char c : value) lower.push_back(static_cast<char>(std::tolower(c)));
        if (lower == "1" || lower == "true" || lower == "yes" || lower == "on") return true;
        if (lower == "0" || lower == "false" || lower == "no" || lower == "off") return false;
        return fallback;
    }

    static void parseSensorKey(const std::string& key,
                               const std::string& rawValue,
                               std::map<std::string, SensorConfig>& sensors) {
        // sensor.<id>.<field>
        const std::size_t firstDot = key.find('.');
        const std::size_t lastDot = key.rfind('.');
        if (firstDot == std::string::npos || lastDot <= firstDot) return;

        const std::string id = key.substr(firstDot + 1, lastDot - firstDot - 1);
        const std::string field = key.substr(lastDot + 1);
        if (id.empty() || field.empty()) return;

        SensorConfig& sensor = sensors[id];
        sensor.id = id;

        if (field == "name") sensor.name = utf8ToWide(rawValue);
        else if (field == "unit") sensor.unit = utf8ToWide(rawValue);
        else if (field == "warning") sensor.warning = toDouble(rawValue, sensor.warning);
        else if (field == "accident") sensor.accident = toDouble(rawValue, sensor.accident);
        else if (field == "min_value") {
            sensor.minValue = toDouble(rawValue, sensor.minValue);
            sensor.hasRange = true;
        } else if (field == "max_value") {
            sensor.maxValue = toDouble(rawValue, sensor.maxValue);
            sensor.hasRange = true;
        } else if (field == "enabled") {
            sensor.enabled = toBool(rawValue, sensor.enabled);
        }
    }
};

// ==================== Воздухообмен и время работы / 换气量与运行时间 ====================

class VentilationMetrics {
public:
    VentilationMetrics(double roomVolumeM3 = 120.0,
                       double designSupplyFlowM3h = 1200.0,
                       double designExhaustFlowM3h = 1100.0,
                       double designFanRpm = 1450.0)
        : roomVolumeM3_(roomVolumeM3),
          designSupplyFlowM3h_(designSupplyFlowM3h),
          designExhaustFlowM3h_(designExhaustFlowM3h),
          designFanRpm_(designFanRpm) {}

    void tick(bool supplyRunning,
              bool exhaustRunning,
              double supplyRpm,
              double exhaustRpm,
              double dtSeconds) {
        if (dtSeconds <= 0.0) return;

        const double dtHours = dtSeconds / 3600.0;
        supplyRpm = std::max(0.0, supplyRpm);
        exhaustRpm = std::max(0.0, exhaustRpm);

        if (supplyRunning) {
            supplyRuntimeSeconds_ += dtSeconds;
            currentSupplyFlowM3h_ = designSupplyFlowM3h_ *
                                    std::min(1.0, supplyRpm / designFanRpm_);
            supplyVolumeM3_ += currentSupplyFlowM3h_ * dtHours;
        } else {
            currentSupplyFlowM3h_ = 0.0;
        }

        if (exhaustRunning) {
            exhaustRuntimeSeconds_ += dtSeconds;
            currentExhaustFlowM3h_ = designExhaustFlowM3h_ *
                                     std::min(1.0, exhaustRpm / designFanRpm_);
            exhaustVolumeM3_ += currentExhaustFlowM3h_ * dtHours;
        } else {
            currentExhaustFlowM3h_ = 0.0;
        }

        simulatedTimeSeconds_ += dtSeconds;
    }

    void addHeaterRuntime(double dtSeconds) {
        if (dtSeconds > 0.0) heaterRuntimeSeconds_ += dtSeconds;
    }

    void reset() {
        *this = VentilationMetrics(roomVolumeM3_, designSupplyFlowM3h_,
                                   designExhaustFlowM3h_, designFanRpm_);
    }

    double getRoomVolume() const { return roomVolumeM3_; }
    double getCurrentSupplyFlow() const { return currentSupplyFlowM3h_; }
    double getCurrentExhaustFlow() const { return currentExhaustFlowM3h_; }
    double getSupplyVolumeM3() const { return supplyVolumeM3_; }
    double getExhaustVolumeM3() const { return exhaustVolumeM3_; }
    double getSupplyRuntimeSeconds() const { return supplyRuntimeSeconds_; }
    double getExhaustRuntimeSeconds() const { return exhaustRuntimeSeconds_; }
    double getHeaterRuntimeSeconds() const { return heaterRuntimeSeconds_; }
    double getSimulatedTimeSeconds() const { return simulatedTimeSeconds_; }

    double getAverageSupplyFlowM3h() const {
        return supplyRuntimeSeconds_ > 0.0
                   ? supplyVolumeM3_ / (supplyRuntimeSeconds_ / 3600.0)
                   : 0.0;
    }

    double getSupplyAirChangeRate() const {
        return roomVolumeM3_ > 0.0 ? currentSupplyFlowM3h_ / roomVolumeM3_ : 0.0;
    }

private:
    double roomVolumeM3_;
    double designSupplyFlowM3h_;
    double designExhaustFlowM3h_;
    double designFanRpm_;

    double currentSupplyFlowM3h_ = 0.0;
    double currentExhaustFlowM3h_ = 0.0;
    double supplyVolumeM3_ = 0.0;
    double exhaustVolumeM3_ = 0.0;
    double supplyRuntimeSeconds_ = 0.0;
    double exhaustRuntimeSeconds_ = 0.0;
    double heaterRuntimeSeconds_ = 0.0;
    double simulatedTimeSeconds_ = 0.0;
};

// ==================== Журнал обслуживания фильтра / 过滤器维护日志 ====================

struct MaintenanceRecord {
    std::string timestamp;
    std::string filterId;
    double pressurePa = 0.0;
    std::string action;
    std::string note;
};

class MaintenanceLog {
public:
    explicit MaintenanceLog(std::filesystem::path path) : path_(std::move(path)) {}

    const std::filesystem::path& getPath() const { return path_; }

    bool append(const MaintenanceRecord& record) const {
        std::error_code error;
        if (path_.has_parent_path()) {
            std::filesystem::create_directories(path_.parent_path(), error);
        }

        const bool needHeader = !std::filesystem::exists(path_, error) ||
                                std::filesystem::file_size(path_, error) == 0;
        std::ofstream file(path_, std::ios::app);
        if (!file.is_open()) return false;

        if (needHeader) {
            file << "timestamp,filter_id,pressure_pa,action,note\n";
        }

        file << csvEscape(record.timestamp) << ','
             << csvEscape(record.filterId) << ','
             << record.pressurePa << ','
             << csvEscape(record.action) << ','
             << csvEscape(record.note) << '\n';
        return static_cast<bool>(file);
    }

    bool appendReplacement(const std::string& filterId,
                          double pressurePa,
                          const std::string& note = "") const {
        return append({currentTimestamp(), filterId, pressurePa,
                       "FILTER_REPLACED", note});
    }

    std::vector<MaintenanceRecord> readAll() const {
        std::vector<MaintenanceRecord> records;
        std::ifstream file(path_);
        if (!file.is_open()) return records;

        std::string line;
        bool firstLine = true;
        while (std::getline(file, line)) {
            if (line.empty()) continue;
            if (firstLine) {
                firstLine = false;
                if (line.rfind("timestamp,", 0) == 0) continue;
            }

            const std::vector<std::string> fields = parseCsvLine(line);
            if (fields.size() < 5) continue;

            MaintenanceRecord record;
            record.timestamp = fields[0];
            record.filterId = fields[1];
            try {
                record.pressurePa = std::stod(fields[2]);
            } catch (...) {
                record.pressurePa = 0.0;
            }
            record.action = fields[3];
            record.note = fields[4];
            records.push_back(record);
        }
        return records;
    }

private:
    static std::string csvEscape(const std::string& value) {
        if (value.find_first_of(",\"\n\r") == std::string::npos) return value;
        std::string result = "\"";
        for (char c : value) {
            if (c == '"') result += "\"\"";
            else result.push_back(c);
        }
        result.push_back('"');
        return result;
    }

    static std::vector<std::string> parseCsvLine(const std::string& line) {
        std::vector<std::string> fields;
        std::string field;
        bool inQuotes = false;

        for (std::size_t i = 0; i < line.size(); ++i) {
            const char c = line[i];
            if (inQuotes) {
                if (c == '"') {
                    if (i + 1 < line.size() && line[i + 1] == '"') {
                        field.push_back('"');
                        ++i;
                    } else {
                        inQuotes = false;
                    }
                } else {
                    field.push_back(c);
                }
            } else if (c == '"') {
                inQuotes = true;
            } else if (c == ',') {
                fields.push_back(field);
                field.clear();
            } else {
                field.push_back(c);
            }
        }
        fields.push_back(field);
        return fields;
    }

    std::filesystem::path path_;
};

// ==================== Фабрика датчиков / 传感器工厂 ====================

class SensorFactory {
public:
    static std::unique_ptr<Sensor> create(const SensorConfig& config) {
        auto sensor = std::make_unique<Sensor>(
            config.name, config.warning, config.accident,
            config.unit, utf8ToWide(config.id));
        if (config.hasRange) {
            sensor->setOwnedStrategy(
                std::make_unique<RandomStrategy>(config.minValue, config.maxValue));
        } else {
            sensor->setOwnedStrategy(std::make_unique<RandomStrategy>());
        }
        return sensor;
    }

    static Sensor* createRaw(const std::wstring& name,
                            double warning,
                            double accident,
                            const std::wstring& unit,
                            const std::wstring& id = L"") {
        return new Sensor(name, warning, accident, unit, id);
    }
};

// ==================== Система мониторинга / 监控系统 ====================

class MonitoringSystem {
public:
    explicit MonitoringSystem(AppConfig config = AppConfig::defaultConfig())
        : config_(std::move(config)),
          metrics_(config_.roomVolumeM3,
                   config_.designSupplyFlowM3h,
                   config_.designExhaustFlowM3h,
                   config_.designFanRpm),
          maintenance_(config_.maintenanceFile) {}

    ~MonitoringSystem() {
        for (Sensor* sensor : sensors_) delete sensor;
    }

    Sensor* addSensor(const SensorConfig& sensorConfig) {
        if (!sensorConfig.enabled) return nullptr;

        Sensor* raw = SensorFactory::create(sensorConfig).release();
        sensors_.push_back(raw);
        if (sensorConfig.id == "filter_pressure") filterId_ = sensorConfig.id;
        if (sensorConfig.id.find("supply_fan") != std::string::npos) supplyFanId_ = sensorConfig.id;
        if (sensorConfig.id.find("exhaust_fan") != std::string::npos) exhaustFanId_ = sensorConfig.id;
        if (sensorConfig.id == "heater_temp") heaterId_ = sensorConfig.id;
        return raw;
    }

    Sensor* addSensor(const std::wstring& name,
                      double warning,
                      double accident,
                      const std::wstring& unit,
                      const std::wstring& id = L"") {
        Sensor* sensor = SensorFactory::createRaw(name, warning, accident, unit, id);
        sensors_.push_back(sensor);
        return sensor;
    }

    void addObserverToAll(Observer* observer) {
        for (Sensor* sensor : sensors_) sensor->addObserver(observer);
    }

    void sampleAll(double dtSeconds) {
        manualIntervention_ = false;

        Sensor* supplyFan = findById(supplyFanId_);
        Sensor* exhaustFan = findById(exhaustFanId_);
        Sensor* heater = findById(heaterId_);

        for (Sensor* sensor : sensors_) {
            if (!sensor || !sensor->isConnected()) continue;

            const std::string id = sensor->getUtf8Id();
            if (fanFault_ && id == supplyFanId_) {
                sensor->applyFault(true, SensorState::ACCIDENT, L"supply fan failure");
                sensor->recordReading(0.0, dtSeconds);
            } else if (heaterFault_ && id == heaterId_) {
                sensor->applyFault(true, SensorState::ACCIDENT, L"heater failure / overheating");
                sensor->recordReading(std::max(80.0, sensor->getAccidentThreshold() + 5.0),
                                      dtSeconds);
            } else {
                if (id == supplyFanId_ || id == exhaustFanId_) {
                    sensor->clearFault();
                }
                sensor->generateValue(dtSeconds);
            }
        }

        const double supplyRpm = supplyFan && supplyFan->isConnected() && !fanFault_
                                     ? supplyFan->getValue() : 0.0;
        const double exhaustRpm = exhaustFan && exhaustFan->isConnected()
                                      ? exhaustFan->getValue() : 0.0;
        const bool supplyRunning = !fanFault_ && supplyRpm > config_.minimumOperatingFanRpm;
        const bool exhaustRunning = exhaustRpm > config_.minimumOperatingFanRpm;

        metrics_.tick(supplyRunning, exhaustRunning, supplyRpm, exhaustRpm, dtSeconds);

        if (heater && heater->isConnected() && !heaterFault_) {
            metrics_.addHeaterRuntime(dtSeconds);
        }
    }

    void updateAll() { sampleAll(config_.intervalSeconds); }

    void setManualIntervention(bool value) { manualIntervention_ = value; }
    bool manualIntervention() const { return manualIntervention_; }

    void setFanFault(bool active) {
        fanFault_ = active;
        Sensor* fan = findById(supplyFanId_);
        if (!fan) return;
        if (active) {
            fan->setFault(true, SensorState::ACCIDENT, L"supply fan failure / 送风机故障");
        } else {
            fan->setConnected(true);
        }
    }

    void setHeaterFault(bool active) {
        heaterFault_ = active;
        Sensor* heater = findById(heaterId_);
        if (!heater) return;
        if (active) {
            heater->setFault(true, SensorState::ACCIDENT, L"heater failure / 加热器故障");
        } else {
            heater->setConnected(true);
        }
    }

    bool setSensorConnected(const std::string& id, bool connected, bool critical = false) {
        Sensor* sensor = findById(id);
        if (!sensor) return false;
        sensor->setConnected(connected, critical);
        return true;
    }

    bool replaceFilter(const std::string& note = "Scheduled replacement / 计划更换") {
        Sensor* filter = findById(filterId_);
        const double pressure = filter ? filter->getValue() : 0.0;
        const std::string id = filter ? filter->getUtf8Id() : filterId_;

        if (!maintenance_.appendReplacement(id, pressure, note)) {
            lastError_ = "Cannot write maintenance log: " +
                         maintenance_.getPath().string();
            return false;
        }

        if (filter) filter->setManualValue(80.0);
        return true;
    }

    SensorState highestState() const {
        SensorState highest = SensorState::NORMAL;
        for (const Sensor* sensor : sensors_) {
            if (sensor && static_cast<int>(sensor->getState()) > static_cast<int>(highest)) {
                highest = sensor->getState();
            }
        }
        return highest;
    }

    std::string controlMode() const {
        if (manualIntervention_) return "MANUAL / 手动模式";
        return "AUTO / 自动模式";
    }

    std::string alarmMode() const {
        switch (highestState()) {
            case SensorState::NORMAL: return "NORMAL / 正常";
            case SensorState::WARNING: return "WARNING / 预警";
            case SensorState::ACCIDENT: return "ACCIDENT / 事故";
        }
        return "UNKNOWN";
    }

    std::string generateReport() const {
        std::ostringstream out;
        out << std::fixed << std::setprecision(2);

        out << "============================================================\n";
        out << " Ventilation monitoring report / 通风监控运行报告\n";
        out << " Generated / 生成时间: " << currentTimestamp() << "\n";
        out << "============================================================\n\n";

        out << "[MODE / 运行模式]\n";
        out << "Control mode / 控制模式: " << controlMode() << "\n";
        out << "Alarm mode / 报警状态: " << alarmMode() << "\n\n";

        out << "[AIR EXCHANGE AND RUNTIME / 换气量与设备运行时间]\n";
        out << "Room volume / 房间容积: " << config_.roomVolumeM3 << " m3\n";
        out << "Current supply flow / 当前送风量: "
            << metrics_.getCurrentSupplyFlow() << " m3/h\n";
        out << "Current exhaust flow / 当前排风量: "
            << metrics_.getCurrentExhaustFlow() << " m3/h\n";
        out << "Supply air change rate / 送风换气次数: "
            << metrics_.getSupplyAirChangeRate() << " 1/h\n";
        out << "Cumulative supply volume / 累计送风量: "
            << metrics_.getSupplyVolumeM3() << " m3\n";
        out << "Cumulative exhaust volume / 累计排风量: "
            << metrics_.getExhaustVolumeM3() << " m3\n";
        out << "Average supply flow / 平均送风流量: "
            << metrics_.getAverageSupplyFlowM3h() << " m3/h\n";
        out << "Supply fan runtime / 送风机运行时间: "
            << metrics_.getSupplyRuntimeSeconds() / 3600.0 << " h\n";
        out << "Exhaust fan runtime / 排风机运行时间: "
            << metrics_.getExhaustRuntimeSeconds() / 3600.0 << " h\n";
        out << "Heater runtime / 加热器运行时间: "
            << metrics_.getHeaterRuntimeSeconds() / 3600.0 << " h\n";
        out << "Simulated interval / 累计模拟时间: "
            << metrics_.getSimulatedTimeSeconds() / 60.0 << " min\n\n";

        out << "[SENSORS / 传感器统计]\n";
        for (const Sensor* sensor : sensors_) {
            if (!sensor) continue;
            out << "- " << sensor->getUtf8Name()
                << " | id=" << sensor->getUtf8Id()
                << " | value=" << sensor->getValue() << " " << sensor->getUtf8Unit()
                << " | state=" << static_cast<int>(sensor->getState())
                << " | avg=" << sensor->getAverage()
                << " | min=" << sensor->getMin()
                << " | max=" << sensor->getMax()
                << " | integral=" << sensor->getTimeIntegral()
                << " | connected=" << (sensor->isConnected() ? "yes" : "no")
                << " | fault=" << (sensor->hasFault() ? "yes" : "no") << "\n";
        }

        out << "\n[ACTIVE EVENTS / 当前事件]\n";
        bool hasEvent = false;
        for (const Sensor* sensor : sensors_) {
            if (!sensor) continue;
            if (sensor->getState() != SensorState::NORMAL ||
                !sensor->isConnected() || sensor->hasFault()) {
                hasEvent = true;
                out << "- " << sensor->getUtf8Name() << ": "
                    << wideToUtf8(sensorStateName(sensor->getState()));
                if (!sensor->isConnected()) out << ", connection lost / 断线";
                if (sensor->hasFault()) out << ", device fault / 设备故障";
                out << "\n";
            }
        }
        if (!hasEvent) out << "No active warnings or accidents / 无活动预警或事故。\n";

        const auto maintenanceRecords = maintenance_.readAll();
        out << "\n[FILTER MAINTENANCE / 过滤器维护]\n";
        out << "Log file / 维护日志: " << maintenance_.getPath().string() << "\n";
        out << "Records / 记录数量: " << maintenanceRecords.size() << "\n";
        const std::size_t start = maintenanceRecords.size() > 5
                                      ? maintenanceRecords.size() - 5
                                      : 0;
        for (std::size_t i = start; i < maintenanceRecords.size(); ++i) {
            const auto& record = maintenanceRecords[i];
            out << "- " << record.timestamp << " " << record.filterId
                << " " << record.action << " pressure=" << record.pressurePa
                << " Pa note=" << record.note << "\n";
        }

        out << "============================================================\n";
        return out.str();
    }

    bool saveReport(const std::filesystem::path& path) const {
        std::error_code error;
        if (path.has_parent_path()) {
            std::filesystem::create_directories(path.parent_path(), error);
        }
        std::ofstream file(path);
        if (!file.is_open()) return false;
        file << generateReport();
        return static_cast<bool>(file);
    }

    Sensor* findById(const std::string& id) const {
        for (Sensor* sensor : sensors_) {
            if (sensor && sensor->getUtf8Id() == id) return sensor;
        }
        return nullptr;
    }

    const std::vector<Sensor*>& getSensorList() const { return sensors_; }
    VentilationMetrics& metrics() { return metrics_; }
    const VentilationMetrics& metrics() const { return metrics_; }
    MaintenanceLog& maintenance() { return maintenance_; }
    const AppConfig& config() const { return config_; }
    std::string lastError() const { return lastError_; }

private:
    AppConfig config_;
    VentilationMetrics metrics_;
    MaintenanceLog maintenance_;
    std::vector<Sensor*> sensors_;

    std::string filterId_ = "filter_pressure";
    std::string supplyFanId_ = "supply_fan_speed";
    std::string exhaustFanId_ = "exhaust_fan_speed";
    std::string heaterId_ = "heater_temp";

    bool fanFault_ = false;
    bool heaterFault_ = false;
    bool manualIntervention_ = false;
    std::string lastError_;
};

// Поиск корня проекта: каталог с config/sensors.conf или CMakeLists.txt.
// 查找项目根目录。
inline std::filesystem::path findProjectRoot(
    const std::filesystem::path& start = std::filesystem::current_path()) {
    namespace fs = std::filesystem;
    fs::path current = fs::absolute(start);
    for (int depth = 0; depth < 6; ++depth) {
        std::error_code error;
        if (fs::exists(current / "config" / "sensors.conf", error) ||
            fs::exists(current / "CMakeLists.txt", error)) {
            return current;
        }
        if (!current.has_parent_path() || current.parent_path() == current) break;
        current = current.parent_path();
    }
    return fs::absolute(start);
}

inline std::filesystem::path resolveProjectPath(
    const std::filesystem::path& root,
    const std::wstring& configuredPath) {
    namespace fs = std::filesystem;
    fs::path path(configuredPath);
    if (path.is_absolute()) return path;
    return root / path;
}
