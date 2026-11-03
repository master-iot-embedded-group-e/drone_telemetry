# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(drone_telemetry)

target_sources(app PRIVATE
    src/main.c
    src/control.c
    src/sensors.c
    src/ldr.c
    src/gps.c
    src/gpio.c
    src/rgb.c
    src/button.c
)

target_include_directories(app PRIVATE)