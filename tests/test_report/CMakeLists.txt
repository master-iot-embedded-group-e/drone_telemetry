cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(test_report)

target_sources(app PRIVATE
  src/test_test_report.c
  src/test_nmea_gga.c
  ../../src/utils/test_mode_report.c
  ../../src/utils/nmea_gga.c
)
target_include_directories(app PRIVATE ../../include/)
