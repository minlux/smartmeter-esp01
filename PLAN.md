# Plan: SML-Smartmeter → MQTT Firmware für ESP-01 (ESP8266)

Stand: 2026-12-28 · Status: **Meilenstein 1 bis 5 umgesetzt** (M3 ohne Lepus-Aufzeichnung, getestet mit Easymeter-Log)

## 1. Ziel

Ein ESP-01 (1 MB) auf einer SGW2-Platine liest über einen IR-Empfänger die SML-Daten
eines Stromzählers (Lepus 3.100.D.S.N.N.N.N.2) am RX-Pin, dekodiert die OBIS-Werte und
schickt sie unverschlüsselt per MQTT an einen Broker.

- Einrichtung (WLAN und MQTT) über einen eigenen Access Point mit Webseite
- Firmware-Update (OTA) über eine REST-API
- Status-LED an GPIO2, Taster an GPIO0

## 2. Hardware: SGW2, Variante mit IR-Eingang

Grundlage: `pvmonitor/sgw/hardware/sgw2/sgw_sch.pdf`. Gegenüber dem Original ist die
RX-Schaltung geändert.

| Signal | Pin | Beschaltung | Verwendung |
|---|---|---|---|
| RXD | GPIO3 | **geändert:** 10k Pull-up nach 3V3, IR-Fototransistor nach GND | UART0 RX, SML-Eingang |
| GPIO0 | GPIO0 | R6 10k Pull-up, Taster PROG nach GND | Onboarding-Taster (aktiv LOW) |
| GPIO2 | GPIO2 | LED1 + R5 1k nach 3V3 | Status-LED (aktiv LOW) |
| TXD | GPIO1 | Pegelwandler T1 → WR_RXD (Stecker SMA) | nicht benötigt; optional Debug-Log |
| RST | – | DS1233A-Reset, Taster RST | – |

Hinweise:

- **GPIO0 und GPIO2 sind Boot-Pins.** Ist der Taster beim Einschalten schon gedrückt,
  startet der ESP im Flash-Modus statt in der Firmware. Die LED-Beschaltung gegen 3V3
  hält GPIO2 beim Boot HIGH, das passt so.
- **Polarität RX:** Ohne Licht zieht der Pull-up auf HIGH (UART-Idle), ein IR-Puls zieht
  auf LOW. Es sollte also ohne Invertierung funktionieren. Zur Sicherheit wird die
  Invertierung trotzdem schaltbar (UART-Register `UCRXI`).
- **Seriell flashen:** Fällt Licht auf den IR-Empfänger, stört das RX. Nach dem ersten
  Flash läuft alles über die REST-OTA.

## 3. Grundsatzentscheidung: ESPHome, Arduino oder SGW-Firmware als Basis

### Option A: ESPHome

Pro: Es gibt einen fertigen `sml`-Baustein, außerdem MQTT, Web-OTA (`/update`),
`captive_portal` und die Möglichkeit, GPIO-Muster für LED und Taster zu konfigurieren.

Contra, und das widerspricht deinen Anforderungen:

- **MQTT-Broker, User und Passwort werden fest in die Firmware gebaut.** Im
  Captive Portal von ESPHome kann man nur WLAN-Zugangsdaten eintragen.
- Der Access Point ist bei ESPHome nur eine **Rückfallebene, wenn das WLAN nicht
  erreichbar ist**. Ein Start per Taster (5 s im 60-s-Fenster) ginge nur über
  Lambda-Konstrukte und ist nicht vorgesehen.
- MQTT, Web-Server, OTA und SML zusammen sind auf 1 MB mit OTA knapp, und man hat
  wenig Kontrolle über die Größe.

→ ESPHome geht nur, wenn man den Broker fest einkompiliert und auf das Taster-Onboarding
verzichtet. **Nicht empfohlen.**

### Option B: Neue Firmware mit PlatformIO und Arduino

WiFiManager, PubSubClient und ESP8266WebServer mit `Update` ergeben schnell ein
Ergebnis. Allerdings wäre das eine zweite, abweichende Code-Basis neben deiner
SGW-Firmware.

### Option C: Auf `pvmonitor/sgw/firmware_idf` aufbauen (ESP8266_RTOS_SDK) – **gewählt**

Die SGW-Firmware V4.x läuft auf genau dieser Hardware und bringt den größten Teil schon mit:

