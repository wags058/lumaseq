cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})

project(lumaseq_sequencer_tests)

target_sources(app PRIVATE
    src/main.c
    ../../src/sequencer.c
    src/test_pattern_speed.c
    ../../src/pattern_speed.c
    src/test_control_command.c
    ../../src/control_command.c
    src/test_sequencer_state.c
    ../../src/sequencer_state.c
    src/test_led_timing.c
    ../../src/led_timing.c
)

target_include_directories(app PRIVATE
    ../../include
)