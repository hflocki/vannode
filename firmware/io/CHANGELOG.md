# Änderungen – io-node

Neueste Version oben. Der Abschnitt einer Version erscheint beim Tag `io-v<version>` automatisch als Text im GitHub-Release.

| Version | Änderungen |
|---|---|
| 1.1.1 | **Eigener Reiter Einstellungen:** Update, Sicherung, Ereignisse, Gerät und *Über VanNode* stehen jetzt in einem eigenen Reiter (wie bei alde und temp), nicht mehr unten im Reiter WiFi. |
| 1.1.0 | **74HC595:** Knopf *Alle Ausgänge als Relais anlegen* im Tab *Hardware* – legt für jeden freien 595-Ausgang ein Relais an (`relais1` … `relais16` bei zwei Chips, schaltet bei LOW), danach nur noch umbenennen und speichern. |
| 1.0.2 | Webseite nur Deutsch, Englisch als eigene Datei `io-node-web-en-v1.0.2.html.gz` im Release. |
| 1.0.1 | **Sprache wählbar:** Auf der Karte *Über VanNode* gibt es jetzt *Sprache dieser Seite* (wie am Gerät, Deutsch, English). Die Wahl gilt in diesem Browser, ohne eigenes Kompilieren; `UI_LANG` in `config_local.h` ist nur noch die Werkseinstellung. Beim Kompilieren prüft `libcheck.cpp` Board-Paket und Bibliotheken. **Erstinstallation ohne Arduino IDE:** Das Release enthält zusätzlich `…-full.bin` (an Adresse 0x0 per USB, mit Webseite), Anleitung mit Web-Flashern, Flash Download Tool und esptool in `docs/FLASHEN.md`. Die Update-Seite lehnt diese Datei ab. |
| 1.0.0 | **Erste Version.** Relais, Eingänge, DS18B20-Temperaturen und Analogwerte auf einem ESP32-C3 Super Mini, alles in der Web-Oberfläche eingerichtet: Relais an GPIOs, an einer 74HC595-Kette (bis 4 Chips) oder an I2C-Expandern (MCP23017 / PCF8574, bis 8 Chips), *schaltet bei LOW / HIGH*, Zustand nach dem Start (aus, an, letzter) und Impuls; Eingänge mit *Umkehren*, Pull-up und Entprellen; DS18B20 an einem Pin mit Suche; Analog mit Zweipunkt-Umrechnung. Pin-Übersicht mit Warnung bei doppelt belegten Pins und Boot-Pins. MQTT `camper/io/<id>`, Befehle `camper/io/cmd/<id>` (`ON`, `OFF`, `TOGGLE`), Home Assistant: Relais als Schalter, Eingänge als Binärsensor. Ersatz-Broker, Englisch (`UI_LANG`) und alle gemeinsamen System-Karten wie bei den anderen Nodes. |
