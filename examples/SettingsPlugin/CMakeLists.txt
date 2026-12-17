cmake_minimum_required(VERSION 3.21)
project(TermasterSettingsExample LANGUAGES CXX)

if(NOT TARGET Termaster::PluginApi)
    find_package(TermasterPluginApi CONFIG REQUIRED)
endif()

termaster_add_plugin(MonitoringPlugin
    OUTPUT_ROOT "${CMAKE_CURRENT_BINARY_DIR}/example"
    SOURCES
        MonitoringPlugin.cpp
        MonitoringPlugin.json
        Settings.qrc
)
set_target_properties(MonitoringPlugin PROPERTIES
    AUTORCC ON
)
