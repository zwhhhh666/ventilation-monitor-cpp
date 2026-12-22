// FileName.cpp
// Консольное приложение «Система регистрации и мониторинга параметров объекта».
// “对象参数登记与监控系统”控制台入口。

#include "Sensor.h"

#include <iostream>
#include <limits>

#ifdef _WIN32
#include <windows.h>
#endif

namespace {

void setupConsole() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif
    std::cout.setf(std::ios::unitbuf);
}

void printMenu() {
    std::cout
        << "\n========== 通风监控系统 / Система мониторинга вентиляции ==========\n"
        << "1. 模拟 3 个采集周期 / Имитировать 3 цикла сбора\n"
        << "2. 生成生产报告 / Сформировать производственный отчет\n"
        << "3. 当前传感器状态 / Текущее состояние датчиков\n"
        << "4. 手动输入数值 / Ввести значение вручную\n"
        << "5. 登记过滤器更换 / Зарегистрировать замену фильтра\n"
        << "6. 模拟/恢复风机故障 / Имитировать/сбросить неисправность вентилятора\n"
        << "7. 模拟传感器断线/恢复 / Имитировать обрыв/восстановление датчика\n"
        << "8. 保存报告到文件 / Сохранить отчет в файл\n"
        << "0. 退出 / Выход\n"
        << "==================================================================\n"
        << "请选择 / Выберите действие: ";
}

void printStatus(const MonitoringSystem& system) {
    std::cout << "\n------- 当前状态 / Текущее состояние -------\n";
    for (const Sensor* sensor : system.getSensorList()) {
        if (!sensor) continue;
        std::cout << sensor->getUtf8Name()
                  << " [" << sensor->getUtf8Id() << "] = "
                  << sensor->getValue() << " " << sensor->getUtf8Unit()
                  << " -> " << wideToUtf8(sensorStateName(sensor->getState()));
        if (!sensor->isConnected()) std::cout << " (disconnected / нет связи)";
        if (sensor->hasFault()) std::cout << " (fault / неисправность)";
        std::cout << "\n";
    }
    std::cout << "模式 / Режим: " << system.controlMode()
              << "; " << system.alarmMode() << "\n";
    std::cout << "---------------------------------------------\n";
}

int chooseSensor(const MonitoringSystem& system) {
    const auto& sensors = system.getSensorList();
    std::cout << "\n--- 选择传感器 / Выберите датчик ---\n";
    for (std::size_t i = 0; i < sensors.size(); ++i) {
        const Sensor* s = sensors[i];
        if (!s) continue;
        std::cout << (i + 1) << ". " << s->getUtf8Name()
                  << " [" << s->getUtf8Id() << "]"
                  << " current/тек: " << s->getValue() << " " << s->getUtf8Unit()
                  << ", warn/предупр: " << s->getWarningThreshold()
                  << ", accident/авария: " << s->getAccidentThreshold() << "\n";
    }

    std::cout << "编号 / Номер: ";
    int index = -1;
    if (!(std::cin >> index) || index < 1 ||
        index > static_cast<int>(sensors.size())) {
        std::cin.clear();
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        std::cout << "编号无效 / Неверный номер.\n";
        return -1;
    }
    return index - 1;
}

}  // namespace

