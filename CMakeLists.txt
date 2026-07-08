# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(hello_world)

target_sources(app PRIVATE 
    src/bsp_adc.c
    src/bsp_dac.c
    src/timer.c
    src/opamp.c
    src/rcm.c
    src/main.c
    src/operator.c
)

