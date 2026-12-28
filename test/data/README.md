# SML-Aufzeichnungen

Rohdaten vom IR-Lesekopf (binär, `*.bin`). Jede Datei hier wird von `test/CMakeLists.txt`
automatisch getestet: Sie muss mindestens einen gültigen Frame enthalten, und jeder
gültige Frame muss sich parsen lassen. Nur eigene Aufzeichnungen ablegen (Lizenz!).

| Datei | Zähler | Herkunft |
|---|---|---|
| `easymeter_q3b.bin` | Easymeter Q3B, 5 Frames | eigenes Log (Projekt *smarty*), anonymisiert |

## Aufzeichnen

```
curl -s http://<ip>/sml/raw | xxd -r -p > lepus.bin
```

Mehrere Frames: den Aufruf im Abstand von ein paar Sekunden wiederholen und die Dateien
mit `cat` aneinanderhängen.

## Anonymisieren (vor dem Einchecken!)

Die Frames enthalten die Zählernummer (`1-0:0.0.0` bzw. `1-0:96.1.0`, Server-ID) und die
Server-ID der Nachrichten. Das Repo ist öffentlich, also vorher ersetzen:

```
build-test/test_sml_parser lepus.bin                    # zeigt u. a. die Zählernummer
xxd -p -c 1000 lepus.bin                                # Bytes der Server-ID suchen
test/sml_anonymize.py lepus.bin test/data/lepus_3.100_ohne_pin.bin \
    --replace 0b0a0141504101xxxxxxxx=0b0a0141504101ffffffff
```

`0b` ist das TL-Byte, `0a 01 41 50 41` = Server-ID, Sparte 1, Hersteller „APA“, dann
Fabrikationsblock und 4 Byte Nummer: `xxxxxxxx` durch die echten Bytes ersetzen.

Das Skript ersetzt Bytefolgen gleicher Länge im Payload jedes Frames und berechnet die
CRC jeder SML-Nachricht und des Frames neu. Ohne `--replace` prüft es nur die CRCs.
