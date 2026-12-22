# 测试报告

测试时间：2026-12-23

测试环境：Windows、MSVC、CMake 4.5.2、GoogleTest 1.14.0。

## 构建与测试命令

```powershell
cmake -S . -B build
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

## CTest 结果

```text
Test project .../build
    Start 1: SensorTests
1/1 Test #1: SensorTests ......................   Passed    0.09 sec

100% tests passed out of 1

Total Test time (real) =   0.18 sec
```

## GoogleTest 详细结果

```text
[==========] Running 8 tests from 2 test suites.
[----------] 6 tests from SensorStateTest
[ RUN      ] SensorStateTest.BelowThreshold_IsNormal
[       OK ] SensorStateTest.BelowThreshold_IsNormal
[ RUN      ] SensorStateTest.EqualWarning_StillNormal
[       OK ] SensorStateTest.EqualWarning_StillNormal
[ RUN      ] SensorStateTest.AboveWarning_IsWarning
[       OK ] SensorStateTest.AboveWarning_IsWarning
[ RUN      ] SensorStateTest.EqualAccident_StillWarning
[       OK ] SensorStateTest.EqualAccident_StillWarning
[ RUN      ] SensorStateTest.AboveAccident_IsAccident
[       OK ] SensorStateTest.AboveAccident_IsAccident
[ RUN      ] SensorStateTest.ZeroThreshold_NeverAlarms
[       OK ] SensorStateTest.ZeroThreshold_NeverAlarms
[----------] 6 tests from SensorStateTest

[----------] 2 tests from SensorStatsTest
[ RUN      ] SensorStatsTest.AverageMinMax
[       OK ] SensorStatsTest.AverageMinMax
[ RUN      ] SensorStatsTest.SingleValue
[       OK ] SensorStatsTest.SingleValue
[----------] 2 tests from SensorStatsTest

[==========] 8 tests from 2 test suites ran.
[  PASSED  ] 8 tests.
```

## 覆盖的关键逻辑

- 低于预警阈值时为 `NORMAL`；
- 等于阈值时保持原状态（程序使用严格大于比较）；
- 超过预警阈值时为 `WARNING`；
- 超过事故阈值时为 `ACCIDENT`；
- 阈值为 `0` 的风机转速参数不参与报警；
- 多次采样后的平均值、最小值和最大值统计。
