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
