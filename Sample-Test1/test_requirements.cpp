// test_requirements.cpp
// Дополнительные тесты для функций, требуемых заданием:
// 配置、断线/故障、 воздухообмен、时间积分、维护日志和报告。

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>

#include "Sensor.h"

namespace fs = std::filesystem;

namespace {

fs::path tempFilePath(const std::string& fileName) {
    return fs::path(testing::TempDir()) / fileName;
}

}  // namespace

TEST(DeviceStatusTest, NormalDisconnectBecomesWarning) {
    Sensor sensor(L"Temperature", 60.0, 75.0, L"C", L"supply_temp");

    sensor.setConnected(false, false);

    EXPECT_FALSE(sensor.isConnected());
    EXPECT_EQ(SensorState::WARNING, sensor.getState());
}

TEST(DeviceStatusTest, CriticalDisconnectBecomesAccident) {
    Sensor sensor(L"Temperature", 60.0, 75.0, L"C", L"supply_temp");

    sensor.setConnected(false, true);

    EXPECT_FALSE(sensor.isConnected());
    EXPECT_EQ(SensorState::ACCIDENT, sensor.getState());
}

TEST(DeviceStatusTest, FanFaultIsAccidentAndManualValueRestoresConnection) {
    Sensor fan(L"Fan", 0.0, 0.0, L"rpm", L"supply_fan_speed");

    fan.setFault(true, SensorState::ACCIDENT, L"fan failure");
    EXPECT_TRUE(fan.hasFault());
    EXPECT_EQ(SensorState::ACCIDENT, fan.getState());

    fan.setManualValue(1200.0);
    EXPECT_FALSE(fan.hasFault());
    EXPECT_TRUE(fan.isConnected());
    EXPECT_EQ(SensorState::NORMAL, fan.getState());
}

TEST(SensorIntegrationTest, TimeIntegralUsesSimulatedSeconds) {
    Sensor sensor(L"Temperature", 60.0, 75.0, L"C");

    sensor.recordReading(20.0, 30.0);
    sensor.recordReading(30.0, 30.0);

    EXPECT_DOUBLE_EQ(1500.0, sensor.getTimeIntegral());
    EXPECT_DOUBLE_EQ(25.0, sensor.getAverage());
}

TEST(VentilationMetricsTest, IntegratesFlowAndRuntime) {
    VentilationMetrics metrics(100.0, 1200.0, 1100.0, 1450.0);

    metrics.tick(true, true, 1450.0, 1450.0, 1800.0);

    EXPECT_NEAR(600.0, metrics.getSupplyVolumeM3(), 1e-9);
    EXPECT_NEAR(550.0, metrics.getExhaustVolumeM3(), 1e-9);
    EXPECT_DOUBLE_EQ(1800.0, metrics.getSupplyRuntimeSeconds());
    EXPECT_DOUBLE_EQ(1800.0, metrics.getExhaustRuntimeSeconds());
    EXPECT_NEAR(12.0, metrics.getSupplyAirChangeRate(), 1e-9);
    EXPECT_NEAR(1200.0, metrics.getAverageSupplyFlowM3h(), 1e-9);
}

TEST(VentilationMetricsTest, StoppedFanDoesNotAccumulateAirVolume) {
    VentilationMetrics metrics(100.0, 1200.0, 1100.0, 1450.0);

    metrics.tick(false, true, 0.0, 1450.0, 600.0);

    EXPECT_DOUBLE_EQ(0.0, metrics.getSupplyVolumeM3());
    EXPECT_DOUBLE_EQ(0.0, metrics.getSupplyRuntimeSeconds());
    EXPECT_NEAR(1100.0 / 6.0, metrics.getExhaustVolumeM3(), 1e-9);
}

