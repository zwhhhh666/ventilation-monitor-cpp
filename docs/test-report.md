# 测试报告 / Отчет о тестировании

测试日期：2026-12-23

测试环境：Windows、MSVC 19.52、C++17、GoogleTest 1.14.0。

## 1. 构建与测试命令

标准 CMake/CTest 命令：

```powershell
cmake -S . -B build
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

本次功能完善后，开发机的 OneDrive 构建目录出现文件锁定，且 CMake 编译器检测阶段的 `link.exe` 异常长时间占用 CPU。为完成逻辑验证，使用 Visual Studio Developer 环境直接编译测试源文件并链接已下载的 GoogleTest 静态库。CMake 与 CTest 配置仍保留在 `CMakeLists.txt` 中，在正常的 CMake/MSVC 环境中可直接使用上述命令。

直接验证使用的核心编译参数：

```powershell
cl /nologo /MDd /std:c++17 /EHsc /utf-8 `
   /I homework `
   /I build/_deps/googletest-src/googletest/include `
   /c Sample-Test1/test.cpp Sample-Test1/test_requirements.cpp
```

## 2. GoogleTest 结果

```text
[==========] Running 19 tests from 9 test suites.

[----------] 6 tests from SensorStateTest
[       OK ] SensorStateTest.BelowThreshold_IsNormal
[       OK ] SensorStateTest.EqualWarning_StillNormal
[       OK ] SensorStateTest.AboveWarning_IsWarning
[       OK ] SensorStateTest.EqualAccident_StillWarning
[       OK ] SensorStateTest.AboveAccident_IsAccident
[       OK ] SensorStateTest.ZeroThreshold_NeverAlarms

[----------] 2 tests from SensorStatsTest
[       OK ] SensorStatsTest.AverageMinMax
[       OK ] SensorStatsTest.SingleValue

[----------] 3 tests from DeviceStatusTest
[       OK ] DeviceStatusTest.NormalDisconnectBecomesWarning
[       OK ] DeviceStatusTest.CriticalDisconnectBecomesAccident
[       OK ] DeviceStatusTest.FanFaultIsAccidentAndManualValueRestoresConnection

[----------] 1 test from SensorIntegrationTest
[       OK ] SensorIntegrationTest.TimeIntegralUsesSimulatedSeconds

[----------] 2 tests from VentilationMetricsTest
[       OK ] VentilationMetricsTest.IntegratesFlowAndRuntime
[       OK ] VentilationMetricsTest.StoppedFanDoesNotAccumulateAirVolume

[----------] 1 test from ConfigLoaderTest
[       OK ] ConfigLoaderTest.ReadsThresholdsRoomAndFanParameters

[----------] 1 test from MaintenanceLogTest
[       OK ] MaintenanceLogTest.AppendsAndReadsCsvRecord

[----------] 2 tests from MonitoringSystemTest
[       OK ] MonitoringSystemTest.ReportContainsAirExchangeAndMode
[       OK ] MonitoringSystemTest.FilterReplacementWritesLogAndResetsPressure

[----------] 1 test from LogFileStrategyTest
[       OK ] LogFileStrategyTest.ReadsValueAfterLabel

[==========] 19 tests from 9 test suites ran.
[  PASSED  ] 19 tests.
```

## 3. 覆盖的关键逻辑

- 阈值严格大于比较，以及等于阈值时的边界行为；
- 平均值、最小值、最大值统计；
- 普通断线预警、严重断线事故和手动恢复；
- 风机故障事故状态及手动输入后的恢复；
- 采样值对模拟时间的积分；
- 累计送/排风量、平均流量、换气次数和风机运行时间；
- 风机停止时不累计送风风量和送风运行时间；
- 从 `sensors.conf` 读取房间、风机和传感器阈值参数；
- CSV 过滤器维护日志的写入与回读；
- 过滤器更换后写入维护记录并复位压差；
- 生产报告包含换气指标、运行模式和累计风量；
- 从旧文本日志中按传感器名称提取测量值。

## 4. 主程序冒烟运行

使用脚本输入依次执行“3 个模拟周期 → 过滤器更换 → 保存报告 → 退出”，程序正常生成：

```text
log.txt
reports/monitoring-report.txt
docs/filter-maintenance-log.csv
```

示例报告见 `reports/monitoring-report.txt`。