| Benötigt | Vorhanden in `firmware_idf` |
|---|---|
| Taster-Fenster nach dem Start, 5 s halten → Onboarding | `app_btn`, Start-Logik (20-s-Fenster, wird übernommen) |
| LED-Blinkcodes | `app_led`, Muster in `doc/pvm-sgw-onboarding.txt` |
| Access Point mit Einrichtungsseite | `e82_wifi`, `index_htmlz.c`, `PUT /credentials` |
| REST-API | Mongoose (`mgooi`), `doc/openapi.yaml` |
| OTA per REST | `PUT /firmware` (`ota.cpp`, mit RSA-Signatur), Partitionen ota_0/ota_1 mit je 480 KB |
| Persistenz | `e82_nvs` (NVS) |
| Neustart, Systeminfo | `/reset`, `/sysinfo` |
| MQTT | **neu**, MQTT-Client von Mongoose (`mg_mqtt_*`), ist in `mongoose.c` enthalten |
| SML | **neu** |

Vorgehen: Die Bausteine werden **in dieses Repo kopiert** (kein Submodul, weil sich die
beiden Projekte unabhängig entwickeln sollen). Der SMA- und Wechselrichter-Teil
(`sma/`, `app_task.cpp`), Server-Poll-OTA und Token-Logik fallen weg; neu kommen SML
und MQTT dazu.

Nach Meilenstein 1 ist das Image 429 KB groß (Log-Level Info). MQTT über Mongoose
braucht nur wenige KB zusätzlich, dazu kommt der SML-Parser (wenige KB).

## 4. Betriebsablauf

Der Normalbetrieb startet sofort, das Taster-Fenster (**20 s**, wie bei der SGW) läuft parallel.

```
Power-on
   │
   ├─ keine gültige WLAN/MQTT-Konfiguration? ──────────────────► ONBOARDING
   │
   ▼
NORMAL (sofort): WLAN verbinden, MQTT, SML lesen, publishen, REST-API
   │
   │  parallel, während der ersten 20 s:
   │  GPIO0 ununterbrochen 5 s LOW?
   │        ja → Flag "onboarding" setzen (RTC-RAM/NVS) → Neustart
   ▼
ONBOARDING: Access Point "SMARTMETER-<chipid>", Webseite und REST unter 192.168.4.1
   │  gespeichert + /reset   oder   15 min Timeout
   ▼
Neustart → NORMAL
```

- **Kein Wechsel STA→AP zur Laufzeit:** Bei erkanntem Tastendruck wird nur ein Flag
  gesetzt und neu gestartet. Der neue Start geht dann direkt in den AP-Modus. Das hält
  die Firmware einfach. Der Neustart wartet, bis der Taster losgelassen ist; ein
  Software-Neustart wertet die Boot-Pins aber ohnehin nicht neu aus.
- Nach 20 s wird der Taster ignoriert.
- Im Normalbetrieb verbindet sich WLAN automatisch neu, MQTT mit Backoff. Als letzte
  Rückfallebene gibt es einen Neustart, wenn 30 min lang keine Verbindung besteht (keine
  IP-Adresse, oder MQTT eingerichtet, aber nicht verbunden; umgesetzt in M5). Fehlende
  SML-Frames lösen keinen Neustart aus.

## 5. LED-Blinkcodes (GPIO2, aktiv LOW)

Die Muster der SGW werden übernommen. Im Betrieb zeigt die LED, ob SML-Frames ankommen:

| Zustand | Muster |
|---|---|
| Start, Taster-Fenster offen (20 s) | schnelles Flackern 100/100 ms |
| Taster wird gehalten | LED dauerhaft an, bis 5 s erreicht sind |
| Onboarding (AP aktiv) | 100 ms an / 300 ms aus |
| WLAN wird verbunden | 1 Blitz alle 1,6 s |
| WLAN verbunden, MQTT nicht | 2 Blitze alle 1,6 s |
| **Betrieb** (MQTT verbunden) | LED aus, **kurzer Blitz (50 ms) pro gültigem SML-Frame** |
| Betrieb, aber seit > 10 s kein gültiger SML-Frame | 3 Blitze alle 1,6 s |

Begründung für den Blitz pro Frame: Der Zähler sendet etwa alle 1–4 s. So sieht man beim
Ausrichten des IR-Kopfs sofort, ob Daten mit korrekter CRC ankommen, und im Betrieb, dass
alles läuft. Frames mit CRC-Fehler blitzen nicht.