int main(int argc, char** argv) {
    setupConsole();
    std::srand(static_cast<unsigned int>(std::time(nullptr)));

    const std::filesystem::path projectRoot = findProjectRoot();
    const std::filesystem::path configPath =
        argc > 1 ? std::filesystem::path(argv[1])
                 : projectRoot / "config" / "sensors.conf";

    std::vector<std::string> configWarnings;
    AppConfig config = ConfigLoader::loadOrDefault(configPath, &configWarnings);

    config.logFile = resolveProjectPath(projectRoot, config.logFile).wstring();
    config.reportFile = resolveProjectPath(projectRoot, config.reportFile).wstring();
    config.maintenanceFile =
        resolveProjectPath(projectRoot, config.maintenanceFile).wstring();

    Logger::instance().setFile(config.logFile);
    Logger::instance().log("Config loaded: " + configPath.string());

    MonitoringSystem system(config);
    ConsoleObserver consoleObserver;
    FileObserver fileObserver;

    for (const SensorConfig& sensorConfig : config.sensors) {
        Sensor* sensor = system.addSensor(sensorConfig);
        if (sensor) sensor->addObserver(&consoleObserver);
        if (sensor) sensor->addObserver(&fileObserver);
    }

    for (const std::string& warning : configWarnings) {
        Logger::instance().log(warning);
        std::cout << "[CONFIG WARNING] " << warning << "\n";
    }

    std::cout << "送排风通风装置监控系统 / Система мониторинга приточно-вытяжной вентиляции\n";
    std::cout << "配置文件 / Конфигурация: " << configPath.string() << "\n";
    std::cout << "日志文件 / Лог-файл: " << wideToUtf8(config.logFile) << "\n";
    std::cout << "维护日志 / Журнал обслуживания: "
              << wideToUtf8(config.maintenanceFile) << "\n";

    bool fanFault = false;
    int choice = -1;

    while (true) {
        printMenu();
        if (!(std::cin >> choice)) {
            std::cout << "\n输入结束，程序退出。 / Ввод завершен, выход.\n";
            break;
        }

        switch (choice) {
            case 1: {
                std::cout << "\n--- 3 个模拟周期，每周期 "
                          << config.intervalSeconds << " 秒 / 3 цикла по "
                          << config.intervalSeconds << " с ---\n";
                for (int i = 0; i < 3; ++i) {
                    std::cout << "\n[Cycle / Цикл " << (i + 1) << "]\n";
                    system.sampleAll(config.intervalSeconds);
                }
                std::cout << "--- 模拟完成 / Симуляция завершена ---\n";
                break;
            }

            case 2:
                std::cout << "\n" << system.generateReport();
                break;

            case 3:
                printStatus(system);
                break;

            case 4: {
                const int index = chooseSensor(system);
                if (index < 0) break;

                std::cout << "输入新值 / Введите значение: ";
                double value = 0.0;
                if (!(std::cin >> value)) {
                    std::cin.clear();
                    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
                    std::cout << "数值无效 / Неверное значение.\n";
                    break;
                }

                system.getSensorList()[static_cast<std::size_t>(index)]
                    ->setManualValue(value);
                system.setManualIntervention(true);
                Logger::instance().log("Manual sensor value entered by operator.");
                break;
            }

            case 5: {
                if (system.replaceFilter("Operator registered filter replacement.")) {
                    std::cout << "过滤器更换已写入维护日志。\n"
                              << "Замена фильтра записана в журнал: "
                              << wideToUtf8(config.maintenanceFile) << "\n";
                } else {
                    std::cout << "写入失败 / Ошибка записи: "
                              << system.lastError() << "\n";
                }
                break;
            }

            case 6: {
                fanFault = !fanFault;
                system.setFanFault(fanFault);
                std::cout << (fanFault
                                  ? "已模拟送风机故障。 / Неисправность приточного вентилятора активирована.\n"
                                  : "风机故障已恢复。 / Неисправность вентилятора сброшена.\n");
                break;
            }

            case 7: {
                const int index = chooseSensor(system);
                if (index < 0) break;

                Sensor* sensor =
                    system.getSensorList()[static_cast<std::size_t>(index)];
                std::cout << "1. 普通断线预警 / Предупреждение об обрыве\n"
                          << "2. 严重断线事故 / Аварийный обрыв\n"
                          << "3. 恢复连接 / Восстановить связь\n"
                          << "选择 / Выбор: ";
                int action = 0;
                if (!(std::cin >> action)) {
                    std::cin.clear();
                    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
                    break;
                }

                if (action == 1) sensor->setConnected(false, false);
                else if (action == 2) sensor->setConnected(false, true);
                else if (action == 3) sensor->setConnected(true);
                else std::cout << "无效操作 / Неверное действие.\n";
                break;
            }

            case 8: {
                if (system.saveReport(config.reportFile)) {
                    std::cout << "报告已保存 / Отчет сохранен: "
                              << wideToUtf8(config.reportFile) << "\n";
                } else {
                    std::cout << "报告保存失败 / Не удалось сохранить отчет.\n";
                }
                break;
            }

            case 0:
                Logger::instance().log("===== Program stopped / Программа завершена =====");
                std::cout << "程序退出。 / Программа завершена.\n";
                return 0;

            default:
                std::cout << "无效选项 / Неверная опция.\n";
                break;
        }
    }

    return 0;
}
