<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Firmware flashen – ohne Arduino IDE

Jedes Release enthält je Gerät zwei Dateien:

| Datei | Wofür | Wie |
| --- | --- | --- |
| `<gerät>-node-<board>-v<version>-full.bin` | **Erstinstallation** per USB (leeres oder fremdes Gerät) | an Adresse **0x0** schreiben, vorher den Flash löschen |
| `<gerät>-node-<board>-v<version>.bin` | **Updates** | über die Webseite des Geräts (*Firmware-Update*), nicht per USB an 0x0 |

Die `-full.bin` enthält Bootloader, Partitionstabelle, Firmware und – bei Geräten mit Webseite im Dateisystem – auch die Webseite. Danach startet das Gerät seinen Einrichtungs-Hotspot (Tabelle in der [README](../README.md#setup-wlan-und-passwörter-ab-werk)): verbinden, `http://192.168.4.1` öffnen, WLAN und MQTT eintragen. Login ab Werk `admin` / `admin`.

Die Webseite des Geräts lehnt eine `-full.bin` beim Update ab; umgekehrt bringt eine normale `.bin` an Adresse 0x0 ein leeres Gerät nicht zum Laufen.

## Am einfachsten: VanNode Web-Flasher

[hflocki.github.io/vannode/flasher.html](https://hflocki.github.io/vannode/flasher.html) – in Chrome oder Edge öffnen, Gerät und Board wählen, *Installieren*. Die Seite nimmt immer die `-full.bin` des neuesten Releases, kein Download und keine Adresse nötig. Die anderen Wege unten gehen genauso, z. B. für eine ältere Version.

## Vorbereitung

- **USB-Datenkabel** (reine Ladekabel gehen nicht).
- **Anschluss finden:** Boards mit USB-Seriell-Chip (CH340, CP210x, z. B. ESP32-DevKit, ESP8266, 7″-Display) erscheinen als `COM…` (Windows), `/dev/cu.usbserial-…` / `/dev/cu.wchusbserial…` (Mac) oder `/dev/ttyUSB0` (Linux). Boards mit eingebautem USB (ESP32-C3, ESP32-S3, AtomS3) als `COM…`, `/dev/cu.usbmodem…` bzw. `/dev/ttyACM0`. Fehlt der Anschluss, den Treiber für CH340 bzw. CP210x installieren.
- **Linux:** Der Benutzer braucht Zugriff auf den Anschluss, z. B. `sudo usermod -aG dialout $USER` (danach neu anmelden).
- **Klappt die Verbindung nicht:** Taste **BOOT** gedrückt halten, kurz **RST/EN** drücken, BOOT loslassen – das Board ist dann im Download-Modus. Danach einmal RST drücken, damit die neue Firmware startet.

## Im Browser (Windows, Mac, Linux)

Alle drei brauchen **Chrome oder Edge** (Web Serial), Firefox und Safari gehen nicht. Die Datei bleibt auf dem eigenen Rechner, geflasht wird lokal über USB.

**ESPHome Web** – [web.esphome.io](https://web.esphome.io)

1. *Connect* → Anschluss wählen.
2. *Install* → die `-full.bin` wählen → *Install*. Wird gefragt, ob das Gerät gelöscht werden soll: ja.

**esptool-js von Espressif** – [espressif.github.io/esptool-js](https://espressif.github.io/esptool-js/)

1. Baudrate 921600 (bei Problemen 115200), *Connect* → Anschluss wählen.
2. *Erase Flash*.
3. Bei *Flash Address* `0x0` eintragen, die `-full.bin` wählen, *Program*.

**ESP Launchpad von Espressif** – [espressif.github.io/esp-launchpad](https://espressif.github.io/esp-launchpad/): im Bereich *DIY* eine eigene Datei an Adresse `0x0` schreiben.

**Adafruit WebSerial ESPTool** – [adafruit.github.io/Adafruit_WebSerial_ESPTool](https://adafruit.github.io/Adafruit_WebSerial_ESPTool/): *Connect*, *Erase*, dann die Datei mit Offset `0x0` programmieren.

## Windows: Flash Download Tool

Das **Flash Download Tool** von Espressif (nur Windows, [Anleitung und Download](https://docs.espressif.com/projects/esp-test-tools/en/latest/esp32/production_stage/tools/flash_download_tool.html)):

1. Starten, *ChipType* wählen (ESP32, ESP32-C3, ESP32-S3 oder ESP8266), *WorkMode* Develop, *LoadMode* UART.
2. In der ersten Zeile die `-full.bin` wählen, Adresse `0x0`, Häkchen davor setzen.
3. Unten den COM-Anschluss und die Baudrate (921600) wählen.
4. *ERASE*, danach *START*.

## Mac, Linux und Windows: esptool (Kommandozeile)

`esptool` ist das offizielle Werkzeug von Espressif für alle drei Systeme. Installation in einer eigenen Python-Umgebung:

```bash
# Mac / Linux
python3 -m venv ~/esptool-venv
source ~/esptool-venv/bin/activate
pip install esptool
```

```bat
:: Windows (Eingabeaufforderung)
py -m venv %USERPROFILE%\esptool-venv
%USERPROFILE%\esptool-venv\Scripts\activate
pip install esptool
```

Unter Windows gibt es esptool auch als fertige `.exe` (GitHub-Releases von `espressif/esptool`), dann ohne Python.

Flashen (Anschluss anpassen; `esptool` erkennt den Chip selbst):

```bash
esptool --port /dev/cu.usbmodem1101 erase-flash
esptool --port /dev/cu.usbmodem1101 write-flash 0x0 temp-node-esp32c3-v1.7.0-full.bin
```

Windows z. B. `--port COM5`, Linux z. B. `--port /dev/ttyACM0`. Ältere esptool-Versionen (4.x) schreiben `erase_flash` / `write_flash` mit Unterstrich.

## Danach

- Einrichtungs-Hotspot des Geräts verbinden und WLAN/MQTT eintragen (Pocket-Node: siehe dessen [README](../firmware/pocket/README.md)).
- Pins, Sprache und alle Einstellungen gibt es auf der Webseite des Geräts; selbst kompilieren ist nur für eigene Änderungen am Code nötig ([ARDUINO.md](ARDUINO.md)).
- Alle weiteren Updates über die Webseite mit der normalen `.bin`.
