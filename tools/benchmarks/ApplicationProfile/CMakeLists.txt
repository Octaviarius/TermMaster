if(NOT WIN32)
    message(FATAL_ERROR "ApplicationProfile currently requires Windows process counters")
endif()

find_package(Qt6 REQUIRED COMPONENTS
    SerialPort
    Widgets
)
qt_add_executable(ApplicationProfile
    ApplicationProfile.cpp
)
target_link_libraries(ApplicationProfile PRIVATE
    App
    Qt6::SerialPort
    psapi
)
target_compile_features(ApplicationProfile PRIVATE cxx_std_20)

if(MSVC)
    target_link_options(ApplicationProfile PRIVATE
        /MAP
    )
endif()

target_include_directories(ApplicationProfile PRIVATE
    "${CMAKE_SOURCE_DIR}/src/App/src"
)

add_executable(AuditProfile EXCLUDE_FROM_ALL
    AuditProfile.cpp
)
target_link_libraries(AuditProfile PRIVATE
    App
    psapi
)
target_compile_features(AuditProfile PRIVATE cxx_std_20)
target_include_directories(AuditProfile PRIVATE
    "${CMAKE_SOURCE_DIR}/src/Core/src"
    "${CMAKE_SOURCE_DIR}/src/App/src"
)

qt_add_executable(SettingsProfile EXCLUDE_FROM_ALL
    SettingsProfile.cpp
)
target_link_libraries(SettingsProfile PRIVATE
    App
)
target_compile_features(SettingsProfile PRIVATE cxx_std_20)
target_include_directories(SettingsProfile PRIVATE
    "${CMAKE_SOURCE_DIR}/src/App/src"
)
add_dependencies(SettingsProfile
    SerialTerminal
    ConsoleTerminal
    SocketTerminal
)
