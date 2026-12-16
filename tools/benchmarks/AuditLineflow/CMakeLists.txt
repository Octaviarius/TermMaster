cmake_minimum_required(VERSION 3.24)
project(AuditLineflow LANGUAGES CXX)

find_package(TermasterPluginApi CONFIG REQUIRED)

termaster_add_plugin(VectorPlugin
    SOURCES
        VectorPlugin.cpp
        VectorPlugin.json
        Vectors.h
)

add_executable(LineflowExamples
    LineflowExamples.cpp
    Vectors.h
)
target_compile_features(LineflowExamples PRIVATE cxx_std_20)
target_link_libraries(LineflowExamples PRIVATE
    Termaster::PluginApi
    Psapi
)
target_compile_definitions(LineflowExamples PRIVATE
    "VECTOR_PLUGIN=\"$<TARGET_FILE:VectorPlugin>\""
)
add_dependencies(LineflowExamples VectorPlugin)
enable_testing()
add_test(NAME NativePacketVectors COMMAND LineflowExamples)
