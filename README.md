# Smartmeter: SML → MQTT mit ESP-01

Firmware für einen ESP-01 (ESP8266, 1 MB Flash) auf einer SGW2-Platine mit IR-Empfänger
am RX-Pin. Sie liest die SML-Daten eines Stromzählers und schickt sie per MQTT an einen
Broker. Plan und Entscheidungen: [PLAN.md](PLAN.md).

Basis ist die SGW-Firmware (`pvmonitor/sgw/firmware_idf`) auf dem ESP8266_RTOS_SDK
(IDF-Style, CMake). Die Bausteine dafür (WLAN, Taster, LED, REST-Server Mongoose,
signiertes OTA) sind in dieses Repo kopiert.

**Stand: Meilenstein 1 bis 5** (Gerüst, Start-Ablauf, Onboarding, REST-API, OTA;
SML-Empfang mit CRC-Prüfung und OBIS-Auswertung; MQTT; Feinschliff). Eine Aufzeichnung vom
Lepus fehlt noch, getestet ist mit einem Easymeter-Log und öffentlichen Mitschnitten.

Bedienungsanleitung für Anwender: [doc/anleitung.md](doc/anleitung.md).

## Hardware

SGW2 (`pvmonitor/sgw/hardware/sgw2`), RX-Schaltung geändert:

| Pin | Beschaltung | Verwendung |
|---|---|---|
| GPIO3 (RXD) | 10k Pull-up nach 3V3, IR-Fototransistor nach GND | SML-Eingang |
| GPIO0 | 10k Pull-up, Taster nach GND | Onboarding-Taster |
| GPIO2 | LED + 1k nach 3V3 (aktiv LOW) | Status-LED |
| GPIO1 (TXD) | Pegelwandler zum Stecker | Log-Ausgabe (9600 Baud) |

UART0 hat nur eine Baudrate für RX und TX. Weil SML mit 9600 Baud kommt, läuft auch die
Log-Ausgabe mit 9600 Baud. Nur die ersten Zeilen des ROM-Bootloaders kommen mit 74880 Baud.

Ist das Signal des IR-Empfängers invertiert (Licht an = HIGH), in `main/CMakeLists.txt`
`APP_SML_INVERT_RX` definieren. Bei der SGW2-Beschaltung (Fototransistor nach GND) ist das
nicht nötig.

## Setup

Die Toolchain wird einmal pro Rechner installiert (wie bei der SGW, siehe dort `README.md`).

```
git clone --recurse-submodules https://github.com/minlux/smartmeter-esp01.git
cd smartmeter-esp01

# Patches ins SDK einspielen (einmalig nach dem Klonen)
cd dep/ESP8266_RTOS_SDK && git apply ../../dep_ESP8266_RTOS_SDK.patch
cd components/json/cJSON && git apply ../../../../../dep_ESP8266_RTOS_SDK_components_json_cJSON.patch
cd ../../../../..

# Toolchain einmal installieren (falls noch nicht vorhanden)
./dep/ESP8266_RTOS_SDK/install.sh
```

## Build

```
. envset.sh
mkdir -p build && cd build
cmake .. -G Ninja
ninja
```

Das ergibt `build/smartmeter.bin` (zum seriellen Flashen) und
`build/smartmeter.signed.bin` (für OTA).

Die Version steht in `CMakeLists.txt` (`APP_VERSION_*`). Konfiguriert wird mit
`ninja menuconfig`, das Ergebnis landet in `sdkconfig`. Der Log-Level steht auf Info,
auch im Betrieb (Ausgabe auf TX mit 9600 Baud, stört den SML-Empfang auf RX nicht).

### Signierschlüssel

OTA nimmt nur Images an, die mit dem eigenen RSA-2048-Schlüssel dieses Projekts signiert
sind. Das ist nicht der Schlüssel der SGW.

- Der private Schlüssel ist `signing/private.key` (oder `$SMARTMETER_SIGNING_KEY`). Er
  ist **nicht in git**, also an einem sicheren Ort sichern! Ohne ihn lassen sich keine
  OTA-Updates mehr für Geräte im Feld bauen.
- Der öffentliche Schlüssel ist in `main/ota_key.h` einkompiliert.
- Fehlt der private Schlüssel, wird nur `smartmeter.bin` gebaut.

## Flashen (seriell, erstes Mal)

