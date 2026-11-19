find_package(Python3 COMPONENTS Interpreter QUIET)
set(TERMASTER_PYTHON_EXECUTABLE "${Python3_EXECUTABLE}" CACHE INTERNAL "Python interpreter for plugin tests")
add_library(PythonProcessorBackend STATIC
    src/Codeflow.h
    src/Codeflow.cpp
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
