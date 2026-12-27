cmake_minimum_required(VERSION 3.24)

project(TS3VR VERSION 0.2.0 LANGUAGES C CXX)

if(NOT WIN32)
    message(FATAL_ERROR "TS3VR currently targets 32-bit Windows only")
endif()
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "Configure with -A Win32: The Sims 3 process is 32-bit")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(TS3VR_OPENXR_SDK "${CMAKE_SOURCE_DIR}/third_party/local/OpenXR-SDK" CACHE PATH "OpenXR-SDK checkout")
if(NOT EXISTS "${TS3VR_OPENXR_SDK}/include/openxr/openxr.h")
    message(FATAL_ERROR "OpenXR-SDK is missing. Set TS3VR_OPENXR_SDK")
endif()

set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(BUILD_API_LAYERS OFF CACHE BOOL "" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(BUILD_CONFORMANCE_TESTS OFF CACHE BOOL "" FORCE)
set(BUILD_SDK_TESTS OFF CACHE BOOL "" FORCE)
set(BUILD_LOADER ON CACHE BOOL "" FORCE)
set(DYNAMIC_LOADER ON CACHE BOOL "" FORCE)
add_subdirectory("${TS3VR_OPENXR_SDK}" "${CMAKE_BINARY_DIR}/openxr-sdk" EXCLUDE_FROM_ALL)

set(TS3VR_BIN_DIR "${CMAKE_SOURCE_DIR}/runtime/bin" CACHE PATH "Runtime payload output; diagnostic builds may use an isolated directory")
foreach(config Debug Release RelWithDebInfo MinSizeRel)
    string(TOUPPER "${config}" config_upper)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${config_upper} "${TS3VR_BIN_DIR}")
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_${config_upper} "${TS3VR_BIN_DIR}")
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_${config_upper} "${CMAKE_BINARY_DIR}/lib/${config}")
endforeach()

# Inventory and native startup must agree. The installed mod never reads
# editable compatibility data from the game directory.
set(profile_file "${CMAKE_SOURCE_DIR}/config/windows-builds.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${profile_file}")
file(READ "${profile_file}" profiles)
string(JSON profile_count LENGTH "${profiles}")
math(EXPR last_profile "${profile_count}-1")
set(rows "")
foreach(index RANGE 0 ${last_profile})
    foreach(key id executable sha256 scripts simcore gameplay)
        string(JSON value GET "${profiles}" ${index} ${key})
        string(LENGTH "${value}" length)
        if(NOT value MATCHES "^[a-zA-Z0-9._-]+$" OR
           (NOT key MATCHES "^(id|executable)$" AND (NOT length EQUAL 64 OR NOT value MATCHES "^[0-9A-F]+$")))
            message(FATAL_ERROR "Invalid Windows game profile field ${index}.${key}")
        endif()
        set(profile_${key} "${value}")
    endforeach()
    string(APPEND rows "{\"${profile_id}\", L\"${profile_executable}\", \"${profile_sha256}\", {\"${profile_scripts}\",\"${profile_simcore}\",\"${profile_gameplay}\"}},\n")
endforeach()
file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/game_profiles.inc" CONTENT "@rows@" @ONLY)

add_library(ts3vr_common STATIC
    src/native/common/game_build.cpp
    src/native/common/log.cpp
    src/native/common/openxr_probe.cpp
    src/native/common/win32_util.cpp
)
target_include_directories(ts3vr_common PUBLIC
    src/native/common
    "${TS3VR_OPENXR_SDK}/include"
)
target_include_directories(ts3vr_common PRIVATE "${CMAKE_BINARY_DIR}")
target_link_libraries(ts3vr_common PUBLIC bcrypt)
target_compile_definitions(ts3vr_common PUBLIC WIN32_LEAN_AND_MEAN NOMINMAX)

add_library(ts3vr_autostart SHARED EXCLUDE_FROM_ALL src/native/autostart/d3d9.cpp src/native/autostart/start_report.cpp)
target_link_libraries(ts3vr_autostart PRIVATE ts3vr_common shell32)
target_compile_definitions(ts3vr_autostart PRIVATE TS3VR_VERSION="${PROJECT_VERSION}")
add_executable(ts3vr_start_tests EXCLUDE_FROM_ALL tests/start_tests.cpp src/native/autostart/start_report.cpp)
target_include_directories(ts3vr_start_tests PRIVATE src/native/autostart)
target_link_libraries(ts3vr_start_tests PRIVATE ts3vr_common shell32)
target_compile_definitions(ts3vr_start_tests PRIVATE TS3VR_VERSION="${PROJECT_VERSION}")
target_compile_options(ts3vr_autostart PRIVATE /W4 /permissive- /EHsc /utf-8)
set_target_properties(ts3vr_autostart PROPERTIES
    OUTPUT_NAME d3d9
    ARCHIVE_OUTPUT_NAME ts3vr_autostart
)
foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(ts3vr_autostart PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY_${config} "${TS3VR_BIN_DIR}/autostart")
endforeach()