```
. envset.sh
cd build
ninja flash
```

Port und Baudrate stehen in `envset.sh` (`ESPPORT`, `ESPBAUD`). Beim seriellen Flashen
darf kein Licht auf den IR-Empfänger fallen, sonst stört er RX.

## OTA-Update (REST)

```
curl -i -X PUT --data-binary @build/smartmeter.signed.bin http://<ip>/firmware
curl -i http://<ip>/reset
```

Bei ungültiger Signatur antwortet das Gerät mit `403`, und die laufende Firmware bleibt aktiv.

## Bedienung

### Start und Onboarding

- **Ohne gespeicherte WLAN-Zugangsdaten** startet das Gerät direkt im Onboarding.
- **Sonst** verbindet es sich sofort mit dem WLAN. Gleichzeitig ist der Taster
  **20 s** lang aktiv: Wird er **5 s ununterbrochen** gehalten, leuchtet die LED
  dauerhaft. Nach dem Loslassen startet das Gerät neu ins Onboarding.
- Den Taster **nicht schon beim Einschalten** drücken (GPIO0 ist ein Boot-Pin, der ESP
  startet sonst im Flash-Modus). Erst drücken, wenn die LED flackert.

Im Onboarding gibt es den offenen Access Point `SMARTMETER-xxxxxx`, ohne Passwort und
für 15 min. Die Einrichtungsseite liegt unter http://192.168.4.1/. Nach dem Speichern
auf „Neustart“ klicken. Alternativ per REST:

```
curl -i -X PUT -d '{"ssid":"MeinWLAN","password":"MeinPasswort"}' http://192.168.4.1/credentials
curl -i http://192.168.4.1/reset
```

### MQTT

Broker, Port, Benutzer, Passwort und Topic-Präfix werden auf der Einrichtungsseite
eingetragen. Die Seite ist auch im normalen Betrieb unter `http://<ip>/` erreichbar.
Änderungen gelten sofort, ohne Neustart. Alternativ per REST:

```
curl -i -X PUT -d '{"host":"192.168.1.10","user":"smartmeter","password":"geheim"}' http://<ip>/mqtt
curl -s http://<ip>/mqtt
```

- Leerer Broker: MQTT aus. Hostnamen löst der DNS-Server aus dem DHCP auf (z. B. der
  Router). mDNS-Namen (`.local`) gehen nicht, dann die IP eintragen.
- MQTT 3.1.1, QoS 0, kein TLS, Client-ID `SMARTMETER-xxxxxx`, Keepalive 30 s.
- Nach einem Verbindungsabbruch versucht es das Gerät nach 2 s erneut, der Abstand
  verdoppelt sich bis 60 s.
- Rückfallebene: Besteht 30 min lang keine Verbindung (keine IP-Adresse, oder MQTT
  eingerichtet, aber nicht verbunden), startet das Gerät neu.

| Topic | Inhalt | Retain |
|---|---|---|
| `<prefix>/status` | `online` / `offline` (Last Will) | ja |
| `<prefix>/state` | JSON mit den Messwerten, ein Publish pro gültigem SML-Frame | nein |
| `<prefix>/info` | JSON: Version, Name, IP, RSSI, Uptime, freier Heap, SML-Zähler, Hersteller, Zählernummer; alle 60 s | ja |

Präfix-Standard: `smartmeter/xxxxxx` (letzte 3 Bytes der MAC).

### Test-Broker (Docker)

Für die Entwicklung gibt es in `tools/mosquitto/` einen Mosquitto-Broker ohne Anmeldung:

```
tools/mosquitto/start.sh          # startet den Container smartmeter-mosquitto (Port 1883)
tools/mosquitto/sub.sh            # liest alle Topics unter smartmeter/ mit
tools/mosquitto/stop.sh
```

Auf dem Gerät als Broker die IP des Rechners eintragen.

### Messwerte

`<prefix>/state` und `GET /measurement` enthalten nur die Werte, die der Zähler sendet:

| Feld | OBIS | Einheit |
|---|---|---|
| `import_kwh`, `import_t1_kwh`, `import_t2_kwh` | 1.8.0, 1.8.1, 1.8.2 | kWh (bis 4 Nachkommastellen) |
| `export_kwh`, `export_t1_kwh`, `export_t2_kwh` | 2.8.0, 2.8.1, 2.8.2 | kWh |
| `power_w` | 16.7.0 (sonst 1.7.0) | W, positiv = Bezug |
| `power_l1_w`, `power_l2_w`, `power_l3_w` | 36.7.0, 56.7.0, 76.7.0 | W |

