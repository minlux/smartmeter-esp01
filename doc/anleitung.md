# Smartmeter (SML → MQTT): Bedienungsanleitung

Das Gerät liest über einen IR-Lesekopf die Info-Schnittstelle (SML) Ihres Stromzählers
und schickt die Messwerte per MQTT an einen Broker, z. B. Mosquitto oder Home Assistant.

Sie benötigen:

- ein Smartphone, Tablet oder Notebook mit WLAN und Webbrowser
- Name (SSID) und Passwort Ihres WLANs. Das Gerät unterstützt nur das 2,4-GHz-Band.
- optional: Adresse, Benutzer und Passwort Ihres MQTT-Brokers

## 1. LED-Blinkcodes

| Zustand | Muster | Bedeutung |
|---|---|---|
| Start | schnelles Flackern (100 ms an, 100 ms aus) | die ersten 20 s nach dem Einschalten: Der Einrichtungsmodus kann per Taster gestartet werden |
| Taster gehalten | dauerhaft an | nach 5 s loslassen: Das Gerät startet in den Einrichtungsmodus |
| Einrichtungsmodus | 100 ms an, 300 ms aus | eigenes WLAN `SMARTMETER-xxxxxx` für 15 min |
| WLAN wird verbunden | 1 Blitz alle 1,6 s | Bleibt das länger als etwa eine Minute so, stimmen die WLAN-Zugangsdaten vermutlich nicht |
| WLAN verbunden, MQTT nicht | 2 Blitze alle 1,6 s | kein Broker eingetragen, oder der Broker ist nicht erreichbar bzw. lehnt die Anmeldung ab |
| MQTT verbunden, keine Zählerdaten | 3 Blitze alle 1,6 s | seit 10 s kein gültiger Datensatz vom Zähler: Lesekopf prüfen |
| Betrieb | aus, kurzer Blitz bei jedem Datensatz vom Zähler | alles in Ordnung |

Der Blitz pro Datensatz hilft beim Ausrichten des Lesekopfs: Blitzt die LED alle paar
Sekunden, kommen die Daten des Zählers fehlerfrei an.

## 2. Einrichtungsmodus starten

Beim ersten Einschalten, ohne gespeicherte WLAN-Zugangsdaten, startet das Gerät direkt
im Einrichtungsmodus. Später geht es so:

1. Gerät einschalten bzw. neu starten. **Den Taster beim Einschalten noch nicht
   drücken**, sonst startet das Gerät nicht. Warten, bis die LED schnell flackert.
2. Innerhalb der ersten 20 Sekunden den Taster drücken und etwa 5 Sekunden halten.
   Die LED leuchtet dann dauerhaft.
3. Taster loslassen. Das Gerät startet neu in den Einrichtungsmodus.

Verpassen Sie das 20-Sekunden-Fenster, startet das Gerät normal. Starten Sie es dann
neu und versuchen Sie es noch einmal.

## 3. WLAN einrichten

1. Verbinden Sie Ihr Smartphone oder Notebook mit dem WLAN `SMARTMETER-xxxxxx`
   (`xxxxxx` ist bei jedem Gerät anders). Es hat kein Passwort, und es kann sich immer
   nur ein Gerät damit verbinden.
   Manche Smartphones melden „Kein Internet“ und wechseln zurück ins Heim-WLAN.
   Bestätigen Sie dann, dass Sie verbunden bleiben möchten, oder schalten Sie die
   mobilen Daten vorübergehend aus.
2. Öffnen Sie im Browser `http://192.168.4.1/`.
3. Tragen Sie unter **WLAN** die SSID und das Passwort Ihres WLANs ein (Groß- und
   Kleinschreibung beachten). Den MQTT-Teil können Sie gleich mit ausfüllen (siehe
   Abschnitt 4) oder später im Heimnetz.
4. Klicken Sie auf **Speichern**, dann auf **Neustart**. Ohne Neustart beendet das
   Gerät den Einrichtungsmodus nach 15 Minuten von selbst.

## 4. MQTT einrichten

Die Einrichtungsseite ist auch im normalen Betrieb erreichbar: `http://<IP-Adresse>/`.
Die IP-Adresse finden Sie in der Geräteübersicht Ihres Routers (z. B. FRITZ!Box:
„Heimnetz“ → „Netzwerk“) unter dem Namen `SMARTMETER-xxxxxx`. Wir empfehlen, dem Gerät
dort eine feste IP-Adresse zuzuweisen.

