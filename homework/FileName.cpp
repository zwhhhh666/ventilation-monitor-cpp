#include <iostream>
#include <string>
#include <vector>
#include <algorithm>
#include <fstream>
#include <ctime>
#include <cstdlib>
#include <filesystem>
#include <windows.h>
#include <locale>
#include <iomanip>
#include <sstream>

using namespace std;

// ==================== 单例模式 (Singleton): 日志器 (Логгер) ====================
class Logger {
public:
    static Logger& instance() {
        static Logger inst;
        return inst;
    }

    // 获取当前时间戳字符串 / Получить текущую метку времени
    static string currentTimestamp() {
        time_t t = time(nullptr);
        tm tmBuf;
        localtime_s(&tmBuf, &t);  // Windows 安全版 / безопасная версия для Windows
        ostringstream oss;
        oss << put_time(&tmBuf, "%Y-%m-%d %H:%M:%S");
        return oss.str();
    }

    // 日志带时间戳写入 / Лог с меткой времени
    void log(const string& message) {
        string line = "[" + currentTimestamp() + "] " + message;
        if (fileStream.is_open()) fileStream << line << endl;
        else wcerr << L"LOG: " << line.c_str() << endl;
    }

    void setFile(const string& filename) {
        std::filesystem::path p(filename);
        if (p.has_parent_path()) {
            std::filesystem::create_directories(p.parent_path());
        }
        fileStream.open(filename, ios::app);
        if (fileStream.is_open()) {
            wcout << L"日志文件已生成 / Файл лога создан: "
                << std::filesystem::absolute(p).wstring() << endl;
            // 写入一条分隔记录，标记本次启动 / Запись-маркер запуска
            log("===== 程序启动 / Запуск программы =====");
        }
        else {
            wcout << L"打开失败，日志输出到控制台 / Ошибка, вывод в консоль" << endl;
        }
    }
private:
    ofstream fileStream;
};

// ==================== 策略模式 (Strategy): 数据生成策略 ====================
class DataStrategy {
public:
    virtual double getValue() = 0;
};

class RandomStrategy : public DataStrategy {
public:
    double getValue() override { return rand() % 100; }
};

// ==================== 观察者模式 (Observer) ====================
class Sensor;
class Observer {
public:
    virtual void update(Sensor* sensor) = 0;
};

enum class SensorState { NORMAL = 0, WARNING = 1, ACCIDENT = 2 };

// ==================== 传感器类 (Класс датчика) ====================
class Sensor {
public:
    Sensor(const wstring& name, double warn, double acc, const wstring& unit)
        : name(name), warningThreshold(warn), accidentThreshold(acc), unit(unit) {}

    void setStrategy(DataStrategy* strat) { strategy = strat; }

    void generateValue() {
        if (strategy) currentValue = strategy->getValue();
        updateState();
        notifyObservers();
        updateStats(currentValue);
    }

    // 手动设置数值 / Ручная установка значения
    void setManualValue(double val) {
        currentValue = val;
        updateState();
        notifyObservers();
        updateStats(currentValue);
    }

    void updateState() {
        if (accidentThreshold > 0 && currentValue > accidentThreshold) state = SensorState::ACCIDENT;
        else if (warningThreshold > 0 && currentValue > warningThreshold) state = SensorState::WARNING;
        else state = SensorState::NORMAL;
    }

    void addObserver(Observer* obs) { observers.push_back(obs); }
    void notifyObservers() { for (auto obs : observers) obs->update(this); }

    void updateStats(double val) const {
        if (count == 0) minVal = maxVal = val;
        sum += val; count++;
        minVal = min(minVal, val);
        maxVal = max(maxVal, val);
    }

    wstring getName() const { return name; }
    double getValue() const { return currentValue; }
    wstring getUnit() const { return unit; }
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
    DataStrategy* strategy = nullptr;
    vector<Observer*> observers;
    mutable double sum = 0.0;
    mutable int count = 0;
    mutable double minVal = 0.0;
    mutable double maxVal = 0.0;
};

