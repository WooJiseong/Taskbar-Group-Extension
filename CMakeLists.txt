cmake_minimum_required(VERSION 3.20)
project(TaskbarGroupExtension LANGUAGES CXX)

set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
FetchContent_Declare(nlohmann_json
    URL https://codeload.github.com/nlohmann/json/tar.gz/refs/tags/v3.12.0
    URL_HASH SHA256=4b92eb0c06d10683f7447ce9406cb97cd4b453be18d7279320f7b2f025c10187
)
FetchContent_MakeAvailable(nlohmann_json)

add_library(taskbar_group_projection STATIC
    src/native/interaction/drag_controller.cpp
    src/native/interaction/expansion_controller.cpp
    src/native/layout/group_projection.cpp
    src/native/layout/strip_layout.cpp
    src/native/runtime/group_runtime.cpp
    src/native/runtime/recovery_guard.cpp
    src/native/settings/settings_mutator.cpp
    src/native/settings/settings_snapshot.cpp
)
target_include_directories(taskbar_group_projection PUBLIC src/native)
target_compile_features(taskbar_group_projection PUBLIC cxx_std_20)
target_link_libraries(taskbar_group_projection PRIVATE nlohmann_json::nlohmann_json)

if(WIN32)
    target_compile_definitions(taskbar_group_projection PUBLIC
        _WIN32_WINNT=0x0A00
        WINVER=0x0A00
        NOMINMAX
    )
    if(MSVC)
        target_compile_options(taskbar_group_projection PUBLIC /utf-8)
    endif()
    target_sources(taskbar_group_projection PRIVATE
        src/native/adapter/explorer_probe_win32.cpp
        src/native/settings/settings_file_win32.cpp
    )
    target_link_libraries(taskbar_group_projection PRIVATE advapi32 shell32 ole32 user32 uuid)
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(group_projection_test tests/native/group_projection_test.cpp)
    target_link_libraries(group_projection_test PRIVATE taskbar_group_projection)
    add_test(NAME group_projection COMMAND group_projection_test)

    add_executable(settings_and_interaction_test tests/native/settings_and_interaction_test.cpp)
    target_link_libraries(settings_and_interaction_test PRIVATE taskbar_group_projection)
    add_test(NAME settings_and_interaction COMMAND settings_and_interaction_test
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/groups.synthetic.json")

    add_executable(recovery_guard_test tests/native/recovery_guard_test.cpp)
    target_link_libraries(recovery_guard_test PRIVATE taskbar_group_projection)
    add_test(NAME recovery_guard COMMAND recovery_guard_test)

    add_executable(settings_mutator_test tests/native/settings_mutator_test.cpp)
    target_link_libraries(settings_mutator_test PRIVATE taskbar_group_projection)
    add_test(NAME settings_mutator COMMAND settings_mutator_test)

    add_executable(strip_layout_test tests/native/strip_layout_test.cpp)
    target_link_libraries(strip_layout_test PRIVATE taskbar_group_projection)
    add_test(NAME strip_layout COMMAND strip_layout_test)

    add_executable(drag_controller_test tests/native/drag_controller_test.cpp)
    target_link_libraries(drag_controller_test PRIVATE taskbar_group_projection)
    add_test(NAME drag_controller COMMAND drag_controller_test)
endif()
