find_package(Qt6 REQUIRED COMPONENTS
    Test
    Widgets
)
qt_add_executable(LineflowEditorTests
    LineflowEditorTests.cpp
)
target_compile_features(LineflowEditorTests PRIVATE cxx_std_20)
target_include_directories(LineflowEditorTests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/App/src"
)
target_link_libraries(LineflowEditorTests PRIVATE
    App
    Qt6::Test
    Qt6::Widgets
)
add_test(NAME LineflowEditorTests COMMAND LineflowEditorTests)
set_tests_properties(LineflowEditorTests PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1"
)

qt_add_executable(TerminalProcessingTests
    TerminalProcessingTests.cpp
)
target_include_directories(TerminalProcessingTests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/App/src"
)
target_link_libraries(TerminalProcessingTests PRIVATE
    App
    Qt6::Test
    Qt6::Widgets
)
add_test(NAME TerminalProcessingTests COMMAND TerminalProcessingTests)
set_tests_properties(TerminalProcessingTests PROPERTIES
    TIMEOUT 60
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1"
)

qt_add_executable(ProcessorFavoritesTests
    ProcessorFavoritesTests.cpp
)
target_include_directories(ProcessorFavoritesTests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/App/src"
)
target_link_libraries(ProcessorFavoritesTests PRIVATE
    App
    Qt6::Test
)
add_test(NAME ProcessorFavoritesTests COMMAND ProcessorFavoritesTests)

if(TARGET PythonProcessorBackend)
    qt_add_executable(CodeflowEditorTests
        CodeflowEditorTests.cpp
    )
    target_compile_features(CodeflowEditorTests PRIVATE cxx_std_20)
    target_include_directories(CodeflowEditorTests PRIVATE
        "${CMAKE_SOURCE_DIR}/src/App/src"
    )
    target_link_libraries(CodeflowEditorTests PRIVATE
        App
        PythonProcessorBackend
        Qt6::Test
        Qt6::Widgets
    )
    add_test(NAME CodeflowEditorTests COMMAND CodeflowEditorTests)
    set_tests_properties(CodeflowEditorTests PROPERTIES
        TIMEOUT 90
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1"
    )

    qt_add_executable(InlinePythonCodeTests
        InlinePythonCodeTests.cpp
    )
    target_compile_features(InlinePythonCodeTests PRIVATE cxx_std_20)
    target_include_directories(InlinePythonCodeTests PRIVATE
        "${CMAKE_SOURCE_DIR}/src/App/src"
    )
    target_link_libraries(InlinePythonCodeTests PRIVATE
        App
        PythonProcessorBackend
        Qt6::Test
        Qt6::Widgets
    )
    add_dependencies(InlinePythonCodeTests PythonRuntime)
    add_test(NAME InlinePythonCodeTests COMMAND InlinePythonCodeTests -o -,txt)
    set_tests_properties(InlinePythonCodeTests PROPERTIES
        TIMEOUT 90
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1"
    )

endif()

if(TARGET PythonProcessorBackend)
    target_link_libraries(TerminalProcessingTests PRIVATE
        PythonProcessorBackend
    )
    target_compile_definitions(TerminalProcessingTests PRIVATE
        TERMASTER_PYTHON_TESTS
    )
endif()