Beispiel (Easymeter Q3B): `{"import_kwh":34749.6401,"import_t1_kwh":27460.81,"import_t2_kwh":7288.83,"power_w":4042.75}`.
`GET /measurement` enthält zusätzlich `manufacturer`, `meter_id` und `age_ms`.

Der Lepus liefert ohne PIN wahrscheinlich nur ganze kWh und keine Leistung. Wie man die
PIN bekommt und eingibt, steht in [PLAN.md](PLAN.md), Abschnitt 14.

### LED

| Zustand | Muster |
|---|---|
| Start, Taster-Fenster offen (20 s) | schnelles Flackern (100 ms an/aus) |
| Taster gehalten | dauerhaft an |
| Onboarding (Access Point) | 100 ms an, 300 ms aus |
| WLAN wird verbunden | 1 Blitz alle 1,6 s |
| WLAN verbunden, MQTT nicht (oder nicht eingerichtet) | 2 Blitze alle 1,6 s |
| MQTT verbunden, aber seit 10 s kein gültiger SML-Frame | 3 Blitze alle 1,6 s |
| Betrieb: MQTT verbunden, SML-Frames kommen | aus |
| gültiger SML-Frame empfangen | zusätzlich ein kurzer Blitz (50 ms) |

## REST-API

Siehe [doc/openapi.yaml](doc/openapi.yaml). Ansehen geht mit `doc/serve.sh` und
dann `swagger-ui.html` im Browser.

| Methode | Pfad | Funktion |
|---|---|---|
| GET | `/` | Einrichtungsseite |
| GET | `/sysinfo` | Version, Name, Heap, WLAN, SML- und MQTT-Status |
| GET | `/reset` | Neustart |
| PUT/DELETE | `/credentials` | WLAN-Zugangsdaten |
| GET/PUT | `/mqtt` | MQTT-Konfiguration und -Status |
| PUT | `/firmware` | OTA (signiertes Image) |
| GET | `/measurement` | Messwerte des letzten gültigen SML-Frames (JSON) |
| GET | `/sml/raw` | letzter gültiger SML-Frame (roh, als Hex) |
| GET | `/sml/raw/error` | letzter ungültiger SML-Frame (CRC- oder Formatfehler, als Hex) |
| GET | `/log-stream` | Log als Server-Sent Events (nur mit `APP_REDIRECT_LOG`) |

### SML-Empfang prüfen und aufzeichnen

`GET /sysinfo` zeigt unter `sml` die Zähler: empfangene Bytes, gültige Frames, CRC-Fehler,
sonstige Fehler, nicht auswertbare Frames (`frames_parse_error`) und das Alter des letzten
gültigen Frames.

- `bytes` bleibt 0: Es kommt nichts an. Lesekopf, Ausrichtung und Info-Schnittstelle
  des Zählers prüfen.
- `bytes` steigt, aber nur Fehler: Polarität (`APP_SML_INVERT_RX`) oder Baudrate prüfen.
  `GET /sml/raw/error` zeigt die Rohdaten.

Aufzeichnung für die Tests (Zählernummer und Server-ID vor dem Einchecken anonymisieren,
siehe [test/data/README.md](test/data/README.md)):

```
curl -s http://<ip>/sml/raw | xxd -r -p > lepus.bin
```

## Tests (Host)

Der SML-Code in `main/sml/` (Framer, Parser) hat keine SDK-Abhängigkeit und wird auf dem
PC getestet:

```
cmake -S test -B build-test && cmake --build build-test && ctest --test-dir build-test --output-on-failure
```

Aufzeichnungen in `test/data/*.bin` werden automatisch mitgetestet (Framer und Parser).
`build-test/test_sml_parser <datei.bin>` zeigt die Werte aller Frames einer Aufzeichnung.

## Webseite ändern

`html/index.html` bearbeiten, dann `html/convert.sh` ausführen. Das erzeugt
`main/index_htmlz.c` (deflate-komprimiert).

## Lizenz

GPL-2.0, siehe [LICENSE](LICENSE). Fremdkomponenten und deren Lizenzen stehen in
[THIRD_PARTY.md](THIRD_PARTY.md).
