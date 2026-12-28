#!/bin/bash
# Liest alle Topics unter smartmeter/ mit (oder das Topic aus $1), z. B. ./sub.sh '#'
docker exec -it smartmeter-mosquitto mosquitto_sub -t "${1:-smartmeter/#}" -v
