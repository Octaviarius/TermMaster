# Use the same VT-streaming ConPTY API as Windows Terminal. Older system
# hosts repaint the entire grid asynchronously on every resize.
set(conpty_version "1.25.261109001")
set(conpty_package "${CMAKE_SOURCE_DIR}/components/ConPTY/Microsoft.Windows.Console.ConPTY.${conpty_version}.nupkg")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${conpty_package}")
file(SHA256 "${conpty_package}" conpty_hash)
if(NOT conpty_hash STREQUAL "3d77f535df848e44225c2a8912ac844fecb23f3057732b639f3034b587496f09")
    message(FATAL_ERROR "Unexpected Microsoft.Windows.Console.ConPTY package checksum")
endif()

if(CMAKE_CXX_COMPILER_ARCHITECTURE_ID MATCHES "^(ARM64|arm64)$" OR CMAKE_SYSTEM_PROCESSOR MATCHES "^(ARM64|aarch64)$")
    set(conpty_arch arm64)
elseif(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(conpty_arch x64)
else()
    set(conpty_arch x86)
endif()

set(conpty_root "${CMAKE_CURRENT_BINARY_DIR}/ConPTY-${conpty_version}")
set(conpty_dll "runtimes/win-${conpty_arch}/native/conpty.dll")
set(conpty_lib "runtimes/win-${conpty_arch}/lib/uap10.0/conpty.lib")
set(conpty_host "build/native/runtimes/${conpty_arch}/OpenConsole.exe")
file(MAKE_DIRECTORY "${conpty_root}")
execute_process(
    COMMAND "${CMAKE_COMMAND}" -E tar xf "${conpty_package}"
        inc/conpty.h
        "${conpty_dll}"
        "${conpty_lib}"
        "${conpty_host}"
    WORKING_DIRECTORY "${conpty_root}"
    RESULT_VARIABLE conpty_result
)
if(NOT conpty_result EQUAL 0)
    message(FATAL_ERROR "Cannot extract the bundled ConPTY runtime for ${conpty_arch}")
endif()

add_library(TermasterConPTY SHARED IMPORTED GLOBAL)
set_target_properties(TermasterConPTY PROPERTIES
    IMPORTED_LOCATION "${conpty_root}/${conpty_dll}"
    IMPORTED_IMPLIB "${conpty_root}/${conpty_lib}"
    INTERFACE_INCLUDE_DIRECTORIES "${conpty_root}/inc"
)

# Keep the signed pair beside each executable and outside plugin discovery.
set(conpty_runtime
    "${conpty_root}/${conpty_dll}"
    "${conpty_root}/${conpty_host}"
)
add_custom_target(termasterConPTYRuntime
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:Termaster>"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        ${conpty_runtime}
        "$<TARGET_FILE_DIR:Termaster>"
    VERBATIM
)
add_dependencies(TermasterConPTY termasterConPTYRuntime)
