---
title: Firmware im Browser flashen
---

<a class="back" href="index.html">← Startseite</a>

# Firmware im Browser flashen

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
  <p id="fl-error" hidden>Die Firmware-Liste konnte nicht geladen werden. Die Dateien gibt es auch unter <a href="https://github.com/hflocki/vannode/releases">Releases</a>, Anleitung in <a href="https://github.com/hflocki/vannode/blob/main/docs/FLASHEN.md">Flashen im Detail</a>.</p>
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

## Danach

1. Kurz die Taste **RST** drücken, falls das Gerät nicht von selbst neu startet.
2. Am Handy das WLAN `<Gerät>-Node-XXXXXX` wählen (Passwörter ab Werk in der [README](https://github.com/hflocki/vannode#setup-wlan-und-passwörter-ab-werk)), `http://192.168.4.1` öffnen, WLAN und MQTT eintragen. Login ab Werk `admin` / `admin`.
3. Spätere Updates laufen über die Webseite des Geräts (*Firmware-Update*), nicht mehr über USB.

## Klappt es nicht?

- **Kein Anschluss in der Liste:** USB-Datenkabel nehmen (kein reines Ladekabel). Boards mit CH340 oder CP210x brauchen ggf. den passenden Treiber.
- **Verbindung bricht ab:** **BOOT** gedrückt halten, kurz **RST** drücken, BOOT loslassen, dann nochmal *Installieren*.
- Andere Wege (esptool, Flash Download Tool, selbst kompilieren): [Flashen im Detail](https://github.com/hflocki/vannode/blob/main/docs/FLASHEN.md).

## Woher kommt das Flash-Werkzeug?

Der Knopf *Installieren* und das eigentliche Flashen stammen aus [ESP Web Tools](https://github.com/esphome/esp-web-tools) (ESPHome) und [esptool-js](https://github.com/espressif/esptool-js) (Espressif), beide Apache-2.0. Sie werden beim Öffnen dieser Seite im Browser geladen; die Firmware-Dateien kommen von dieser Seite selbst. Details in [NOTICE.md](https://github.com/hflocki/vannode/blob/main/NOTICE.md).

## Lieber selbst bauen?

Wer genau wissen will, was auf dem Gerät läuft, kompiliert die Firmware selbst in der Arduino IDE ([Einrichtung](https://github.com/hflocki/vannode/blob/main/docs/ARDUINO.md)). Eigene Einstellungen und Passwörter stehen dann schon vor dem ersten Start in `config_local.h` und verlassen den eigenen Rechner nie. Beide Wege führen zur selben Firmware.
