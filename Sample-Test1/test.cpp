// SensorTests.cpp —— 针对 Sensor 关键逻辑的单元测试
#include <gtest/gtest.h>
#include "Sensor.h"
// ============ 测试 updateState：状态判断的分支与边界 ============

// 远低于阈值 → NORMAL
TEST(SensorStateTest, BelowThreshold_IsNormal) {
    Sensor s(L"Temp", 60.0, 75.0, L"C");
    s.setManualValue(30.0);
    EXPECT_EQ((int)s.getState(), 0);
}

// 刚好等于预警阈值 → NORMAL（因为是 > 不是 >=）
TEST(SensorStateTest, EqualWarning_StillNormal) {
    Sensor s(L"Temp", 60.0, 75.0, L"C");
    s.setManualValue(60.0);
    EXPECT_EQ((int)s.getState(), 0);
}

// 略超预警阈值 → WARNING
TEST(SensorStateTest, AboveWarning_IsWarning) {
    Sensor s(L"Temp", 60.0, 75.0, L"C");
    s.setManualValue(61.0);
    EXPECT_EQ((int)s.getState(), 1);
}

// 刚好等于事故阈值 → WARNING（等于事故线仍算预警）
TEST(SensorStateTest, EqualAccident_StillWarning) {
    Sensor s(L"Temp", 60.0, 75.0, L"C");
    s.setManualValue(75.0);
    EXPECT_EQ((int)s.getState(), 1);
}

// 略超事故阈值 → ACCIDENT
TEST(SensorStateTest, AboveAccident_IsAccident) {
    Sensor s(L"Temp", 60.0, 75.0, L"C");
    s.setManualValue(76.0);
    EXPECT_EQ((int)s.getState(), 2);
}

// 阈值为0（风扇）→ 永不报警，始终 NORMAL
TEST(SensorStateTest, ZeroThreshold_NeverAlarms) {
    Sensor s(L"Fan", 0.0, 0.0, L"rpm");
    s.setManualValue(999.0);
    EXPECT_EQ((int)s.getState(), 0);
}

// ============ 测试 updateStats：统计计算（平均值/最值）============

TEST(SensorStatsTest, AverageMinMax) {
    Sensor s(L"Temp", 60.0, 75.0, L"C");
    s.setManualValue(10.0);
    s.setManualValue(20.0);
    s.setManualValue(30.0);
    EXPECT_DOUBLE_EQ(s.getAverage(), 20.0);
    EXPECT_DOUBLE_EQ(s.getMin(), 10.0);
    EXPECT_DOUBLE_EQ(s.getMax(), 30.0);
}

// 单个值：平均=最小=最大
TEST(SensorStatsTest, SingleValue) {
    Sensor s(L"Temp", 60.0, 75.0, L"C");
    s.setManualValue(42.0);
    EXPECT_DOUBLE_EQ(s.getAverage(), 42.0);
    EXPECT_DOUBLE_EQ(s.getMin(), 42.0);
    EXPECT_DOUBLE_EQ(s.getMax(), 42.0);
}