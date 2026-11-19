if(CMAKE_BUILD_TYPE AND NOT CMAKE_BUILD_TYPE STREQUAL "Release")
    message(FATAL_ERROR "The embedded Python comparison prototype requires a Release build")
endif()

find_package(Python3 REQUIRED COMPONENTS
    Interpreter
    Development.Embed
)
find_package(Qt6 REQUIRED COMPONENTS
    Test
)
execute_process(
    COMMAND "${Python3_EXECUTABLE}" -I -c "import sys; print(sys.base_prefix)"
    OUTPUT_VARIABLE embedded_python_home
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE embedded_home_result
)
if(NOT embedded_home_result EQUAL 0)
    message(FATAL_ERROR "Cannot resolve the selected interpreter's base installation")
endif()
file(TO_CMAKE_PATH "${embedded_python_home}" embedded_python_home)

set(embedded_source "${CMAKE_SOURCE_DIR}/src/PythonProcessor/src/Embedded")
set(embedded_sdk "${CMAKE_SOURCE_DIR}/src/PythonProcessor/Runtime")
set(embedded_output "${CMAKE_BINARY_DIR}/benchmarks/CodeflowEmbedded")

add_library(EmbeddedPythonPrototype STATIC
    "${embedded_source}/EmbeddedRuntime.h"
    "${embedded_source}/EmbeddedRuntime.cpp"
)
target_compile_features(EmbeddedPythonPrototype PUBLIC cxx_std_20)
target_include_directories(EmbeddedPythonPrototype PUBLIC
    "${embedded_source}"
)
target_link_libraries(EmbeddedPythonPrototype PUBLIC
    Python3::Python
    Termaster::PluginApi
    Qt6::Core
)

qt_add_executable(CodeflowEmbeddedProfile
    CodeflowEmbeddedProfile.cpp
)
target_compile_features(CodeflowEmbeddedProfile PRIVATE cxx_std_20)
target_link_libraries(CodeflowEmbeddedProfile PRIVATE
    Core
    PythonProcessorBackend
    EmbeddedPythonPrototype
    Qt6::Core
)
target_compile_definitions(CodeflowEmbeddedProfile PRIVATE
    EMBEDDED_PROFILE_PYTHON="${Python3_EXECUTABLE}"
    EMBEDDED_PROFILE_HOME="${embedded_python_home}"
    EMBEDDED_PROFILE_SDK="${embedded_sdk}"
    EMBEDDED_PROFILE_HOST="${embedded_source}/EmbeddedHost.py"
    EMBEDDED_PROFILE_CONFIGURATION="$<CONFIG>"
)

qt_add_executable(EmbeddedTests
    "${CMAKE_SOURCE_DIR}/tools/tests/Python/EmbeddedTests.cpp"
)
target_link_libraries(EmbeddedTests PRIVATE
    EmbeddedPythonPrototype
    Qt6::Test
)
add_test(NAME EmbeddedTests COMMAND EmbeddedTests -o -,txt)
set_tests_properties(EmbeddedTests PROPERTIES
    TIMEOUT 90
    ENVIRONMENT "TERMASTER_EMBEDDED_PYTHON_HOME=${embedded_python_home};TERMASTER_PYTHON_RUNTIME_ROOT=${embedded_sdk};TERMASTER_EMBEDDED_HOST=${embedded_source}/EmbeddedHost.py"
)

foreach(target IN ITEMS
    CodeflowEmbeddedProfile
    EmbeddedTests
)
    set_target_properties(${target} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${embedded_output}/$<0:>"
    )
    if(WIN32)
        find_file(embedded_python_dll
            NAMES "python${Python3_VERSION_MAJOR}${Python3_VERSION_MINOR}.dll"
            PATHS "${embedded_python_home}"
            NO_DEFAULT_PATH
            REQUIRED
        )
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${embedded_python_dll}"
                "$<TARGET_FILE_DIR:${target}>"
            VERBATIM
        )
    endif()
endforeach()
