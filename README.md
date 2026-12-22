# 送排风通风装置参数登记与监控系统

“编程技术”课程变体 3 的 C++ 控制台项目。程序模拟送风温度、湿度、过滤器压差、风机转速和加热器温度等参数，实现阈值判断、统计指标、控制台/文件日志和手动设值。

## 当前实现

- 传感器阈值与单位建模；
- 随机数据采集和手动数值输入；
- `NORMAL`、`WARNING`、`ACCIDENT` 三级状态判断；
- 平均值、最小值、最大值统计；
- 控制台观察者和日志文件观察者；
- GoogleTest 单元测试；
- CMake 构建与 CTest 测试；
- Doxygen 配置及已生成的 HTML 文档。

项目中使用的设计模式包括：

1. **Singleton**：`Logger` 日志器；
2. **Strategy**：`DataStrategy` / `RandomStrategy` 数据生成策略；
3. **Observer**：`Observer`、`ConsoleObserver`、`FileObserver`；
4. **Factory Method**：`SensorFactory` 传感器创建工厂。

## 目录说明

```text
homework/          主程序和核心 Sensor 类
Sample-Test1/      GoogleTest 单元测试
docs/html/         Doxygen 生成的 HTML 文档
CMakeLists.txt     CMake 构建配置
Doxyfile           Doxygen 配置
log.txt            示例运行日志
```

> `homework/Sensor.h` 是 CMake 和测试使用的核心头文件；根目录下的 `Sensor.h` 为早期副本。

## 构建与测试

当前 CMake 配置面向 Windows + MSVC。

```powershell
cmake -S . -B build
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

生成的主要程序：

```text
build/Debug/VentMonitor.exe
build/Debug/SensorTests.exe
```

也可以使用 Visual Studio 打开 `homework/homework.slnx`。

## 生成 Doxygen 文档

```powershell
doxygen Doxyfile
```

然后打开：

```text
docs/html/index.html
```

## 运行

执行 `VentMonitor.exe` 后按控制台菜单操作：

1. 模拟三次数据采集；
2. 查看统计报告；
3. 查看当前状态；
4. 手动设置传感器数值；
5. 退出。

运行日志默认写入项目根目录的 `log.txt`。

## 后续待完善内容

当前版本仍需按任务书补充：外部配置文件读取、风机/加热器故障与传感器断线状态、总换气量和设备运行时间积分、过滤器维护日志，以及更完整的生产报告。