// ==================== 宽字符转窄字符 (UTF-8) 辅助函数 ====================
inline string wstringToString(const wstring& ws) {
    if (ws.empty()) return "";
    int sz = WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), (int)ws.size(),
        nullptr, 0, nullptr, nullptr);
    string out(sz, '\0');
    WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), (int)ws.size(),
        &out[0], sz, nullptr, nullptr);
    return out;
}

// ==================== 具体观察者 (Конкретные наблюдатели) ====================
class ConsoleObserver : public Observer {
public:
    void update(Sensor* sensor) override {
        if (sensor->getState() == SensorState::WARNING || sensor->getState() == SensorState::ACCIDENT) {
            wcout << L"[警报 / ТРЕВОГА] " << sensor->getName()
                << L" 值 / значение " << sensor->getValue() << L" " << sensor->getUnit()
                << L" 超过阈值 / превышает порог!" << endl;
        }
        wcout << sensor->getName() << L": " << sensor->getValue() << L" " << sensor->getUnit()
            << L" State: " << static_cast<int>(sensor->getState()) << endl;
    }
};

class FileObserver : public Observer {
public:
    void update(Sensor* sensor) override {
        string name = wstringToString(sensor->getName());
        string unit = wstringToString(sensor->getUnit());
        string msg = name + ": " + to_string(sensor->getValue()) + " " + unit
            + " State: " + to_string(static_cast<int>(sensor->getState()));
        if (sensor->getState() == SensorState::WARNING || sensor->getState() == SensorState::ACCIDENT) {
            Logger::instance().log("[ALARM / ТРЕВОГА] " + name + " value / значение " + to_string(sensor->getValue()) + " exceeds threshold / превышает порог!");
        }
        Logger::instance().log(msg);
    }
};

// ==================== 工厂方法模式 (Factory Method) ====================
class SensorFactory {
public:
    static Sensor* createSensor(const wstring& type, const wstring& name,
        double warning, double accident, const wstring& unit) {
        return new Sensor(name, warning, accident, unit);
    }
};

// ==================== 监控系统 (Система мониторинга) ====================
class MonitoringSystem {
public:
    void addSensor(Sensor* sensor) { sensors.push_back(sensor); }
    void updateAll() { for (auto s : sensors) s->generateValue(); }

    const vector<Sensor*>& getSensorList() const { return sensors; }

    void printReport() const {
        wcout << L"\n======= 生产指标报告 / Отчет производственных показателей =======" << endl;
        for (auto s : sensors) {
            wcout << s->getName() << L" - Avg: " << s->getAverage()
                << L" | Min: " << s->getMin() << L" | Max: " << s->getMax() << endl;
        }
        wcout << L"=================================================================" << endl;
    }

    void printCurrentStatus() const {
        wcout << L"\n------- 当前状态快照 / Текущий снимок состояния -------" << endl;
        for (auto s : sensors) {
            wcout << s->getName() << L": " << s->getValue() << L" " << s->getUnit()
                << L" [State: " << static_cast<int>(s->getState()) << L"]" << endl;
        }
        wcout << L"--------------------------------------------------------" << endl;
    }

    ~MonitoringSystem() { for (auto s : sensors) delete s; }
private:
    vector<Sensor*> sensors;
};

