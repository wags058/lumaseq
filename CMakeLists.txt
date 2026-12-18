cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})

project(lumaseq)

target_sources(app PRIVATE
    src/main.c
    src/leds.c
    src/sequencer.c
    src/pattern_timer.c
    src/pattern_speed.c
    src/buttons.c
    src/ble.c
    src/control_command.c
    src/ble_control.c
    src/sequencer_state.c
    src/led_timing.c
    src/board_telemetry.c
    src/firmware_info.c
    src/board_monitor.c
    src/morse.c
    src/ble_morse.c
    )

target_include_directories(app PRIVATE include)
if(CONFIG_LUMASEQ_MORSE_RECEIVE)
    target_sources(app PRIVATE src/morse_nn.c src/ble_morse_receive.c)
    target_include_directories(app PRIVATE model)
    # Keep neural matrix operations fast while the rest of the app uses -Os.
    set_source_files_properties(src/morse_nn.c PROPERTIES COMPILE_OPTIONS "-O3")
endif()
