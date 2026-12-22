---
title: Flashen
---

<a class="back" href="index.html">← Startseite</a>

# Flashen

Board per USB anstecken, Gerät und Board wählen, **Installieren** – fertig. Geflasht wird die `-full.bin` des neuesten Releases, genau die Datei, die GitHub Actions aus dem Quellcode des jeweiligen Tags gebaut hat ([Releases](https://github.com/hflocki/vannode/releases), [Build-Workflow](https://github.com/hflocki/vannode/blob/main/.github/workflows/build.yml)).

<div class="flasher">
  <p>
    <label for="fl-device">Gerät</label><br>
    <select id="fl-device"></select>
  </p>
  <p>
    <label for="fl-board">Board</label><br>
    <select id="fl-board"></select>
  </p>
  <p id="fl-info"></p>
  <esp-web-install-button id="fl-button">
    <button slot="activate">Installieren</button>
    <span slot="unsupported">Dein Browser kann nicht über USB flashen. Bitte <b>Chrome</b> oder <b>Edge</b> am Computer nehmen (nicht Firefox, Safari oder Handy).</span>
    <span slot="not-allowed">Die Seite muss über https geöffnet sein.</span>
  </esp-web-install-button>
  <p id="fl-error" hidden>Die Firmware-Liste konnte nicht geladen werden. Die Dateien gibt es auch unter <a href="https://github.com/hflocki/vannode/releases">Releases</a>, Anleitung unter <a href="#andere-wege">Andere Wege</a>.</p>
</div>

<script type="module" src="https://unpkg.com/esp-web-tools@10/dist/web/install-button.js?module"></script>
<script>
(async () => {
  const devSel = document.getElementById("fl-device");
  const boardSel = document.getElementById("fl-board");
  const info = document.getElementById("fl-info");
  const button = document.getElementById("fl-button");
  let list = [];
  try {
    const r = await fetch("{{ '/flasher/devices.json' | relative_url }}", { cache: "no-store" });
    if (!r.ok) throw new Error(r.status);
    list = await r.json();
  } catch (e) {
    document.getElementById("fl-error").hidden = false;
    button.hidden = true;
    return;
  }
  const base = "{{ '/' | relative_url }}";
  const devices = [...new Map(list.map(e => [e.device, e.label])).entries()];
  devSel.innerHTML = devices.map(([d, l]) => `<option value="${d}">${l}</option>`).join("");
  const fillBoards = () => {
    const boards = list.filter(e => e.device === devSel.value);
    boardSel.innerHTML = boards.map((e, i) => `<option value="${i}">${e.board}</option>`).join("");
    boardSel.onchange = () => pick(boards[boardSel.value]);
    pick(boards[0]);
  };
  const pick = e => {
    button.manifest = base + e.manifest;
    info.textContent = `Version ${e.version} · Datei ${e.device}-node-${e.target}-v${e.version}-full.bin`;
  };
  devSel.onchange = fillBoards;
  fillBoards();
})();
</script>

## Update-Dateien für die SD-Karte

**Experimentell:** Das Lesen der SD-Karte im Display ist noch nicht getestet. Ohne Karte gehen Updates wie gewohnt über GitHub.

Alle neuesten Update-Dateien in einem ZIP, für die SD-Karte des Displays (4″, Display ab 2.39.0): den Ordner `vannode` aus dem ZIP auf eine micro-SD-Karte (FAT32) kopieren und ins Display stecken. Dann gehen Updates über *Einstellungen → Geräte → Updates prüfen* auch ohne Internet. Enthalten sind die Firmware aller Geräte für jedes Board (ohne `-full.bin`), dazu Webseite und Sprachdatei.

<p><a class="btn" id="sd-zip" href="{{ '/flasher/vannode-sd.zip' | relative_url }}" download>ZIP für die SD-Karte herunterladen</a> <span id="sd-info"></span></p>

<script>
(async () => {
  try {
    const r = await fetch("{{ '/flasher/sd.json' | relative_url }}", { cache: "no-store" });
    if (!r.ok) throw new Error(r.status);
    const s = await r.json();
    const v = Object.entries(s.versions).map(([d, x]) => d + " " + x).join(", ");
    document.getElementById("sd-info").textContent = `${s.files} Dateien, ${(s.size / 1048576).toFixed(1)} MB · ${v}`;
  } catch (e) {
    document.getElementById("sd-info").textContent = "(noch nicht erzeugt)";
  }
})();
</script>

## Welche Datei?

Jedes Release enthält je Gerät zwei Dateien:

| Datei | Wofür | Wie |
| --- | --- | --- |
| `<gerät>-node-<board>-v<version>-full.bin` | **Erstinstallation** per USB (leeres oder fremdes Gerät) | an Adresse **0x0** schreiben, vorher den Flash löschen |
| `<gerät>-node-<board>-v<version>.bin` | **Updates** | über die Webseite des Geräts (*Firmware-Update*), nicht per USB an 0x0 |

Die `-full.bin` enthält Bootloader, Partitionstabelle, Firmware und – bei Geräten mit Webseite im Dateisystem – auch die Webseite. Danach startet das Gerät sein Setup-WLAN, weiter mit [Einrichten](einrichten.md).

Die Webseite des Geräts lehnt eine `-full.bin` beim Update ab; umgekehrt bringt eine normale `.bin` an Adresse 0x0 ein leeres Gerät nicht zum Laufen.

## Danach

1. Kurz die Taste **RST** drücken, falls das Gerät nicht von selbst neu startet.
2. Weiter mit [Einrichten](einrichten.md): Setup-WLAN verbinden, WLAN und MQTT eintragen.
3. Spätere Updates laufen über die Webseite des Geräts, nicht mehr über USB ([Betrieb](betrieb.md#update)).

## Klappt es nicht?

- **Kein Anschluss in der Liste:** USB-Datenkabel nehmen (kein reines Ladekabel). Boards mit CH340 oder CP210x brauchen ggf. den passenden Treiber.
- **Verbindung bricht ab:** **BOOT** gedrückt halten, kurz **RST** drücken, BOOT loslassen, dann nochmal *Installieren*.
- **Kein Setup-WLAN nach dem Flashen:** meist wurde die normale `.bin` statt der `-full.bin` genommen, oder die Datei passt nicht zum Chip.

## Andere Wege

Ohne Web-Flasher, z. B. für eine ältere Version: die `-full.bin` aus den [Releases](https://github.com/hflocki/vannode/releases) laden und mit einem dieser Werkzeuge an Adresse `0x0` schreiben.

### Vorbereitung

- **USB-Datenkabel** (reine Ladekabel gehen nicht).
- **Anschluss finden:** Boards mit USB-Seriell-Chip (CH340, CP210x, z. B. ESP32-DevKit, ESP8266, 7″-Display) erscheinen als `COM…` (Windows), `/dev/cu.usbserial-…` / `/dev/cu.wchusbserial…` (Mac) oder `/dev/ttyUSB0` (Linux). Boards mit eingebautem USB (ESP32-C3, ESP32-S3, AtomS3) als `COM…`, `/dev/cu.usbmodem…` bzw. `/dev/ttyACM0`. Fehlt der Anschluss, den Treiber für CH340 bzw. CP210x installieren.
- **Linux:** Der Benutzer braucht Zugriff auf den Anschluss, z. B. `sudo usermod -aG dialout $USER` (danach neu anmelden).
- **Klappt die Verbindung nicht:** Taste **BOOT** gedrückt halten, kurz **RST/EN** drücken, BOOT loslassen – das Board ist dann im Download-Modus. Danach einmal RST drücken, damit die neue Firmware startet.

### Im Browser (Windows, Mac, Linux)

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

### Windows: Flash Download Tool

Das **Flash Download Tool** von Espressif (nur Windows, [Anleitung und Download](https://docs.espressif.com/projects/esp-test-tools/en/latest/esp32/production_stage/tools/flash_download_tool.html)):

1. Starten, *ChipType* wählen (ESP32, ESP32-C3, ESP32-S3 oder ESP8266), *WorkMode* Develop, *LoadMode* UART.
2. In der ersten Zeile die `-full.bin` wählen, Adresse `0x0`, Häkchen davor setzen.
3. Unten den COM-Anschluss und die Baudrate (921600) wählen.
4. *ERASE*, danach *START*.

### Mac, Linux und Windows: esptool (Kommandozeile)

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

## Lieber selbst bauen?

Wer genau wissen will, was auf dem Gerät läuft, kompiliert die Firmware selbst in der Arduino IDE ([Selbst bauen](ARDUINO.md)). Eigene Einstellungen und Passwörter stehen dann schon vor dem ersten Start in `config_local.h` und verlassen den eigenen Rechner nie. Beide Wege führen zur selben Firmware.