// ==================== 主函数与菜单 (Главная функция и меню) ====================
int main() {
    // ===== 解决控制台乱码：设置宽字符输出 =====
    SetConsoleOutputCP(65001);
    SetConsoleCP(65001);
    wcout.imbue(locale(""));
    // =======================================

    srand(time(nullptr));
    Logger::instance().setFile("C:/Users/zhaoweihe/OneDrive/Desktop/c++ homework/log.txt");

    MonitoringSystem system;
    ConsoleObserver consoleObs;
    FileObserver fileObs;
    RandomStrategy random;

    Sensor* temp = SensorFactory::createSensor(L"Temperature", L"SupplyAirTemp", 60.0, 75.0, L"C");
    Sensor* hum = SensorFactory::createSensor(L"Humidity", L"Humidity", 70.0, 85.0, L"%");
    Sensor* press = SensorFactory::createSensor(L"Pressure", L"FilterDiff", 250.0, 400.0, L"Pa");
    Sensor* fan = SensorFactory::createSensor(L"FanSpeed", L"FanSpeed", 0.0, 0.0, L"rpm");
    Sensor* heat = SensorFactory::createSensor(L"Temperature", L"HeaterTemp", 60.0, 75.0, L"C");

    for (auto s : { temp, hum, press, fan, heat }) {
        s->setStrategy(&random);
        s->addObserver(&consoleObs);
        s->addObserver(&fileObs);
        system.addSensor(s);
    }

    int choice;
    while (true) {
        wcout << L"\n========== 通风监控系统菜单 / Меню системы мониторинга вентиляции ==========" << endl;
        wcout << L"1. 运行模拟数据采集 (3次) / 1. Запустить симуляцию сбора данных (3 раза)" << endl;
        wcout << L"2. 查看生产指标报告 / 2. Просмотр отчета производственных показателей" << endl;
        wcout << L"3. 查看当前传感器状态 / 3. Просмотр текущего состояния датчиков" << endl;
        wcout << L"4. 手动设置传感器数值 / 4. Ручная установка значения датчика" << endl;
        wcout << L"5. 退出程序 / 5. Выход из программы" << endl;
        wcout << L"=============================================================================" << endl;
        wcout << L"请输入选项 / Пожалуйста, введите опцию: ";

        if (!(cin >> choice)) {
            cin.clear();
            cin.ignore(1000, '\n');
            wcout << L"输入无效，请输入数字！ / Неверный ввод, пожалуйста, введите число!" << endl;
            continue;
        }

        switch (choice) {
        case 1:
            wcout << L"\n--- 开始模拟3次数据采集 / Начало симуляции сбора данных (3 раза) ---" << endl;
            for (int i = 0; i < 3; ++i) {
                system.updateAll();
                wcout << endl;
            }
            wcout << L"--- 模拟完成 / Симуляция завершена ---" << endl;
            break;
        case 2: system.printReport(); break;
        case 3: system.printCurrentStatus(); break;
        case 4: {
            const auto& list = system.getSensorList();
            wcout << L"\n--- 选择传感器 / Выберите датчик ---" << endl;
            for (size_t i = 0; i < list.size(); ++i) {
                wcout << (i + 1) << L". " << list[i]->getName()
                    << L" (当前/тек: " << list[i]->getValue() << list[i]->getUnit()
                    << L", 预警/warn: " << list[i]->getWarningThreshold()
                    << L", 事故/acc: " << list[i]->getAccidentThreshold() << L")" << endl;
            }
            wcout << L"请输入传感器编号 / Введите номер датчика: ";
            int idx;
            if (!(cin >> idx) || idx < 1 || idx >(int)list.size()) {
                cin.clear();
                cin.ignore(1000, '\n');
                wcout << L"编号无效！ / Неверный номер!" << endl;
                break;
            }
            wcout << L"请输入数值 / Введите значение: ";
            double val;
            if (!(cin >> val)) {
                cin.clear();
                cin.ignore(1000, '\n');
                wcout << L"数值无效！ / Неверное значение!" << endl;
                break;
            }
            wcout << L"\n--- 手动设置结果 / Результат ручной установки ---" << endl;
            list[idx - 1]->setManualValue(val);
            wcout << L"--- 设置完成 / Установка завершена ---" << endl;
            break;
        }
        case 5:
            Logger::instance().log("===== 程序退出 / Завершение программы =====");
            wcout << L"程序退出。 / Программа завершена." << endl;
            return 0;
        default:
            wcout << L"无效选项，请重新输入！ / Неверная опция, попробуйте снова!" << endl;
        }
    }
    return 0;
}