Hinweis: Bei der SGW bedeutet der Doppelblitz „Betrieb“, hier „WLAN ok, MQTT nicht“.

## 6. Einrichtung und Konfiguration

Neue Felder auf der Einrichtungsseite; REST: `PUT /credentials` (WLAN) und `GET/PUT /mqtt`:

- WLAN: SSID, Passwort (wie bisher)
- MQTT: Host, Port (Standard 1883), User, Passwort (optional), Topic-Präfix
  (Standard `smartmeter/<chipid>`); kein Publish-Intervall, gesendet wird pro SML-Frame

Alles wird im NVS gespeichert. Passwörter werden beim Lesen (`GET /mqtt`) nicht zurückgegeben.
MQTT-Änderungen gelten sofort (Reconnect), WLAN-Änderungen nach dem Neustart.

## 7. REST-API (Normalbetrieb und Onboarding)

| Methode | Pfad | Funktion |
|---|---|---|
| GET | `/` | Einrichtungs- bzw. Statusseite |
| GET | `/sysinfo` | Version, Uptime, RSSI, freier Heap, MQTT-Status, SML-Zähler (ok/CRC-Fehler) |
| GET | `/measurement` | letzte OBIS-Werte als JSON (mit Hersteller, Zählernummer, Alter) |
| PUT/DELETE | `/credentials` | WLAN-Zugangsdaten |
| GET/PUT | `/mqtt` | MQTT-Konfiguration und -Status |
| PUT | `/firmware` | OTA: `curl -X PUT --data-binary @firmware.signed.bin http://<ip>/firmware` |
| GET | `/reset` | Neustart |
| GET | `/sml/raw` | letzter roher SML-Frame als Hex (für Aufzeichnungen und Tests) |

- **Schutz:** Die RSA-Signaturprüfung beim OTA wird übernommen, mit **eigenem
  Schlüsselpaar** (nicht dem der SGW). `/credentials`, `/mqtt` und `/reset` bleiben ungeschützt (F11).
- `doc/openapi.yaml` wird entsprechend angepasst.

## 8. SML-Empfang und Parser

- UART0 RX, **9600 Baud, 8N1** (Standard für die Info-Schnittstelle moderner
  Messeinrichtungen). UART0 hat nur eine Baudrate, das Log auf TX läuft deshalb auch mit
  9600 Baud. Abgefragt wird im Mongoose-Timer (20 ms), damit gibt es keinen eigenen Task.
- **Framer (umgesetzt, `main/sml/sml_framer.c`):** sucht die Start-Sequenz byteweise,
  wertet im Frame 4-Byte-Gruppen aus (Escape, Ende, Padding) und prüft die CRC. Er
  resynchronisiert bei Byteverlust (nicht ausgerichtete Start-Sequenz), bei Überlauf und
  bei einer Pause > 500 ms im Datenstrom. Geprüft gegen synthetische Frames (Unit-Tests)
  und lokal gegen öffentliche Mitschnitte (libsml-testing, nicht eingecheckt, keine Lizenz).
- **CRC:** CRC-16/X-25 über den ganzen Frame bis einschließlich Padding-Byte, Low-Byte zuerst.
- **TLV-Parser (umgesetzt, `main/sml/sml_parser.c`):** läuft erst nach gültiger CRC über
  den ganzen Frame (Escape entfernt, im Puffer des Framers). Geht die SML-Nachrichten
  strukturiert durch: `SML_GetList.Res` → `valList` → OBIS, Einheit, Scaler, Wert. Kann
  mehrbytige TL-Felder (z. B. 48-Byte-Public-Key `81 81 C7 82 05 FF`) und Listen als
  `valTime`, begrenzt die Verschachtelung und prüft alle Längen. Ein kaputter Frame liefert
  keine Teilergebnisse. Idee und OBIS-Tabelle aus `SmlFrame` im Projekt *smarty* (CC3200),
  dort aber Mustersuche nach `77 07` und nur einbytige TL-Felder.
- **Werte exakt:** Mantisse (`int64`) und Zehnerexponent, kein Fließkomma. JSON mit bis
  zu 4 Nachkommastellen (kWh) bzw. 2 (W), Nullen am Ende entfallen.
