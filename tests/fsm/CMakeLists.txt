cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(test_fsm)

target_sources(app PRIVATE
  src/test_fsm.c
  ../../src/control.c
)
target_include_directories(app PRIVATE ../../include/)

