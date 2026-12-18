find_package(Qt6 REQUIRED COMPONENTS
    Test
    Widgets
)

if(TARGET PythonProcessorBackend)
    qt_add_executable(CodeflowTests
        CodeflowTests.cpp
    )
    target_compile_features(CodeflowTests PRIVATE cxx_std_20)
    target_link_libraries(CodeflowTests PRIVATE
        Core
        PythonProcessorBackend
        Qt6::Test
    )
    add_test(NAME CodeflowTests COMMAND CodeflowTests -o -,txt)
    set_tests_properties(CodeflowTests PROPERTIES
        # Debug also starts both Python execution modes for each shared fixture.
        TIMEOUT 180
    )

endif()

qt_add_executable(LineflowSdkTests
    LineflowSdkTests.cpp
)
target_link_libraries(LineflowSdkTests PRIVATE
    Termaster::PluginApi
    Qt6::Test
)
add_test(NAME LineflowSdkTests COMMAND LineflowSdkTests -o -,txt)

qt_add_executable(LineflowRunnerTests LineflowRunnerTests.cpp)
target_link_libraries(LineflowRunnerTests PRIVATE Termaster::PluginApi Qt6::Test)
add_test(NAME LineflowRunnerTests COMMAND LineflowRunnerTests -o -,txt)

foreach(target IN ITEMS
    LineflowRuntimeTests
    LineflowFixtureTests
    LineflowLifecycleTests
    LineflowCoroutineTests
    LineflowBackgroundTests
    LineflowProducerTests
    LineflowAdmissionTests
    LineflowAckTests
    LineflowChildTests
)
    qt_add_executable(${target}
        ${target}.cpp
    )
    target_link_libraries(${target} PRIVATE
        Core
        Termaster::PluginApi
        Qt6::Test
    )
    add_test(NAME ${target} COMMAND ${target} -o -,txt)
endforeach()

set(LINEFLOW_TEST_PROBE ON)
add_subdirectory("${PROJECT_SOURCE_DIR}/examples/LineflowNodes" LineflowNodes)
unset(LINEFLOW_TEST_PROBE)
set_target_properties(LineflowNodes PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/probes/$<CONFIG>"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/probes/$<CONFIG>"
)
qt_add_executable(LineflowPluginTests
    LineflowPluginTests.cpp
)
target_link_libraries(LineflowPluginTests PRIVATE
    Core
    Qt6::Test
    Qt6::Widgets
)
target_compile_definitions(LineflowPluginTests PRIVATE
    "NODE_PLUGIN=\"$<TARGET_FILE:LineflowNodes>\""
)
add_dependencies(LineflowPluginTests LineflowNodes)
add_test(NAME LineflowPluginTests COMMAND LineflowPluginTests -o -,txt)
set_tests_properties(LineflowPluginTests PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1"
)

qt_add_executable(LineflowPropertyTests
    LineflowPropertyTests.cpp
)
target_link_libraries(LineflowPropertyTests PRIVATE
    Core
    Termaster::PluginApi
    Qt6::Test
    Qt6::Widgets
)
add_test(NAME LineflowPropertyTests COMMAND LineflowPropertyTests -o -,txt)

qt_add_executable(ThreadedProcessorTests
    ThreadedProcessorTests.cpp
)
target_compile_features(ThreadedProcessorTests PRIVATE cxx_std_20)
target_link_libraries(ThreadedProcessorTests PRIVATE
    Core
    Qt6::Test
)
add_test(NAME ThreadedProcessorTests COMMAND ThreadedProcessorTests -o -,txt)

qt_add_executable(DuplexProcessorTests
    DuplexProcessorTests.cpp
)
target_link_libraries(DuplexProcessorTests PRIVATE
    Core
    Qt6::Test
)
add_test(NAME DuplexProcessorTests COMMAND DuplexProcessorTests)

qt_add_executable(ProcessingTests
    ProcessingTests.cpp
)
target_link_libraries(ProcessingTests PRIVATE
    Core
    Qt6::Test
)
add_test(NAME ProcessingTests COMMAND ProcessingTests)

qt_add_executable(ProcessorDefaultsTests
    ProcessorDefaultsTests.cpp
)

target_link_libraries(ProcessorDefaultsTests PRIVATE
    Core
    Qt6::Test
)
add_test(NAME ProcessorDefaultsTests COMMAND ProcessorDefaultsTests)