- **OBIS-Kennzahlen (alle optional, Fehlendes wird weggelassen):**
  - `1-0:1.8.0/1/2` Bezug gesamt/T1/T2, `1-0:2.8.0/1/2` Einspeisung gesamt/T1/T2 (Wh → kWh)
  - `1-0:16.7.0` Momentanleistung (W, vorzeichenbehaftet); Ersatz: `1-0:1.7.0` (Easymeter)
  - `1-0:36/56/76.7.0` Leistung je Phase
  - `129-129:199.130.3` Hersteller, `1-0:0.0.0` oder `1-0:96.1.0` Zählernummer. Eine
    Server-ID nach DIN 43863-5 wird wie auf dem Zähler gedruckt dargestellt (`1APA01…`).
- **Lepus 3.100:** Der Zähler ist eine moderne Messeinrichtung. Ohne eingegebene **PIN**
  liefert er meist nur die Zählerstände ohne Nachkommastellen und keine Momentanleistung.
  Welche Werte er wirklich sendet, zeigt erst eine Aufzeichnung.
- **Testdaten:** `test/data/easymeter_q3b.bin` (5 Frames eines Easymeter Q3B, aus *smarty*,
  Zählernummer und Server-ID anonymisiert mit `test/sml_anonymize.py`, das auch die CRCs
  neu berechnet). Lokal zusätzlich gegen 9 öffentliche Mitschnitte (libsml-testing) geprüft:
  alle Frames parsen. Die Lepus-Aufzeichnung fehlt noch, sie kommt anonymisiert dazu.
- Der Parser ist **reines C** und läuft auch auf dem PC: Unit-Tests mit `gcc` und
  CMake/ctest in `test/`, unabhängig vom SDK.

## 9. MQTT

- **MQTT-Client von Mongoose** (nicht esp-mqtt): läuft in derselben Ereignisschleife wie
  HTTP-Server und Timer, also ohne eigenen Task und Locks und mit wenig Flash. Dafür
  bekommt `mongoose_ooi` eine kleine `MqttClient`-Klasse (umgesetzt). Klartext, QoS 0,
  MQTT 3.1.1, Keepalive 30 s (Ping, Timeout-Erkennung), Reconnect mit 2 s … 60 s Abstand.
- DNS: Der Resolver von Mongoose fragt den DNS-Server aus dem DHCP (statt 8.8.8.8), damit
  lokale Hostnamen gehen. Kein mDNS.
- Präfix: `smartmeter/<chipid>` (konfigurierbar)

| Topic | Inhalt | Retain |
|---|---|---|
| `…/status` | `online` / `offline` (LWT) | ja |
| `…/state` | `{"import_kwh":12345.6789,"export_kwh":12.3,"power_w":-345}` (nur vorhandene Werte) | nein, pro gültigem SML-Frame mit Messwerten |
| `…/info` | `{"version":…,"name":…,"ip":…,"rssi":-61,"uptime_s":1234,"heap_free":…,"sml_frames_ok":…,"sml_frames_crc_error":…,"sml_frames_error":…}` | ja, alle 60 s |

Keine Home-Assistant-Discovery, keine MQTT-Befehle.

## 10. Projektstruktur (Option C)

```
CMakeLists.txt, partitions.csv, sdkconfig.defaults
dep/ESP8266_RTOS_SDK      (Submodul + Patches wie bei der SGW)
main/
  app_main.c              Start, Zustandsmaschine, Taster-Fenster
  app_btn.*, app_led.*    aus SGW übernommen, LED-Muster erweitert
  e82_wifi.*, e82_nvs.*, e82_sys.*   aus SGW
  mgooi/                  Mongoose (aus SGW)
  ota.*                   PUT /firmware aus SGW, ohne Server-Poll
  app_mqtt.*              MQTT-Konfiguration (NVS, REST), Verbindung, LWT, Publisher
  app_sml.*               UART-Treiber → Framer → Parser → Messwerte
  sml/                    sml_framer.c (mit CRC), sml_parser.c (SDK-unabhängig)
  index_htmlz.c           Einrichtungsseite mit MQTT-Feldern
test/                     Host-Tests für sml/, Beispiel-Dumps
doc/openapi.yaml, doc/anleitung.md (Bedienungsanleitung)
README.md
```

## 11. Meilensteine

1. ✅ **Gerüst:** Repo mit SDK-Submodul, übernommene SGW-Bausteine, SMA-Teil entfernt.
   Die Firmware baut, LED, Taster-Fenster, Onboarding und REST-OTA laufen auf der SGW2.
2. ✅ **SML-Rohempfang:** UART RX, Framer und CRC, `/sml/raw`, Zähler in `/sysinfo`.
   → **Aufzeichnung am Lepus erstellen.**
