cmake_minimum_required(VERSION 3.24)
project(LineflowNodes LANGUAGES CXX)

if(NOT TARGET Termaster::PluginApi)
    find_package(TermasterPluginApi REQUIRED CONFIG)
endif()

option(LINEFLOW_TEST_PROBE "Enable synthetic SDK acceptance probes" OFF)

termaster_add_nodes(LineflowNodes
    ID "sample.processors"
    TITLE "Example processors"
    VERSION "1.0.0"
    DOCUMENTATION
        Help/Prefix.md
    SOURCES
        Nodes.cpp
)

if(LINEFLOW_TEST_PROBE)
    target_compile_definitions(LineflowNodes PRIVATE LINEFLOW_TEST_PROBE)
endif()
