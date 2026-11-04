# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(drone_telemetry)

zephyr_include_directories(${CMAKE_CURRENT_LIST_DIR}/include)

target_sources(app PRIVATE
    src/main.c
    src/control/control.c
    src/sensors/sensors.c
    src/sensors/ldr/ldr.c
    src/sensors/gps/gps.c
    src/io/gpio.c
    src/actuators/led/rgb.c
    src/actuators/button/button.c
)

target_include_directories(app PRIVATE)