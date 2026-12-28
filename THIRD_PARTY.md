# Fremdkomponenten und Lizenzen

Die Firmware als Ganzes steht unter der **GNU General Public License, Version 2**
(siehe [LICENSE](LICENSE)), weil sie Mongoose unter der GPLv2 verwendet.

| Komponente | Pfad | Lizenz |
|---|---|---|
| Mongoose 7.11 (Cesanta Software Ltd.) | `main/mgooi/mongoose.c`, `main/mgooi/mongoose.h` | GPL-2.0-only oder kommerziell; hier unter GPL-2.0 genutzt |
| printf (Marco Paland) | `main/utilities/printf/` | MIT |
| ESP8266_RTOS_SDK (Espressif), Submodul | `dep/ESP8266_RTOS_SDK` | Apache-2.0 (Unterkomponenten siehe dort) |
| Espressif-Beispielcode | `main/app_led.c`, `main/app_btn.c` | Apache-2.0 |
| Espressif-Konsolenbeispiel | `main/e82_sys.c`, `main/e82_sys.h` | Public Domain / CC0 |

Die Copyright- und Lizenzhinweise in den Quelldateien bleiben unverändert erhalten.
