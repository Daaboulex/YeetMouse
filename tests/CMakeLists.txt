cmake_minimum_required(VERSION 3.28)
project(YeetMouseTests)

set(CMAKE_CXX_STANDARD 17)

option(YEETMOUSETESTS_ASAN "Build YeetMouseTests with ASan enabled" OFF)
option(YEETMOUSETESTS_UBSAN "Build YeetMouseTests with UBSan enabled" OFF)
option(YEETMOUSETESTS_NO_SANITIZE_RECOVER "Exit immediately on all sanitizer errors" OFF)

# Add flags based on build type
if (CMAKE_BUILD_TYPE STREQUAL "Debug")
    message(STATUS "Configuring with debug flags.")
    message(STATUS "Debug build selected. Compiling with debug information and no optimization.")
    add_compile_options(-g -O0)
    add_link_options(-g)
elseif (CMAKE_BUILD_TYPE STREQUAL "Release")
    message(STATUS "Configuring with release flags.")
    message(STATUS "Release build selected. Compiling with full optimization and assertions disabled.")
    add_compile_options(-O3 -DNDEBUG)
else()
    message(STATUS "Configuring with custom build flags.")
    message(STATUS "Custom build type selected. Compiling with debug information and moderate optimization.")
    add_compile_options(-g -O2)
    add_link_options(-g)
endif()

if (CMAKE_SYSTEM_PROCESSOR STREQUAL "ppc64le")
    message(STATUS "Configuring for ppc64le architecture. Adding __ppc64le__ definition.")
    add_compile_definitions(__ppc64le__)
endif()


if(YEETMOUSETESTS_ASAN)
    message(STATUS "Building with ASan enabled")
    add_compile_options(-fsanitize=address -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address -fno-omit-frame-pointer)
endif()

if(YEETMOUSETESTS_UBSAN)
    message(STATUS "Building with UBSan enabled")
    add_compile_options(-fsanitize=undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=undefined -fno-omit-frame-pointer)
endif()

if(YEETMOUSETESTS_NO_SANITIZE_RECOVER)
    message(STATUS "Enabled -fno-sanitize-recover=all")
    add_compile_options(-fno-sanitize-recover=all)
    add_link_options(-fno-sanitize-recover=all)
endif()

enable_testing()

add_executable(YeetMouseTests main.cpp
        TestManager.cpp
        Tests.cpp
        RawAccelOracle.cpp
        ../gui/FunctionHelper.cpp
        ../gui/RawAccel.cpp
        ../gui/ConfigHelper.cpp
        ../gui/DriverBackend.cpp
        ../gui/DriverHelper.cpp
        ../gui/CustomCurve.cpp
        ../driver/profile_table.c
        ../gui/Profiles.cpp
        ../gui/ImGuiStubs.cpp
        ../driver/accel_modes.c
        ../daemon/packet.c
        ../core/yeetcore.c
        ../core/params.c)

target_compile_definitions(YeetMouseTests PRIVATE TEST_ENV FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
        SCRATCH_DIR="${CMAKE_CURRENT_BINARY_DIR}/scratch")

target_compile_options(YeetMouseTests PRIVATE -funsigned-char -Wall -Wextra -Wsign-compare)

set_source_files_properties(RawAccelOracle.cpp PROPERTIES
        COMPILE_OPTIONS "$<$<CXX_COMPILER_ID:GNU>:-fpermissive;-fno-strict-aliasing>")

target_include_directories(YeetMouseTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_include_directories(YeetMouseTests SYSTEM PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../gui/External)

# The real daemon, for the end-to-end socket tests: the tests start it on a
# socket in the scratch directory and drive it over the wire.
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBEVDEV REQUIRED libevdev)

add_executable(yeetmoused
        ../daemon/yeetmoused.c
        ../daemon/devices.c
        ../daemon/packet.c
        ../daemon/log.c
        ../core/yeetcore.c
        ../core/params.c
        ../driver/profile_table.c
        ../driver/accel_modes.c)

target_compile_definitions(yeetmoused PRIVATE YEETMOUSE_VERSION="test")
target_compile_options(yeetmoused PRIVATE -funsigned-char -Wall -Wextra -Wsign-compare)
target_include_directories(yeetmoused PRIVATE ${LIBEVDEV_INCLUDE_DIRS})
target_link_libraries(yeetmoused PRIVATE ${LIBEVDEV_LINK_LIBRARIES})

add_dependencies(YeetMouseTests yeetmoused)
target_compile_definitions(YeetMouseTests PRIVATE YEETMOUSED_BIN="$<TARGET_FILE:yeetmoused>")
# ctest runs the suite like everyone else does.
add_test(NAME YeetMouseTests COMMAND YeetMouseTests)

add_executable(YeetMouseGuiTests
        GuiTests.cpp
        ../gui/ProfilesGui.cpp
        ../gui/Profiles.cpp
        ../gui/ConfigHelper.cpp
        ../gui/DriverBackend.cpp
        ../gui/DriverHelper.cpp
        ../gui/FunctionHelper.cpp
        ../gui/CustomCurve.cpp
        ../gui/RawAccel.cpp
        ../gui/External/ImGui/imgui.cpp
        ../gui/External/ImGui/imgui_draw.cpp
        ../gui/External/ImGui/imgui_tables.cpp
        ../gui/External/ImGui/imgui_widgets.cpp
        ../driver/accel_modes.c
        ../driver/profile_table.c
        ../daemon/packet.c
        ../core/yeetcore.c
        ../core/params.c)

target_compile_definitions(YeetMouseGuiTests PRIVATE
        TEST_ENV
        YEETMOUSE_TEST_PATHS
        SCRATCH_DIR="${CMAKE_CURRENT_BINARY_DIR}/scratch-gui"
        YEETMOUSED_BIN="$<TARGET_FILE:yeetmoused>")
target_compile_options(YeetMouseGuiTests PRIVATE -funsigned-char -Wall -Wextra -Wsign-compare)
target_include_directories(YeetMouseGuiTests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/..
        ${CMAKE_CURRENT_SOURCE_DIR}/../gui)
target_include_directories(YeetMouseGuiTests SYSTEM PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../gui/External)
set_source_files_properties(
        ../gui/External/ImGui/imgui.cpp
        ../gui/External/ImGui/imgui_draw.cpp
        ../gui/External/ImGui/imgui_tables.cpp
        ../gui/External/ImGui/imgui_widgets.cpp
        PROPERTIES COMPILE_OPTIONS "-w")
add_dependencies(YeetMouseGuiTests yeetmoused)
add_test(NAME YeetMouseGuiTests COMMAND YeetMouseGuiTests)
