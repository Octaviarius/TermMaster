find_package(Qt6 REQUIRED COMPONENTS
    Network
    Svg
    Test
    Widgets
)

qt_add_executable(IconTests
    IconTests.cpp
)
target_compile_features(IconTests PRIVATE cxx_std_20)
target_link_libraries(IconTests PRIVATE
    Core
    Qt6::Svg
    Qt6::Test
    Qt6::Widgets
)
add_test(NAME IconTests COMMAND IconTests)
set_tests_properties(IconTests PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1"
)

qt_add_executable(RegisteredSettingsTests
    RegisteredSettingsTests.cpp
)
target_compile_features(RegisteredSettingsTests PRIVATE cxx_std_20)
target_link_libraries(RegisteredSettingsTests PRIVATE
    App
    Qt6::Test
)
target_include_directories(RegisteredSettingsTests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/App/src"
)
add_test(NAME RegisteredSettingsTests COMMAND RegisteredSettingsTests)
set_tests_properties(RegisteredSettingsTests PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1"
)

if(WIN32)
    # Interactive desktop verification only. No CTest entry or automatic UAC.
    add_executable(ConsoleUacProbe EXCLUDE_FROM_ALL
        ConsoleUacProbe.cpp
    )
    target_compile_features(ConsoleUacProbe PRIVATE cxx_std_20)
    target_link_libraries(ConsoleUacProbe PRIVATE
        App
        Qt6::Test
    )
    target_include_directories(ConsoleUacProbe PRIVATE
        "${CMAKE_SOURCE_DIR}/src/App/src"
    )
    add_dependencies(ConsoleUacProbe ConsoleTerminal)
endif()

qt_add_executable(AppTests
    AppTests.cpp
)
target_compile_features(AppTests PRIVATE cxx_std_20)
if(MSVC)
    target_compile_options(AppTests PRIVATE /bigobj)
endif()
target_link_libraries(AppTests PRIVATE
    App
    Qt6::Network
    Qt6::Test
)
add_test(NAME AppTests COMMAND AppTests)
set_tests_properties(AppTests PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1"
)

target_include_directories(AppTests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/App/src"
)

add_dependencies(AppTests
    SerialTerminal
    ConsoleTerminal
    SocketTerminal
)
target_compile_definitions(AppTests PRIVATE
    TERMASTER_SOCKET_PLUGIN_FILE="$<TARGET_FILE:SocketTerminal>"
    TERMASTER_CONSOLE_PLUGIN_FILE="$<TARGET_FILE:ConsoleTerminal>"
    TERMASTER_SERIAL_PLUGIN_FILE="$<TARGET_FILE:SerialTerminal>"
)

if(TARGET MonitoringPlugin)
    add_dependencies(AppTests MonitoringPlugin)
    target_compile_definitions(AppTests PRIVATE
        TERMASTER_MONITOR_FILE="$<TARGET_FILE:MonitoringPlugin>"
    )
endif()

qt_add_executable(CommandEditorTests
    CommandEditorTests.cpp
)
target_compile_features(CommandEditorTests PRIVATE cxx_std_20)
target_link_libraries(CommandEditorTests PRIVATE
    App
    Qt6::Test
)
target_include_directories(CommandEditorTests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/App/src"
)
add_test(NAME CommandEditorTests COMMAND CommandEditorTests)
set_tests_properties(CommandEditorTests PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1"
)

qt_add_executable(AdvancedSenderTests
    AdvancedSenderTests.cpp
)
target_compile_features(AdvancedSenderTests PRIVATE cxx_std_20)
target_link_libraries(AdvancedSenderTests PRIVATE
    App
    Qt6::Test
)
target_include_directories(AdvancedSenderTests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/App/src"
)
add_test(NAME AdvancedSenderTests COMMAND AdvancedSenderTests)
set_tests_properties(AdvancedSenderTests PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1"
)

qt_add_executable(FavoritesEditorTests
    FavoritesEditorTests.cpp
)
target_compile_features(FavoritesEditorTests PRIVATE cxx_std_20)
target_link_libraries(FavoritesEditorTests PRIVATE
    App
    Qt6::Test
)
target_include_directories(FavoritesEditorTests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/App/src"
)
add_test(NAME FavoritesEditorTests COMMAND FavoritesEditorTests)
set_tests_properties(FavoritesEditorTests PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1"
)

if(TARGET PythonProcessorBackend)
    qt_add_executable(CodeflowAppTests
        CodeflowAppTests.cpp
    )
    target_compile_features(CodeflowAppTests PRIVATE cxx_std_20)
    target_include_directories(CodeflowAppTests PRIVATE
        "${CMAKE_SOURCE_DIR}/src/App/src"
    )
    target_link_libraries(CodeflowAppTests PRIVATE
        App
        PythonProcessorBackend
        Qt6::Network
        Qt6::Test
    )
    target_compile_definitions(CodeflowAppTests PRIVATE
        TERMASTER_PYTHON_PLUGIN_FILE="$<TARGET_FILE:PythonProcessor>"
        TERMASTER_SOCKET_PLUGIN_FILE="$<TARGET_FILE:SocketTerminal>"
    )
    if(TARGET EmbeddedPythonRuntime)
        target_compile_definitions(CodeflowAppTests PRIVATE
            TERMASTER_PYTHON_EMBEDDED_TESTS
        )
    endif()
    add_dependencies(CodeflowAppTests SocketTerminal PythonProcessor PythonRuntime)
    add_test(NAME CodeflowAppTests COMMAND CodeflowAppTests -o -,txt)
    set_tests_properties(CodeflowAppTests PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1"
        TIMEOUT 60
    )

endif()
