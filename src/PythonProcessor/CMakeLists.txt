find_package(Python3 COMPONENTS Interpreter QUIET)
option(TERMASTER_EMBEDDED_PYTHON "Build optional embedded Python execution support" ON)
if(TERMASTER_EMBEDDED_PYTHON)
    find_package(Python3 COMPONENTS Interpreter Development.Embed QUIET)
endif()
set(TERMASTER_PYTHON_EXECUTABLE "${Python3_EXECUTABLE}" CACHE INTERNAL "Python interpreter for plugin tests")
add_library(PythonProcessorBackend STATIC
    src/Codeflow.h
    src/Codeflow.cpp
    src/Embedded/EmbeddedService.h
    src/Embedded/EmbeddedService.cpp
    src/Gui/PythonHighlighter.h
    src/Gui/PythonHighlighter.cpp
)
target_compile_features(PythonProcessorBackend PUBLIC cxx_std_20)
target_include_directories(PythonProcessorBackend PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
target_link_libraries(PythonProcessorBackend PUBLIC
    Termaster::PluginApi
    Qt6::Core
    Qt6::Gui
)
target_compile_definitions(PythonProcessorBackend PRIVATE
    TERMASTER_PYTHON_RUNTIME="${CMAKE_CURRENT_SOURCE_DIR}/Runtime"
    TERMASTER_PYTHON_DEFAULT="${Python3_EXECUTABLE}"
)
# Only the optional helper imports CPython. Process execution remains usable
# when the helper or the configured Python installation is unavailable.
if(TERMASTER_EMBEDDED_PYTHON AND Python3_Development.Embed_FOUND)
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
    if(WIN32)
        find_file(embedded_python_library
            NAMES "python${Python3_VERSION_MAJOR}${Python3_VERSION_MINOR}.dll"
            PATHS "${embedded_python_home}"
            NO_DEFAULT_PATH
            REQUIRED
        )
    else()
        set(embedded_python_library "${Python3_LIBRARIES}")
    endif()
    add_library(EmbeddedPythonRuntime SHARED
        src/Embedded/EmbeddedRuntime.h
        src/Embedded/EmbeddedRuntime.cpp
    )
    target_compile_features(EmbeddedPythonRuntime PUBLIC cxx_std_20)
    target_compile_definitions(EmbeddedPythonRuntime PRIVATE
        TERMASTER_EMBEDDED_BUILD
    )
    target_include_directories(EmbeddedPythonRuntime PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Embedded"
    )
    target_link_libraries(EmbeddedPythonRuntime PRIVATE
        Python3::Python
        Termaster::PluginApi
        Qt6::Core
    )
    set_target_properties(EmbeddedPythonRuntime PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugin/PythonProcessor/${TERMASTER_PLUGIN_LIBRARY_DIR}"
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugin/PythonProcessor/${TERMASTER_PLUGIN_LIBRARY_DIR}"
    )
    target_compile_definitions(PythonProcessorBackend PRIVATE
        TERMASTER_EMBEDDED_PYTHON_HOME="${embedded_python_home}"
        TERMASTER_EMBEDDED_PYTHON_EXECUTABLE="${Python3_EXECUTABLE}"
        TERMASTER_EMBEDDED_PYTHON_LIBRARY="${embedded_python_library}"
        TERMASTER_EMBEDDED_HELPER_NAME="$<TARGET_FILE_NAME:EmbeddedPythonRuntime>"
        TERMASTER_EMBEDDED_HELPER_FILE="$<TARGET_FILE:EmbeddedPythonRuntime>"
    )
    add_dependencies(PythonProcessorBackend EmbeddedPythonRuntime)
    install(TARGETS EmbeddedPythonRuntime
        RUNTIME DESTINATION "plugin/PythonProcessor/${TERMASTER_PLUGIN_LIBRARY_DIR}"
        LIBRARY DESTINATION "plugin/PythonProcessor/${TERMASTER_PLUGIN_LIBRARY_DIR}"
    )
else()
    message(STATUS "Embedded Python unavailable; Codeflow Process execution remains enabled")
endif()
termaster_add_plugin(PythonProcessor
    SOURCES
        src/PythonPlugin.h
        src/PythonPlugin.cpp
)
target_link_libraries(PythonProcessor PRIVATE
    PythonProcessorBackend
)
add_custom_target(PythonRuntime ALL
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/Runtime"
        "${CMAKE_BINARY_DIR}/plugin/PythonProcessor/${TERMASTER_PLUGIN_LIBRARY_DIR}/Python"
    VERBATIM
)
add_dependencies(PythonProcessor PythonRuntime)
termaster_compile_help(
    TARGET PythonProcessorHelp
    NAMESPACE org.termaster.pythonprocessor
    OUTPUT_FILE "${CMAKE_BINARY_DIR}/plugin/PythonProcessor/${TERMASTER_PLUGIN_LIBRARY_DIR}/help/PythonProcessor.qch"
    MANIFESTS
        "${CMAKE_CURRENT_SOURCE_DIR}/Help/manifest.json"
)
add_dependencies(PythonProcessor PythonProcessorHelp)
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/Runtime/"
    DESTINATION "plugin/PythonProcessor/${TERMASTER_PLUGIN_LIBRARY_DIR}/Python"
    FILES_MATCHING PATTERN "*.py"
)
