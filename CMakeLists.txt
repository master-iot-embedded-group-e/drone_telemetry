# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(drone_telemetry)

zephyr_include_directories(${CMAKE_CURRENT_LIST_DIR}/include)

# Sources listed one by one, not globbed: CMake advises against GLOB for
# source files (a new file is not noticed without re-running CMake), and a
# stray .c in src/ would end up in the firmware unannounced.
# https://cmake.org/cmake/help/latest/command/file.html#glob-recurse (Note)
target_sources(app PRIVATE
    src/main.c
    src/control.c
    src/utils/test_mode_report.c
    src/utils/nmea_gga.c
    src/sensors/ambient.c
    src/sensors/ldr.c
    src/sensors/temp_hum.c
    src/sensors/gps.c
    src/sensors/imu.c
    src/io/gpio.c
    src/actuators/rgb.c
    src/actuators/button.c
)

target_include_directories(app PRIVATE)