3. ✅ **SML-Parser:** OBIS-Auswertung, Host-Unit-Tests (synthetisch und Easymeter-Log),
   `/measurement`, Werte in MQTT `state`. Auf der SGW2 getestet mit eingespeisten Frames.
   → **Offen:** Lepus-Aufzeichnung (anonymisiert) als Test ergänzen.
4. ✅ **MQTT** (vorgezogen): Konfiguration (Seite, REST, NVS), MQTT-Client von Mongoose
   (`MqttClient` in `mongoose_ooi`), LWT, `state` und `info`, Reconnect. Getestet auf der
   SGW2 mit einem Test-Broker (Login, Ablehnung, Broker-Ausfall, Präfix-Wechsel, Hostname).
5. ✅ **Feinschliff:** Rückfall-Neustart nach 30 min ohne Verbindung (auch MQTT; getestet
   mit 1 min), Bedienungsanleitung `doc/anleitung.md`, LED-Codes/OpenAPI/README geprüft,
   `/sysinfo` im Onboarding ohne SML/MQTT. Log-Level bleibt INFO (Entscheidung F17).
   Größe: 455 KB von 480 KB.

## 12. Entscheidungen bisher

| # | Thema | Entscheidung |
|---|---|---|
| F1 | Flash | 1 MB |
| F2 | Erststart ohne Konfiguration | direkt ins Onboarding |
| F3 | Home Assistant Discovery | nein |
| F4 | OTA-Weg | REST-API |
| F5 | TX | ungenutzt (optional Debug) |
| F6 | MQTT-Befehle | nein |
| F7 | Normalbetrieb | sofort, Taster-Fenster parallel 20 s |
| F8 | Zähler | Lepus 3.100.D.S.N.N.N.N.2, noch keine Aufzeichnung |
| F9 | TLS | nein |
| F10 | LED im Betrieb | Blitz pro gültigem SML-Frame |
| F11 | Schutz REST-API | nur Signaturprüfung beim OTA |
| F12 | Basis | SGW-Firmware (`firmware_idf`), 20-s-Taster-Fenster |
| F13 | OTA-Schlüssel | eigenes Schlüsselpaar |
| F14 | PIN | noch nicht angefragt, siehe Abschnitt 14 |
| F15 | HTTP-Server / MQTT | Mongoose für beides (statt esp_http_server / esp-mqtt) |
| F16 | MQTT-Takt | ein `state`-Publish pro gültigem SML-Frame, kein Intervall, keine Pufferung |
| F17 | Rückfall-Neustart, Log | Neustart nach 30 min ohne WLAN oder (falls eingerichtet) MQTT; Log-Level bleibt INFO |

## 13. Offene Fragen

- keine

## 14. Lepus-PIN (Apator)

- Den PIN bekommt man **beim Messstellenbetreiber**, meist der örtliche Netzbetreiber.
  Er steht oft auf dem Messstellenbescheid oder lässt sich über ein Online-Formular,
  per Mail oder telefonisch mit der Zählernummer anfordern, in der Regel kostenlos.
- Eingabe mit einer Taschenlampe auf den Lichtsensor des Zählers: Jedes Aufleuchten
  zählt die aktuelle Ziffer hoch, eine Pause wechselt zur nächsten Ziffer.
- Danach im Menü: **„InF On“** (erweiterter Datensatz auf der Info-Schnittstelle, damit
  16.7.0 und Nachkommastellen per SML kommen) und **„PIN OFF“** (dauerhaft entsperrt,
  sonst sperrt sich das Display nach kurzer Zeit wieder).
- Die genaue Bedienfolge steht in der Lepus-Anleitung des Messstellenbetreibers.
- Für die Firmware heißt das: Bis die PIN eingegeben ist, enthält die Aufzeichnung
  vermutlich nur 1.8.0 und 2.8.0. Der Parser muss fehlende Werte tolerieren.

## 15. Optional, später

- **SSE-Stream der Messwerte:** `GET /measurement/stream` (Server-Sent Events), ein Event
  pro gültigem SML-Frame mit demselben JSON wie `/measurement`. Wie im Projekt *smarty*.
  Aufwand gering: `SseConnection` aus `mongoose_ooi` gibt es schon (siehe `/log-stream`),
  der Frame-Callback aus `app_sml` liefert den Takt. Noch nicht umgesetzt.