enable_language(RC)
set(lesson_art src/native/runtime/lesson_controllers.rc)
set_property(SOURCE ${lesson_art} PROPERTY OBJECT_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/native/runtime/lesson_controllers.png")

add_library(ts3vr_runtime SHARED
    ${lesson_art}
    src/native/runtime/controller_input_adapter.cpp
    src/native/runtime/controller_interaction.cpp
    src/native/runtime/d3d9ex_interop.cpp
    src/native/runtime/d3d9on12_bridge.cpp
    src/native/runtime/d3d9_hooks.cpp
    src/native/runtime/hand_ui_presentation.cpp
    src/native/runtime/hand_panel_interaction.cpp
    src/native/runtime/hand_ui_calibration.cpp
    src/native/runtime/sim_palm_widget.cpp
    src/native/runtime/stock_sim_name.cpp
    src/native/runtime/vr_text_keyboard.cpp
    src/native/runtime/vr_settings.cpp
    src/native/runtime/dllmain.cpp
    src/native/runtime/iat_hook.cpp
    src/native/runtime/openxr_session.cpp
)
target_include_directories(ts3vr_runtime PRIVATE src/native/runtime)
target_link_libraries(ts3vr_runtime PRIVATE ts3vr_common d3d9 d3d11 d3d12 dxgi gdiplus shell32 ole32)
target_compile_definitions(ts3vr_runtime PRIVATE TS3VR_VERSION="${PROJECT_VERSION}")

add_executable(ts3vr_controller_interaction_tests
    tests/controller_interaction_tests.cpp
    src/native/runtime/controller_interaction.cpp
)
target_include_directories(ts3vr_controller_interaction_tests PRIVATE src/native/runtime)
target_compile_definitions(ts3vr_controller_interaction_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)

add_executable(ts3vr_hand_ui_presentation_tests
    ${lesson_art}
    tests/hand_ui_presentation_tests.cpp
    src/native/runtime/hand_panel_interaction.cpp
    src/native/runtime/hand_ui_calibration.cpp
    src/native/runtime/hand_ui_presentation.cpp
    src/native/runtime/sim_palm_widget.cpp)
target_include_directories(ts3vr_hand_ui_presentation_tests PRIVATE src/native/runtime)
target_link_libraries(ts3vr_hand_ui_presentation_tests PRIVATE ts3vr_common gdiplus d3d9 ole32)
target_compile_options(ts3vr_hand_ui_presentation_tests PRIVATE /W4 /permissive- /EHsc /utf-8)

foreach(target ts3vr_runtime ts3vr_controller_interaction_tests)
    target_compile_options(${target} PRIVATE /W4 /permissive- /EHsc /utf-8)
endforeach()

set(TS3VR_VULKAN_INCLUDE "${CMAKE_SOURCE_DIR}/third_party/local/Vulkan-Headers/include" CACHE PATH "Vulkan headers")
target_include_directories(ts3vr_runtime PRIVATE "${TS3VR_VULKAN_INCLUDE}")

target_compile_definitions(ts3vr_hand_ui_presentation_tests PRIVATE TS3VR_PLAYER_BUILD=1)
target_compile_definitions(ts3vr_start_tests PRIVATE TS3VR_PLAYER_BUILD=1)

add_executable(ts3vr_material_tests EXCLUDE_FROM_ALL tests/CheckMaterials.cpp)
target_include_directories(ts3vr_material_tests PRIVATE src/native/runtime)
target_link_libraries(ts3vr_material_tests PRIVATE ts3vr_common)

add_library(wineopenxr SHARED src/native/relay/extension_relay.cpp src/native/relay/extension_relay.def)
set_property(TARGET wineopenxr PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_custom_target(player ALL DEPENDS openxr_loader ts3vr_autostart ts3vr_runtime wineopenxr)
