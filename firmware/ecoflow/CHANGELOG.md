# Änderungen – ecoflow-node

Neueste Version oben. Der Abschnitt einer Version erscheint beim Tag `ecoflow-v<version>` automatisch als Text im GitHub-Release.

| Version | Änderungen |
| --- | --- |
| 0.3.1 | Update-Karte zeigt eine eingespielte Sprachdatei jetzt direkt unter *Installiert* an (z. B. „Sprachdatei: English“), mit Knopf **Sprachdatei entfernen** – bisher nur auf *Über VanNode*. Das Hochladen einer neuen Web-Oberfläche lässt die Sprachdatei absichtlich liegen. |
| 0.3.0 | **Sprachdatei:** Neben der deutschen Web-Oberfläche lässt sich jetzt eine Sprachdatei hochladen (`ecoflow-node-lang-<xx>-v….json.gz` aus dem Release, Karte *Firmware- & Web-Update*, ohne Neustart). Die Seite lädt sie von `/lang.json` und erscheint dann in dieser Sprache; auf der Karte *Über VanNode* lässt sie sich wieder entfernen (`POST /api/lang_clear`). Erste Sprache ist Englisch; die englische Seite `ecoflow-node-web-en-v….html.gz` gibt es vorerst weiterhin. Firmware nötig, weil das Gerät die Datei speichern und ausliefern muss (`langfile.h`). |
| 0.2.1 | Web-Oberfläche: Beim Tippen in E-Mail- und Passwortfeldern (z. B. EcoFlow-Login) springt der Cursor nicht mehr nach einer halben Sekunde aus dem Feld; die Live-Ansicht wartet, bis das Feld verlassen wird. |
| 0.2.0 | Benutzer-ID per Login holen: auf der Live-Seite E-Mail und Passwort des EcoFlow-Kontos eingeben, der Node fragt die Benutzer-ID einmal bei EcoFlow ab und speichert sie. Das Passwort wird nicht gespeichert. README: automatischer und manueller Weg zur Benutzer-ID. |
| 0.1.2 | Gemeinsamer Code (Geräteliste) aktualisiert, ohne Änderung für diesen Node. |
| 0.1.1 | Status-LED: Helligkeit in der Web-Oberfläche einstellbar (*System → Status-LED*, 0 = aus, wirkt sofort); bei 0 bleibt die LED auch beim Start dunkel. Nur mit `STATUS_LED_PIN`. |
| 0.1.0 | **Erste Version, noch ohne Test an einer Powerstation.** EcoFlow Delta 2 Max (auch Delta 2, Delta 3 1500 und Delta 2 Black mit den gemeinsamen Werten) per Bluetooth, ohne Cloud: Ladestand, Ein- und Ausgangsleistung, Restzeit, AC-Eingang und -Ausgang, beide Solar-/XT60-Eingänge, USB, 12 V, Akkuspannung, Temperaturen, Zyklen, Zusatzakkus. Schalten von AC-, USB- und 12-V-Ausgang, Ladegrenzen (Laden bis, Entladen bis), AC-Laden an/aus und AC-Ladeleistung, Energiereserve. Anmeldung mit der Benutzer-ID des EcoFlow-Kontos oder durch lokales Binden. MQTT, Home-Assistant-Discovery und Web-Oberfläche wie beim ble-node, Release für ESP32-S3. Webseite nur Deutsch, Englisch als eigene Datei `ecoflow-node-web-en-v0.1.0.html.gz` im Release. |
