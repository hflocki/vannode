---
title: Häufige Fragen
---

<a class="back" href="index.html">← Startseite</a>

# Häufige Fragen

### Brauche ich Home Assistant?
Nein. Er kann mitlesen, muss aber nicht laufen.

### Muss ich programmieren oder die Arduino IDE installieren?
Nein. Du spielst eine fertige `-full.bin` über den Browser auf.

### Welche Datei ist die richtige?
Beim ersten Mal `-full.bin`, für spätere Updates die normale `.bin` über die Webseite des Geräts. Der Chip im Dateinamen muss zu deinem Board passen.

### Nach dem Flashen erscheint kein WLAN
Meist wurde die normale `.bin` statt der `-full.bin` genommen oder die Datei passt nicht zum Chip.

### Das Board wird am Computer nicht erkannt
Anderes USB-Kabel probieren. Bei Boards mit CH340 oder CP210x den Treiber installieren.

### Firefox oder Safari gehen nicht
Flashen im Browser braucht Chrome oder Edge.

### Ich habe das Passwort vergessen
Über USB im seriellen Monitor `noauth` senden, dann gilt wieder `admin` / `admin`. Ausnahmen: [Login vergessen](einrichten.md#login-vergessen).

### Ich möchte mithelfen oder die Doku verbessern
Gern! Wie die Doku aufgebaut ist und welche Regeln für Geräte-READMEs gelten, steht im [Doku-Standard](https://github.com/hflocki/vannode/blob/main/docs/DOKU-STANDARD.md). Fehler und Ideen am besten als [Issue](https://github.com/hflocki/vannode/issues).

### Meine Frage fehlt
Stell sie in der [Telegram-Gruppe](https://t.me/+8d_u9IbIokQ1NjFi). Fehler und Wünsche bitte als [Issue auf GitHub](https://github.com/hflocki/vannode/issues).