TEST(ConfigLoaderTest, ReadsThresholdsRoomAndFanParameters) {
    const fs::path path = tempFilePath("vent_config_test.conf");
    {
        std::ofstream file(path);
        file << "room.volume_m3=80\n"
             << "fan.design_supply_flow_m3h=900\n"
             << "simulation.interval_seconds=30\n"
             << "sensor.supply_temp.name=Test temp\n"
             << "sensor.supply_temp.unit=C\n"
             << "sensor.supply_temp.warning=61\n"
             << "sensor.supply_temp.accident=76\n";
    }

    const AppConfig config = ConfigLoader::load(path);

    EXPECT_DOUBLE_EQ(80.0, config.roomVolumeM3);
    EXPECT_DOUBLE_EQ(900.0, config.designSupplyFlowM3h);
    EXPECT_DOUBLE_EQ(30.0, config.intervalSeconds);
    ASSERT_EQ(1u, config.sensors.size());
    EXPECT_EQ("supply_temp", config.sensors[0].id);
    EXPECT_DOUBLE_EQ(61.0, config.sensors[0].warning);
    EXPECT_DOUBLE_EQ(76.0, config.sensors[0].accident);

    std::error_code error;
    fs::remove(path, error);
}

TEST(MaintenanceLogTest, AppendsAndReadsCsvRecord) {
    const fs::path path = tempFilePath("filter_maintenance_test.csv");
    std::error_code error;
    fs::remove(path, error);

    MaintenanceLog log(path);
    EXPECT_TRUE(log.appendReplacement("filter_pressure", 310.5, "Test note"));

    const auto records = log.readAll();
    ASSERT_EQ(1u, records.size());
    EXPECT_EQ("filter_pressure", records[0].filterId);
    EXPECT_EQ("FILTER_REPLACED", records[0].action);
    EXPECT_NEAR(310.5, records[0].pressurePa, 1e-9);
    EXPECT_EQ("Test note", records[0].note);

    fs::remove(path, error);
}

TEST(MonitoringSystemTest, ReportContainsAirExchangeAndMode) {
    AppConfig config;
    config.roomVolumeM3 = 100.0;
    config.designSupplyFlowM3h = 1200.0;
    config.designExhaustFlowM3h = 1100.0;
    config.designFanRpm = 1450.0;
    config.maintenanceFile =
        (tempFilePath("report_maintenance_test.csv")).wstring();

    MonitoringSystem system(config);
    SensorConfig fanConfig;
    fanConfig.id = "supply_fan_speed";
    fanConfig.name = L"Supply fan";
    fanConfig.unit = L"rpm";
    system.addSensor(fanConfig);

    system.metrics().tick(true, true, 1450.0, 1450.0, 1800.0);
    const std::string report = system.generateReport();

    EXPECT_NE(std::string::npos, report.find("AIR EXCHANGE"));
    EXPECT_NE(std::string::npos, report.find("600.00 m3"));
    EXPECT_NE(std::string::npos, report.find("NORMAL"));

    std::error_code error;
    fs::remove(config.maintenanceFile, error);
}

TEST(MonitoringSystemTest, FilterReplacementWritesLogAndResetsPressure) {
    AppConfig config;
    const fs::path maintenancePath = tempFilePath("filter_replace_system_test.csv");
    config.maintenanceFile = maintenancePath.wstring();

    MonitoringSystem system(config);
    SensorConfig filterConfig;
    filterConfig.id = "filter_pressure";
    filterConfig.name = L"Filter";
    filterConfig.unit = L"Pa";
    filterConfig.warning = 250.0;
    filterConfig.accident = 400.0;

    Sensor* filter = system.addSensor(filterConfig);
    filter->setManualValue(320.0);

    EXPECT_TRUE(system.replaceFilter("Unit test replacement"));
    EXPECT_NEAR(80.0, filter->getValue(), 1e-9);

    MaintenanceLog log(maintenancePath);
    EXPECT_EQ(1u, log.readAll().size());

    std::error_code error;
    fs::remove(maintenancePath, error);
}

TEST(LogFileStrategyTest, ReadsValueAfterLabel) {
    const fs::path path = tempFilePath("sensor_log_test.txt");
    {
        std::ofstream file(path);
        file << "2026-12-23 10:00:00 SupplyAirTemp: 61.25 C State: 1\n";
        file << "2026-12-23 10:01:00 SupplyAirTemp: 62.50 C State: 1\n";
    }

    LogFileStrategy strategy(path, "SupplyAirTemp");
    double first = 0.0;
    double second = 0.0;

    ASSERT_TRUE(strategy.nextValue(first));
    ASSERT_TRUE(strategy.nextValue(second));
    EXPECT_NEAR(61.25, first, 1e-9);
    EXPECT_NEAR(62.50, second, 1e-9);

    std::error_code error;
    fs::remove(path, error);
}
