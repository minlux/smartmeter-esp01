#!/bin/bash
# Startet einen Mosquitto-Test-Broker (Docker) im Hintergrund auf Port 1883.
# Danach auf dem Geraet als Broker die IP dieses Rechners eintragen.
cd "$(dirname "$0")"
docker run -d --rm --name smartmeter-mosquitto -p 1883:1883 \
    -v "$PWD/mosquitto.conf:/mosquitto/config/mosquitto.conf:ro" eclipse-mosquitto
