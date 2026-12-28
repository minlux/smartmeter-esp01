#!/bin/bash

# export IDF_TOOLS_PATH=~/.espressif

. ./dep/ESP8266_RTOS_SDK/export.sh

# COM-Port for serial programming
export ESPPORT=/dev/ttyUSB1 # ESP-Prog: channel 0 is JTAG, channel 1 is UART
# COM-Port baurate
export ESPBAUD=115200
