# SML-Aufzeichnungen

Rohdaten vom IR-Lesekopf (binär, `*.bin`), zum Beispiel aus `GET /sml/raw`:

```
curl -s http://<ip>/sml/raw | xxd -r -p > test/data/lepus_3.100_ohne_pin.bin
```

Jede Datei hier wird von `test/CMakeLists.txt` automatisch getestet und muss mindestens
einen gültigen Frame enthalten. Nur eigene Aufzeichnungen ablegen (Lizenz!).
