cmake_minimum_required(VERSION 3.16)
project(kinetic VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(KINETIC_CORE_SOURCES
    core/src/board_engine.cpp
    core/src/config.cpp
    core/src/eye_controller.cpp
    core/src/fire_mode.cpp
    core/src/kinetic_c.cpp
    core/src/protocol.cpp
    core/src/sequencer.cpp
    core/src/telemetry.cpp
    core/src/trigger_filter.cpp
)

add_library(kinetic_core STATIC ${KINETIC_CORE_SOURCES})
target_include_directories(kinetic_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/core/include
        ${CMAKE_CURRENT_SOURCE_DIR}/hal/include
)
if(MSVC)
    target_compile_options(kinetic_core PRIVATE /W4 /WX)
else()
    target_compile_options(kinetic_core PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

add_library(kinetic_shared SHARED ${KINETIC_CORE_SOURCES})
set_target_properties(kinetic_shared PROPERTIES
    OUTPUT_NAME "kinetic"
)
if(WIN32)
    set_target_properties(kinetic_shared PROPERTIES PREFIX "")
endif()
target_compile_definitions(kinetic_shared PRIVATE KINETIC_BUILD_SHARED)
target_include_directories(kinetic_shared
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/core/include
        ${CMAKE_CURRENT_SOURCE_DIR}/hal/include
)
if(MSVC)
    target_compile_options(kinetic_shared PRIVATE /W4 /WX)
else()
    target_compile_options(kinetic_shared PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

add_executable(kinetic_sim
    targets/host_sim/main.cpp
)
target_link_libraries(kinetic_sim PRIVATE kinetic_core)
if(NOT MSVC)
    target_compile_options(kinetic_sim PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

enable_testing()

add_executable(kinetic_tests
    tests/test_main.cpp
    tests/test_trigger_filter.cpp
    tests/test_eye_controller.cpp
    tests/test_fire_mode_nxl.cpp
    tests/test_sequencer_and_safety.cpp
    tests/test_config_and_protocol.cpp
    tests/test_board_integration.cpp
)
target_link_libraries(kinetic_tests PRIVATE kinetic_core)
target_include_directories(kinetic_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
if(NOT MSVC)
    target_compile_options(kinetic_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME kinetic_unit_and_compliance_tests COMMAND kinetic_tests)

add_executable(kinetic_c_abi_test
    tests/test_c_abi.c
)
target_link_libraries(kinetic_c_abi_test PRIVATE kinetic_core)
if(NOT MSVC)
    target_compile_options(kinetic_c_abi_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME kinetic_c99_abi_test COMMAND kinetic_c_abi_test)
