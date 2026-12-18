cmake_minimum_required(VERSION 3.24)
project(TermasterSdkCompileChecks LANGUAGES CXX)

find_package(TermasterPluginApi REQUIRED CONFIG)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

foreach(case IN ITEMS 0 1 2 3 4 5 6 7)
    try_compile(compiled
        "${CMAKE_CURRENT_BINARY_DIR}/Case${case}"
        SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/Bindings.cpp"
        CXX_STANDARD 20
        CXX_STANDARD_REQUIRED ON
        COMPILE_DEFINITIONS "-DTEST_CASE=${case}"
        LINK_LIBRARIES Termaster::PluginApi
        OUTPUT_VARIABLE diagnostics
    )
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/Case${case}.log" "${diagnostics}")
    if(case EQUAL 0 AND NOT compiled)
        message(FATAL_ERROR "Positive SDK control failed: ${diagnostics}")
    elseif(NOT case EQUAL 0 AND compiled)
        message(FATAL_ERROR "Invalid SDK binding case ${case} unexpectedly compiled")
    endif()
endforeach()

find_package(Qt6 REQUIRED COMPONENTS Test)
add_executable(LineflowRunnerTests ../LineflowRunnerTests.cpp)
set_target_properties(LineflowRunnerTests PROPERTIES AUTOMOC ON)
target_link_libraries(LineflowRunnerTests PRIVATE Termaster::PluginApi Qt6::Test)
