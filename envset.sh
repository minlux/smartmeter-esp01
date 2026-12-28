#!/bin/bash

# export IDF_TOOLS_PATH=~/.espressif

. ./dep/ESP8266_RTOS_SDK/export.sh

# COM-Port for serial programming
export ESPPORT=/dev/ttyUSB0
# COM-Port baurate
export ESPBAUD=115200
