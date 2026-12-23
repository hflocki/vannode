# Display-Node: Sichern und Verlauf

← [Display-Node](../README.md) · Was das Display beim Sichern zusätzlich mitnimmt, Besonderheiten beim Update und der Verlauf für die Kurven.

## Sichern, Update, Verlauf

**Einstellungen sichern:** *Einstellungen → 🔧 System → Update & Sicherung → Sichern* lädt eine JSON-Datei mit allen Einstellungen, Seiten und Kacheln, Automationen und Sensoren herunter (Karten wie auf allen VanNode-Geräten, gemeinsamer Baustein `vannode-system.js` / `vannode-backup.js`). Ältere Sicherungsdateien des Displays lassen sich weiter einspielen. Passwörter und Tokens (WLAN, MQTT, Web, Setup-WLAN, Pushover) sind nicht enthalten. *Einspielen* (erst nach der Dateiwahl aktiv) übernimmt die Datei; vorhandene Passwörter bleiben. WLAN, feste IP und Gerätename werden nur übernommen, wenn der Haken dafür gesetzt ist, damit ein zweites Display nicht dieselbe Adresse bekommt.

**Firmware-Update:** *🔧 System → Update & Sicherung → Firmware-Update*, Datei wählen, *Hochladen*. Neustart und Werkseinstellungen stehen in der Karte *Gerät* darunter. Die Webseite zeigt einen Fortschrittsbalken, das Display einen eigenen Update-Bildschirm mit Prozentanzeige. Während in den Flash geschrieben wird, kann das Bild flackern oder kurz verrutschen: Der Bildspeicher liegt im PSRAM, und der ist beim Schreiben in den Flash kurz blockiert. Das ist harmlos und nach dem Neustart vorbei.

**Prüfung, Ereignisse und Rückfall** wie bei allen Geräten: [Betrieb](../../../docs/betrieb.md#update). Die Ereignisse stehen auf der Webseite unter *Einstellungen → Nodes → Ereignisse*.

**Verlauf:** Alle 5 Minuten merkt sich das Display jeden Temperatursensor und jede Batterie (Ladestand, beim BM2 die Spannung), 24 Stunden lang. Die Seiten *Temperatur* und *Batterie* der Webseite zeigen daraus Kurven. Der Verlauf liegt nur im Arbeitsspeicher: Nach einem Neustart oder Stromausfall beginnt er neu. Schrittweite und Länge: `HISTORY_STEP_S`, `HISTORY_POINTS` in `config.h`.