| Feld | Bedeutung |
|---|---|
| Broker | Hostname oder IP-Adresse des Brokers. Leer: MQTT aus. Namen mit `.local` gehen nicht, dann die IP eintragen |
| Port | Standard 1883 (unverschlüsselt) |
| Benutzer, Passwort | nur, wenn der Broker eine Anmeldung verlangt. Ein gespeichertes Passwort wird nicht angezeigt; leer lassen, um es zu behalten |
| Topic-Präfix | Standard `smartmeter/xxxxxx` |

Nach **Speichern** gelten die MQTT-Einstellungen sofort, ohne Neustart. Unter „Status“
sehen Sie, ob die Verbindung steht.

Das Gerät veröffentlicht:

| Topic | Inhalt |
|---|---|
| `<Präfix>/status` | `online` oder `offline`. Fällt das Gerät aus, meldet der Broker nach etwa 45 s `offline` |
| `<Präfix>/state` | Messwerte, bei jedem Datensatz vom Zähler (alle 1 bis 4 s), z. B. `{"import_kwh":12345.6789,"export_kwh":12.3,"power_w":-345}` |
| `<Präfix>/info` | Firmware-Version, IP-Adresse, WLAN-Signal, Hersteller und Zählernummer, jede Minute |

Bedeutung der Messwerte: `import_kwh` Bezug (Zählerstand 1.8.0), `export_kwh` Einspeisung
(2.8.0), `power_w` aktuelle Leistung (positiv: Bezug, negativ: Einspeisung). Es werden
nur die Werte gesendet, die Ihr Zähler liefert.

## 5. Lesekopf und Zähler

- Setzen Sie den IR-Lesekopf auf die Info-Schnittstelle des Zählers (die optische
  Schnittstelle oben auf dem Zähler) und richten Sie ihn so aus, dass die LED bei
  jedem Datensatz kurz blitzt.
- Viele moderne Zähler senden ohne **PIN** nur die Zählerstände in ganzen kWh und keine
  aktuelle Leistung. Die PIN bekommen Sie bei Ihrem Messstellenbetreiber (meist der
  Netzbetreiber), in der Regel kostenlos. Eingegeben wird sie mit einer Taschenlampe
  am Lichtsensor des Zählers. Danach im Menü des Zählers den erweiterten Datensatz
  einschalten (z. B. „InF On“) und die PIN-Sperre dauerhaft abschalten („PIN OFF“).
  Die genaue Bedienung steht in der Anleitung Ihres Zählers.

Ob Daten ankommen, zeigt `http://<IP-Adresse>/sysinfo` (Abschnitt `sml`), die
aktuellen Werte `http://<IP-Adresse>/measurement`.

## 6. Neustart

- Auf der Einrichtungsseite: **Neustart**
- im Browser: `http://<IP-Adresse>/reset` (im Einrichtungsmodus `http://192.168.4.1/reset`)
- durch Unterbrechen der Stromversorgung

Nach dem Neustart den Taster nicht drücken, sonst startet der Einrichtungsmodus.

Das Gerät verbindet WLAN und MQTT nach einer Unterbrechung von selbst neu. Besteht 30
Minuten lang keine Verbindung (kein WLAN, oder MQTT ist eingerichtet, aber nicht
verbunden), startet es zur Sicherheit neu.

## 7. Firmware-Update

Updates werden über das Netzwerk eingespielt. Das Gerät nimmt nur Firmware an, die mit
dem Schlüssel des Projekts signiert ist:

```
curl -X PUT --data-binary @smartmeter.signed.bin http://<IP-Adresse>/firmware
curl http://<IP-Adresse>/reset
```

Die neue Firmware startet nach dem Neustart. Bei einer ungültigen Signatur meldet das
Gerät einen Fehler (`403`), die laufende Firmware bleibt aktiv.

## 8. Zugangsdaten löschen

```
curl -X DELETE http://<IP-Adresse>/credentials
```

Nach dem nächsten Neustart startet das Gerät im Einrichtungsmodus.

## Sicherheitshinweis

Das WLAN `SMARTMETER-xxxxxx` im Einrichtungsmodus ist unverschlüsselt. Es ist nur ohne
gespeicherte Zugangsdaten oder nach einem Tastendruck aktiv, und höchstens 15 Minuten
lang. Die Einrichtungsseite und die REST-API im Heimnetz sind ohne Passwort erreichbar,
MQTT ist unverschlüsselt. Betreiben Sie das Gerät nur in einem vertrauenswürdigen
(Heim-)Netz.

Die vollständige Beschreibung der REST-API steht in [openapi.yaml](openapi.yaml).