qt_add_executable(ProcessorCatalogTests
    ProcessorCatalogTests.cpp
)
target_link_libraries(ProcessorCatalogTests PRIVATE
    Core
    Qt6::Test
)
if(TARGET PythonProcessorBackend)
    target_link_libraries(ProcessorCatalogTests PRIVATE
        PythonProcessorBackend
    )
    target_compile_definitions(ProcessorCatalogTests PRIVATE
        TERMASTER_CATALOG_PYTHON
    )
endif()
add_test(NAME ProcessorCatalogTests COMMAND ProcessorCatalogTests)

qt_add_executable(ProcessorRefactoringTests
    ProcessorRefactoringTests.cpp
)

target_link_libraries(ProcessorRefactoringTests PRIVATE
    Core
    Qt6::Test
)
add_test(NAME ProcessorRefactoringTests COMMAND ProcessorRefactoringTests)

qt_add_executable(FramerProcessorTests
    FramerProcessorTests.cpp
)

target_include_directories(FramerProcessorTests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/Core/src/Processing"
)
target_link_libraries(FramerProcessorTests PRIVATE
    Core
    Qt6::Test
)
add_test(NAME FramerProcessorTests COMMAND FramerProcessorTests)

qt_add_executable(TimedFramerProcessorTests
    TimedFramerProcessorTests.cpp
)

target_include_directories(TimedFramerProcessorTests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/Core/src/Processing"
)

target_link_libraries(TimedFramerProcessorTests PRIVATE
    Core
    Qt6::Test
)
add_test(NAME TimedFramerProcessorTests COMMAND TimedFramerProcessorTests)

qt_add_executable(PatternFramerProcessorTests
    PatternFramerProcessorTests.cpp
)

target_include_directories(PatternFramerProcessorTests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/Core/src/Processing"
)

target_link_libraries(PatternFramerProcessorTests PRIVATE
    Core
    Qt6::Test
)
add_test(NAME PatternFramerProcessorTests COMMAND PatternFramerProcessorTests)

qt_add_executable(CodecProcessorTests
    CodecProcessorTests.cpp
)

target_include_directories(CodecProcessorTests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/Core/src/Processing"
)
target_link_libraries(CodecProcessorTests PRIVATE
    Core
    Qt6::Test
)
add_test(NAME CodecProcessorTests COMMAND CodecProcessorTests)

qt_add_executable(CompressionProcessorTests
    CompressionProcessorTests.cpp
)
target_include_directories(CompressionProcessorTests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/Core/src/Processing"
)
target_link_libraries(CompressionProcessorTests PRIVATE
    Core
    Qt6::Test
)
add_test(NAME CompressionProcessorTests COMMAND CompressionProcessorTests)

qt_add_executable(GateProcessorTests
    GateProcessorTests.cpp
)

target_include_directories(GateProcessorTests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/Core/src/Processing"
)
target_link_libraries(GateProcessorTests PRIVATE
    Core
    Qt6::Test
)
add_test(NAME GateProcessorTests COMMAND GateProcessorTests)

qt_add_executable(TimestampProcessorTests
    TimestampProcessorTests.cpp
)
target_include_directories(TimestampProcessorTests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/Core/src/Processing"
)
target_link_libraries(TimestampProcessorTests PRIVATE
    Core
    Qt6::Test
)
add_test(NAME TimestampProcessorTests COMMAND TimestampProcessorTests)

qt_add_executable(ProcessorPropertiesTests
    ProcessorPropertiesTests.cpp
)
target_link_libraries(ProcessorPropertiesTests PRIVATE
    Core
    Qt6::Test
)
add_test(NAME ProcessorPropertiesTests COMMAND ProcessorPropertiesTests)

qt_add_executable(PacerProcessorTests
    PacerProcessorTests.cpp
)
target_link_libraries(PacerProcessorTests PRIVATE
    Core
    Qt6::Test
)
add_test(NAME PacerProcessorTests COMMAND PacerProcessorTests)

qt_add_executable(LengthProcessorTests
    LengthProcessorTests.cpp
)

target_include_directories(LengthProcessorTests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/Core/src/Processing"
)

target_link_libraries(LengthProcessorTests PRIVATE
    Core
    Qt6::Test
    Qt6::Widgets
)
add_test(NAME LengthProcessorTests COMMAND LengthProcessorTests)

qt_add_executable(ChecksumProcessorTests
    ChecksumProcessorTests.cpp
)

