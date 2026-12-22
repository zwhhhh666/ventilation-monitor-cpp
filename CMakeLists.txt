cmake_minimum_required(VERSION 3.14)
project(VentilationMonitor LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if (MSVC)
    add_compile_options(/utf-8 /EHsc /W3)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
endif()

# 1. 先拉取 GoogleTest
include(FetchContent)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

# 2. 主程序
file(GLOB MAIN_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/homework/*.cpp")
add_executable(VentMonitor ${MAIN_SOURCES})
target_include_directories(VentMonitor PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/homework")

# 3. 单元测试
file(GLOB TEST_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Sample-Test1/*.cpp")
add_executable(SensorTests ${TEST_SOURCES})
target_include_directories(SensorTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/homework")

# Копируем конфигурацию рядом с каталогом сборки.
# 将配置文件复制到构建目录，便于直接运行。
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/config/sensors.conf"
    "${CMAKE_BINARY_DIR}/config/sensors.conf"
    COPYONLY
)
add_custom_command(TARGET VentMonitor POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/config"
        "$<TARGET_FILE_DIR:VentMonitor>/config"
    COMMENT "Copying sensor configuration to output directory"
)

# 4. 链接 gtest（必须在 FetchContent 之后）
target_link_libraries(SensorTests PRIVATE GTest::gtest_main)

# 5. 注册测试
enable_testing()
add_test(NAME SensorTests COMMAND SensorTests)