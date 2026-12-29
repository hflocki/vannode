# Bauen und Flashen ohne Arduino IDE (`build.py`)

Baut ein Gerät mit `arduino-cli` – mit genau dem Board, den Bibliotheksversionen und Flags aus der CI (`.github/workflows/build.yml`) – und flasht es per USB oder WLAN. Nur Python-Standardbibliothek; `arduino-cli` muss installiert sein (macOS: `brew install arduino-cli`, Linux: [Installation](https://arduino.github.io/arduino-cli/latest/installation/); auf dem Mac wird auch das `arduino-cli` aus der Arduino IDE 2 gefunden).

```bash
python3 -m venv .venv && source .venv/bin/activate
pip install -r tools/arduino/requirements.txt          # leer, nur der Ordnung halber

python3 tools/arduino/build.py --list                  # Geräte und Ziele
python3 tools/arduino/build.py --setup heater          # einmalig: Board-Paket + Bibliotheken wie die CI
python3 tools/arduino/build.py heater --target esp32   # bauen -> build/heater-esp32/heater-node-esp32-v….bin
python3 tools/arduino/build.py heater --upload         # bauen und per USB flashen (--port /dev/ttyUSB0)
python3 tools/arduino/build.py heater --ota 192.168.8.40               # bauen und per WLAN aufspielen
python3 tools/arduino/build.py tanklevel --ota 192.168.8.41 --web      # dazu die Webseite (data/index.html.gz)
python3 tools/arduino/build.py display --full          # zusätzlich die -full.bin für die Erstinstallation
```

- **Eigene Umgebung:** Standardmäßig arbeitet `arduino-cli` in `~/.cache/vannode-arduino` (Board-Pakete, Bibliotheken, `lv_conf.h` fürs Display). Die Arduino IDE bleibt unberührt. `--ide` nimmt stattdessen deine normale Arduino-Umgebung (mit den Versionen, die dort installiert sind). `--setup` ohne Gerät richtet alles für alle Geräte ein.
- **`--ota`** schickt die Datei an dieselbe Update-Adresse wie die Karte *Firmware-Update* (`/api/update`, bei heater, display und pocket `/update`). Das Gerät prüft sie (falsches Gerät oder Chip wird abgelehnt) und startet neu. Anmeldung mit `--user` / `--password` (Standard `admin` / `admin`). `--no-build` spielt den letzten Bau ohne neues Kompilieren auf.
- **`config_local.h`** im Sketch-Ordner wird mitgebaut, wenn es sie gibt (wie in der Arduino IDE). Ohne sie gelten die Standardwerte aus `config.h`.
- Mehrere Ziele (z. B. heater: `esp32c3`, `esp32`): ohne `--target` wird das erste genommen.
- Ausgaben liegen unter `build/` (nicht im Git).