target_include_directories(ChecksumProcessorTests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/Core/src/Processing"
)

target_link_libraries(ChecksumProcessorTests PRIVATE
    Core
    Qt6::Test
    Qt6::Widgets
)
add_test(NAME ChecksumProcessorTests COMMAND ChecksumProcessorTests)

qt_add_executable(StuffingProcessorTests
    StuffingProcessorTests.cpp
)

target_include_directories(StuffingProcessorTests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/Core/src/Processing"
)

target_link_libraries(StuffingProcessorTests PRIVATE
    Core
    Qt6::Test
)
add_test(NAME StuffingProcessorTests COMMAND StuffingProcessorTests)
set_tests_properties(StuffingProcessorTests PROPERTIES
    ENVIRONMENT "QT_FORCE_STDERR_LOGGING=1"
)

qt_add_executable(ProcessorFamilyTests
    ProcessorFamilyTests.cpp
)
target_include_directories(ProcessorFamilyTests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/Core/src/Processing"
)
target_link_libraries(ProcessorFamilyTests PRIVATE
    Core
    Qt6::Test
    Qt6::Widgets
)
add_test(NAME ProcessorFamilyTests COMMAND ProcessorFamilyTests)

qt_add_executable(LineflowEndpointTests
    LineflowEndpointTests.cpp
)
target_link_libraries(LineflowEndpointTests PRIVATE
    Core
    Qt6::Test
)
add_test(NAME LineflowEndpointTests COMMAND LineflowEndpointTests)

qt_add_executable(TapProcessorTests
    TapProcessorTests.cpp
)
target_include_directories(TapProcessorTests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/Core/src/Processing"
)
target_link_libraries(TapProcessorTests PRIVATE
    Core
    Qt6::Test
)
add_test(NAME TapProcessorTests COMMAND TapProcessorTests)

if(TARGET PythonProcessorBackend)
    if(TERMASTER_PYTHON_EXECUTABLE)
        add_test(NAME PythonDocumentationTests
            COMMAND "${TERMASTER_PYTHON_EXECUTABLE}" -B "${CMAKE_SOURCE_DIR}/tools/tests/Python/DocumentationTests.py"
        )
        add_test(NAME PythonSdkTests
            COMMAND "${TERMASTER_PYTHON_EXECUTABLE}" -B "${CMAKE_SOURCE_DIR}/tools/tests/Python/SdkTests.py"
        )
        set_tests_properties(PythonSdkTests PROPERTIES TIMEOUT 90)
        add_test(NAME PythonProducerTests
            COMMAND "${TERMASTER_PYTHON_EXECUTABLE}" -B "${CMAKE_SOURCE_DIR}/tools/tests/Python/ProducerTests.py"
        )
        set_tests_properties(PythonProducerTests PROPERTIES TIMEOUT 30)
        add_test(NAME PythonSdkConformanceTests
            COMMAND "${TERMASTER_PYTHON_EXECUTABLE}" -B "${CMAKE_SOURCE_DIR}/tools/tests/Python/SdkConformanceTests.py"
        )
        set_tests_properties(PythonSdkConformanceTests PROPERTIES TIMEOUT 90)
        add_test(NAME PythonHelpExamplesTests
            COMMAND "${TERMASTER_PYTHON_EXECUTABLE}" -B "${CMAKE_SOURCE_DIR}/tools/tests/Python/HelpExamplesTests.py"
        )
        set_tests_properties(PythonHelpExamplesTests PROPERTIES TIMEOUT 120)
        add_test(NAME PythonNodeRecipes
            COMMAND "${TERMASTER_PYTHON_EXECUTABLE}" -B -P "${PROJECT_SOURCE_DIR}/examples/LineflowNodes/Python/Verify.py"
        )
        set_tests_properties(PythonNodeRecipes PROPERTIES
            TIMEOUT 45
            ENVIRONMENT "PYTHONPATH=$<TARGET_FILE_DIR:PythonProcessor>/Python"
        )
    endif()
    add_dependencies(CodeflowTests PythonRuntime)
endif()

qt_add_executable(ProcessorFixtureTests
    ProcessorFixtureTests.cpp
)
target_link_libraries(ProcessorFixtureTests PRIVATE
    Core
    Qt6::Test
)
add_test(NAME ProcessorFixtureTests COMMAND ProcessorFixtureTests)
set_tests_properties(ProcessorFixtureTests PROPERTIES TIMEOUT 20)
