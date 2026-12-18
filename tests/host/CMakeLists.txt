cmake_minimum_required(VERSION 3.20)
project(lumaseq_timing_host_tests C)

enable_testing()
add_executable(led_timing_tests
    timing_main.c
    ../sequencer/src/test_led_timing.c
    ../../src/led_timing.c
)
target_include_directories(led_timing_tests PRIVATE . ../../include)
target_compile_features(led_timing_tests PRIVATE c_std_99)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(led_timing_tests PRIVATE -Wall -Wextra -Werror)
endif()
add_test(NAME led_timing COMMAND led_timing_tests)

add_executable(morse_tests morse_main.c ../../src/morse.c)
target_include_directories(morse_tests PRIVATE ../../include)
target_compile_features(morse_tests PRIVATE c_std_99)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(morse_tests PRIVATE -Wall -Wextra -Werror)
endif()
add_test(NAME morse COMMAND morse_tests)

# Keep telemetry and model checks independent of Zephyr and the Bluetooth stack.
add_executable(board_telemetry_tests
    ../board_monitor/test_encoding.c
    ../../src/board_telemetry.c
)
target_include_directories(board_telemetry_tests PRIVATE ../../include)
target_compile_features(board_telemetry_tests PRIVATE c_std_99)
add_test(NAME board_telemetry COMMAND board_telemetry_tests)

find_package(Python3 COMPONENTS Interpreter REQUIRED)
add_library(morse_nn_host SHARED ../../src/morse_nn.c)
target_include_directories(morse_nn_host PRIVATE ../../include ../../model)
set_target_properties(morse_nn_host PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
target_compile_features(morse_nn_host PRIVATE c_std_99)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(board_telemetry_tests PRIVATE -Wall -Wextra -Werror)
    target_compile_options(morse_nn_host PRIVATE -O3 -Wall -Wextra -Werror)
endif()
if(UNIX)
    target_link_libraries(morse_nn_host PRIVATE m)
endif()
add_test(NAME morse_nn COMMAND Python3::Interpreter
    ${CMAKE_CURRENT_SOURCE_DIR}/test_morse_nn.py
    $<TARGET_FILE:morse_nn_host>
    ${CMAKE_CURRENT_SOURCE_DIR}/../fixtures/morse_receive.json
)

# C assertions are the test harness; keep them active in Release builds too.
foreach(test_target led_timing_tests morse_tests board_telemetry_tests)
    if(MSVC)
        target_compile_options(${test_target} PRIVATE /UNDEBUG)
    else()
        target_compile_options(${test_target} PRIVATE -UNDEBUG)
    endif()
endforeach()
