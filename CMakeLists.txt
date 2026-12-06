cmake_minimum_required(VERSION 3.20.0)

# LoRaWAN modem (driver v2 - supports downlink reception) + CHESTER-X9 in slot A
set(SHIELD ctr_lrw_v2 ctr_x9_a)

# Firmware identification shown by `info show` and the HARDWARIO Manager app
set(ENV{FW_BUNDLE} "local.chester.x9.lrw")
set(ENV{FW_NAME} "CHESTER X9 LoRaWAN Output")
set(FW_VERSION_FALLBACK "v1.0.0")
include(${CMAKE_CURRENT_SOURCE_DIR}/../chester/scripts/version.cmake)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})

project(chester-x9-lrw)

# Tolerate modems with older firmware (see src/app_lrw_compat.c)
zephyr_ld_options(-Wl,--wrap=ctr_lrw_v2_talk_at_async)

target_sources(app PRIVATE src/app_command.c)
target_sources(app PRIVATE src/app_lrw_compat.c)
target_sources(app PRIVATE src/app_output.c)
target_sources(app PRIVATE src/app_shell.c)
target_sources(app PRIVATE src/main.c)
