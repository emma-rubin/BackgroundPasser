cmake_minimum_required(VERSION 3.20)
cmake_policy(SET CMP0091 NEW)

project(BackgroundPasser VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Link the C++ runtime statically (/MT in Release, /MTd in Debug)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

function(bp_apply_compiler_options target_name)
    if(MSVC)
        target_compile_options(${target_name} PRIVATE
            /W4
            /WX
            /permissive-
            /Zc:__cplusplus
            /utf-8
        )
    else()
        target_compile_options(${target_name} PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Werror
        )
    endif()
endfunction()

# Pure logic library with zero Win32 UI dependencies
add_library(core STATIC
    src/core/config.cpp
    src/core/coordinates.cpp
    src/core/scaling.cpp
)
target_include_directories(core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)
bp_apply_compiler_options(core)

# Native Win32 GUI application
if(WIN32)
    add_executable(BackgroundPasser WIN32
        src/app/app_controller.cpp
        src/app/desktop_host.cpp
        src/app/image_renderer.cpp
        src/app/ini_storage.cpp
        src/app/main.cpp
        src/app/overlay_window.cpp
        src/app/startup_shortcut.cpp
        resources/app.rc
    )

    target_include_directories(BackgroundPasser PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/resources
    )

    target_compile_definitions(BackgroundPasser PRIVATE
        UNICODE
        _UNICODE
        _WIN32_WINNT=0x0A00
    )

    target_link_libraries(BackgroundPasser PRIVATE
        core
        gdiplus
        user32
        gdi32
        shell32
        comdlg32
        ole32
    )

    bp_apply_compiler_options(BackgroundPasser)

    if(MSVC)
        target_link_options(BackgroundPasser PRIVATE
            /SUBSYSTEM:WINDOWS
            /MANIFEST:NO
        )
    endif()
endif()

# Unit tests
include(CTest)
if(BUILD_TESTING)
    add_executable(core_tests
        tests/core_tests.cpp
    )
    target_link_libraries(core_tests PRIVATE core)
    bp_apply_compiler_options(core_tests)

    add_test(NAME core_tests COMMAND core_tests)
endif()
