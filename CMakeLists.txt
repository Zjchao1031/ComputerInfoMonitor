cmake_minimum_required(VERSION 3.21)

project(ComputerInfoMonitor
    VERSION 0.1.0
    DESCRIPTION "i.MX6ULL computer information monitor"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Network Widgets)

qt_standard_project_setup()

set(CMAKE_AUTORCC ON)

add_library(monitor-components OBJECT
    resources/resources.qrc
    include/core/app_config.h
    include/core/fixed_parameters.h
    include/core/monitor_service.h
    include/model/history_series_ids.h
    include/model/monitor_snapshot.h
    include/ui/connection_status_widget.h
    include/ui/cpu_detail_page.h
    include/ui/cpu_sensor_tree.h
    include/ui/dashboard_page.h
    include/ui/detail_header.h
    include/ui/elided_label.h
    include/ui/gpu_detail_page.h
    include/ui/history_chart.h
    include/ui/main_window.h
    include/ui/memory_detail_page.h
    include/ui/metric_field.h
    include/ui/monitor_card.h
    include/ui/theme.h
    include/ui/touch_tool_button.h
    src/core/app_config.cpp
    src/core/lhm_json_parser.cpp
    src/core/lhm_json_parser.h
    src/core/lhm_parser_worker.cpp
    src/core/lhm_parser_worker.h
    src/core/monitor_service.cpp
    src/ui/connection_status_widget.cpp
    src/ui/cpu_detail_page.cpp
    src/ui/cpu_sensor_tree.cpp
    src/ui/dashboard_page.cpp
    src/ui/detail_header.cpp
    src/ui/gpu_detail_page.cpp
    src/ui/history_chart.cpp
    src/ui/main_window.cpp
    src/ui/memory_detail_page.cpp
    src/ui/metric_field.cpp
    src/ui/monitor_card.cpp
    src/ui/reading_display.h
    src/ui/theme.cpp
    src/ui/touch_tool_button.cpp
)

target_link_libraries(monitor-components
    PUBLIC
        Qt6::Core
        Qt6::Network
        Qt6::Widgets
)

target_include_directories(monitor-components
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

if(MSVC)
    target_compile_options(monitor-components PUBLIC /W4 /permissive- /utf-8)
else()
    target_compile_options(monitor-components PUBLIC -Wall -Wextra -Wpedantic)
endif()

qt_add_executable(computer-info-monitor src/main.cpp)
target_link_libraries(computer-info-monitor PRIVATE monitor-components)

option(BUILD_TESTING "Build the offscreen UI regression tests" OFF)
if(BUILD_TESTING)
    enable_testing()
    add_executable(monitor-ui-tests tests/ui_tests.cpp)
    target_link_libraries(monitor-ui-tests PRIVATE monitor-components)
    add_test(NAME monitor-ui COMMAND monitor-ui-tests -platform offscreen)
    if(WIN32 AND EXISTS "$ENV{SystemRoot}/Fonts")
        # Windows 的 offscreen 插件不一定能找到系统字体，缺少字体时每个数字都按方框计宽。
        set_tests_properties(monitor-ui PROPERTIES ENVIRONMENT "QT_QPA_FONTDIR=$ENV{SystemRoot}/Fonts")
    endif()
    add_executable(monitor-status-tests tests/status_tests.cpp)
    target_link_libraries(monitor-status-tests PRIVATE monitor-components)
    add_test(NAME monitor-status COMMAND monitor-status-tests)
    add_test(NAME monitor-history COMMAND monitor-status-tests --history)
    set_tests_properties(monitor-status monitor-history PROPERTIES TIMEOUT 18)
endif()

set_target_properties(computer-info-monitor PROPERTIES
    OUTPUT_NAME "computer-info-monitor"
)

install(TARGETS computer-info-monitor
    RUNTIME DESTINATION bin
)

add_custom_command(TARGET computer-info-monitor POST_BUILD
    COMMAND "${CMAKE_COMMAND}"
        "-DMONITOR_CONFIG_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/monitor.ini"
        "-DMONITOR_CONFIG_DESTINATION=$<TARGET_FILE_DIR:computer-info-monitor>/monitor.ini"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CopyMonitorConfig.cmake"
    VERBATIM
)

install(FILES monitor.ini
    DESTINATION bin
)

