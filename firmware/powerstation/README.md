# Powerstation-Node – Powerstation per Bluetooth, ohne Cloud

> **Achtung:** Ohne Gewähr, Nutzung auf eigene Gefahr – siehe [Haftungsausschluss](../../README.md#haftungsausschluss--nutzung-auf-eigene-gefahr). Der Node schaltet Ausgänge und ändert Ladeeinstellungen der Powerstation. Er ersetzt keine Schutzfunktion der Powerstation.

<!-- vannode-doc: device -->

| | |
| --- | --- |
| **Hardware** | ESP32-S3 |
| **Status** | im Test |
| **Basis-Topic** | `camper/powerstation` |
| **Setup-WLAN** | `Powerstation-Node-XXXXXX` (Passwort: [Einrichten](../../docs/einrichten.md#setup-wlan-und-passwörter-ab-werk)) |
| **Mockup** | [Web-Oberfläche ansehen](https://hflocki.github.io/vannode/mockups/powerstation.html) |
| **Versionen** | [CHANGELOG](CHANGELOG.md) |

Ein **ESP32-S3** verbindet sich per Bluetooth mit einer **EcoFlow-Powerstation** und stellt Werte und Schalter über eine Web-Oberfläche und MQTT (mit Home-Assistant-Discovery) bereit, ohne EcoFlow-Cloud und ohne App. Verdrahtet wird nichts, der ESP32-S3 braucht nur Strom (z. B. vom USB-Ausgang der Powerstation) und Bluetooth-Reichweite.

Kern und Web-Oberfläche teilt sich der Node mit dem [ble-node](../ble) und dem [battery-node](../battery) aus [`firmware/_common/ble`](../_common/ble), siehe [Aufbau](#aufbau). Releases: `powerstation-v…`. Weitere Marken (Bluetti, Anker SOLIX, Allpowers) sind möglich, aber noch nicht gebaut.

> **Bis 0.7.0 hieß der Node `ecoflow-node`.** Umstieg: die neue Firmware **einmal über USB oder die Arduino IDE** flashen, ohne „Erase All Flash“ (über die Webseite und das Display geht es wegen der neuen Gerätekennung nicht), danach die Web-Oberfläche hochladen. Topic (`camper/ecoflow` → `camper/powerstation`) und Gerätename ab Werk stellt der Node selbst um, eigene Namen bleiben. Alte Einträge auf dem Broker am Display unter *Nodes* löschen.

## Funktionen

| Modell | Stand |
| --- | --- |
| **Delta 2 Max** (Seriennummer `R351…`, `R354…`) | Ziel dieses Nodes: alle Werte und Schalter unten |
| Delta 2, Delta 3 1500 (`D361…`), Delta 2 Black | gemeinsame Werte, Schalten von AC/USB/12 V und Ladegrenzen; AC-Ladeleistung, AC-Laden und Energiereserve nicht – *ungetestet* |

Andere EcoFlow-Geräte (Delta 3, Delta Pro, River, PowerStream …) sprechen andere Varianten des Protokolls und gehen mit diesem Node nicht. Für den PowerStream gibt es eine eigene Lösung: [Local-MQTT-EcoFlow-PowerStream-BLE-Bridge](https://github.com/Just-Zuul/Local-MQTT-EcoFlow-PowerStream-BLE-Bridge).

### Werte und Schalter

| | Inhalt |
| --- | --- |
| Werte | Ladestand, Eingang und Ausgang gesamt, Restzeit (voll bzw. leer in), AC-Eingang, AC-Ausgang, Solar/XT60 1 und 2, USB (Summe aller USB-A/-C), 12 V, Akkuspannung, Akku- und Wechselrichtertemperatur, beim Delta 2 Max auch Temperatur von Solarregler 1 und 2, 12-V-Ausgang und USB-C und ob der Lüfter läuft, Zyklen, Akkuzustand, Zusatzakkus 1 und 2 |
| Schalter | AC-Ausgang, USB-Ausgänge, 12-V-Ausgang |
| Einstellungen | Laden bis (50–100 %), Entladen bis (0–30 %), Laden über AC an/aus, AC-Ladeleistung (200 W bis zur Höchstleistung des Geräts), Energiereserve an/aus und bis (%) |

In der Web-Oberfläche stehen die Schalter auf der Gerätekarte, die Einstellungen als Schieber darunter. In Home Assistant erscheinen sie als Schalter und Auswahl (Schritte 5 % bzw. 100 W). Die Powerstation schickt ihre Werte etwa jede Sekunde von selbst; MQTT sendet geänderte Werte höchstens alle 5 s (`EF_PUBLISH_MS`), alle anderen alle 30 s.

## Hardware

**ESP32-S3** (z. B. ESP32-S3-DevKitC-1, jede Speichervariante) – die CI baut `powerstation-node-esp32s3-v<version>.bin`. Andere Boards gibt es als Release nicht. Der ESP32-S3 hat genug Speicher für den Schlüsseltausch und den Empfang der großen Datenpakete.

Optional eine RGB-LED als Statusanzeige (`STATUS_LED_PIN` in `config_local.h`, beim DevKitC-1 meist 48): grün = Werte kommen, gelb = Powerstation fehlt, rot blinkend = kein WLAN/MQTT, blau = noch keine Powerstation angelegt. Helligkeit unter *Einstellungen → Status-LED* (0 = aus).

## Einrichten

Allgemein (Setup-WLAN, WLAN, MQTT, Login): [Einrichten](../../docs/einrichten.md). Für dieses Gerät:

1. Unter **Geräte** den Typ *Powerstation: EcoFlow Delta 2 / 2 Max* wählen, **+ Gerät hinzufügen**, MAC über **Suchen** übernehmen (Name `EF-R35…`, markiert als passendes Gerät), danach **Jetzt neu starten**.
2. **Anmeldung** wählen (siehe unten) und speichern.
3. Die **EcoFlow-App schließen** (auch im Hintergrund) oder dort Bluetooth trennen: Die Powerstation erlaubt nur eine Bluetooth-Verbindung. Solange der Node verbunden ist, kommt die App nicht dran – dafür gibt es **Bluetooth für App freigeben** auf der Gerätekarte (endet nach 30 min von selbst).

Der Node verbindet sich erst, wenn er die Seriennummer der Powerstation im Funk gesehen hat (*Suche Powerstation …*). Dann folgen Schlüsseltausch, Anmeldung und die ersten Werte (*Verbunden*).

### Anmeldung: Benutzer-ID oder lokal binden

Die Powerstation nimmt nur Verbindungen an, die mit der Benutzer-ID ihres Besitzers angemeldet sind. Zwei Wege:

- **Benutzer-ID aus dem EcoFlow-Konto** (empfohlen): Die Powerstation ist in der EcoFlow-App eingerichtet und an das Konto gebunden, App und Node funktionieren beide. Die Benutzer-ID ist eine lange Zahl, die die App nirgends anzeigt – siehe [Benutzer-ID finden](#benutzer-id-finden).
- **Lokal binden (ohne Konto)**: Der Node erzeugt eine eigene Kennung (Expertenmodus: *Lokale Kennung*) und meldet die Powerstation beim ersten Verbinden auf sich an, falls sie noch an niemanden gebunden ist. **Danach lehnt die EcoFlow-App die Powerstation unter Umständen ab, bis sie auf Werkseinstellungen zurückgesetzt wird.** Nur wählen, wenn die App nicht gebraucht wird.

Lehnt die Powerstation die Anmeldung dreimal hintereinander ab (*Anmeldung abgelehnt*, Grund unter *Letzter Fehler*), versucht der Node es erst nach einer Änderung der Einstellungen wieder.

### Benutzer-ID finden

**Automatisch (empfohlen):** Auf der Live-Seite des Nodes bei der Powerstation *Benutzer-ID per Login holen* öffnen, E-Mail und Passwort des EcoFlow-Kontos eingeben und *ID holen* drücken. Der Node meldet sich einmal bei EcoFlow an (`api.ecoflow.com`, verschlüsselt, Zertifikat wird geprüft), trägt die Benutzer-ID in die Einstellungen ein und verbindet sich neu. Dafür braucht der Node Internet.

- **Das Passwort wird nicht gespeichert** – weder in den Einstellungen noch in einer Sicherung. Es liegt nur für diese eine Abfrage im Arbeitsspeicher und wird danach gelöscht. Vom Browser zum Node geht es wie alle Einstellungen über das Heimnetz (Web-Login des Nodes).
- E-Mail und Passwort dürfen je höchstens 47 Zeichen lang sein.
- Klappt es nicht, steht der Grund unter dem Feld (z. B. *Login abgelehnt*, *Keine Verbindung zu EcoFlow*).

**Manuell:** Am Rechner (Linux, macOS; unter Windows z. B. in WSL oder Git Bash) im Terminal, `MAIL` und `PASSWORT` ersetzen:

```sh
PW=$(printf '%s' 'PASSWORT' | base64)
curl -s https://api.ecoflow.com/auth/login \
  -H 'Content-Type: application/json' \
  -d "{\"email\":\"MAIL\",\"password\":\"$PW\",\"scene\":\"IOT_APP\",\"userType\":\"ECOFLOW\"}"
```

In der Antwort steht unter `"user"` der Eintrag `"userId":"…"`. Diese Zahl ins Feld *Benutzer-ID (Konto)* eintragen. Danach mit `history -c` (bzw. Terminal schließen) den Befehl mit dem Passwort aus dem Verlauf entfernen.

## MQTT

`camper/powerstation/<geräte-id>/…` (Geräte-ID `ecoflow`, weitere `ecoflow2` …), Befehle `camper/powerstation/cmd/<geräte-id>/<wert>/set`. Alle Werte: [docs/TOPICS.md](../../docs/TOPICS.md#powerstation-camperpowerstation).

## Fehlersuche

### Serieller Monitor

115200 Baud. Befehle: `read` (alle Werte), `scan` (Bluetooth-Geräte in der Nähe), `noauth` (vergessenen Web-Login auf `admin` / `admin` zurücksetzen), `help`. Die Gerätekarte hat eine Karte **Log** mit Download (Schlüsseltausch, Anmeldung, Befehle), der Reiter **Debug** (*Einstellungen → Debug*) zeigt alle Logs auf einmal.

## Selbst bauen

Board-Paket, gemeinsame Bibliotheken, Board-Einstellungen und erstes Flashen: **[docs/ARDUINO.md](../../docs/ARDUINO.md)**. Hier nur, was für dieses Gerät gilt.

| Einstellung | Wert |
| --- | --- |
| Board | ESP32S3 Dev Module, USB CDC On Boot **Enabled**, Partition **Minimal SPIFFS (1.9MB APP with OTA/190KB SPIFFS)** |
| Release-Datei | `powerstation-node-esp32s3-v<version>.bin` |
| Zusätzliche Bibliothek | NimBLE-Arduino 2.5.1 |
| Sketch | `powerstation_node/powerstation_node.ino` |
| Web-Oberfläche | einmalig über das Upload-Formular (`http://<ip>/` → `data/index.html.gz`), danach Updates unter **Einstellungen → Firmware- & Web-Update** |

Eigene Passwörter, WLAN und Broker: `config_local.h.example` nach `config_local.h` kopieren (geht nicht nach GitHub).

Ohne eingetragenes WLAN öffnet der ESP32-S3 das Setup-WLAN `Powerstation-Node-XXXXXX` (Passwort `powerstation1234`), die Seite liegt dann unter `http://192.168.4.1`. Ab Werk heißt der Node `powerstation-node` mit Topic `camper/powerstation`.

## Technik

### Aufbau

| Pfad | Inhalt |
| --- | --- |
| `powerstation_node/config.h` | Schalter `PLUGIN_ECOFLOW`, Gerätename, Topic, Zeiten der Anmeldung, Status-LED |
| `powerstation_node/src/plugins/plugin_ecoflow.cpp` | Plugin: Verbindung, Anmeldung, Werte, Befehle, Home Assistant |
| `powerstation_node/src/plugins/ecoflow_proto.*` | Protokoll ohne Krypto: Rahmen, Pakete, Prüfsummen, Wertestrukturen, Befehle (Host-Test) |
| `powerstation_node/src/plugins/ecoflow_crypto.*` | Schlüsseltausch (ECDH secp160r1) und AES-128-CBC mit mbedTLS |
| `powerstation_node/src/plugins/ecoflow_keydata.h` | feste Schlüsseltabelle für den Sitzungsschlüssel |
| `powerstation_node/src/core/`, `powerstation_node/web/` | Kopie des gemeinsamen BLE-Kerns aus `firmware/_common/ble` – **nicht hier ändern**, sondern dort, dann `python3 tools/common/sync_common.py` und `python3 tools/web/pack_web.py` |
| `tests/` | Host-Test des Protokolls gegen Referenzdaten (`bash tests/run.sh`) |

#### Protokoll in Kürze

- Funk: Herstellerkennung `0xB5B5`, darin Seriennummer (Bytes 1–16) und Verschlüsselungsart (Delta-2-Familie: Typ 7).
- GATT: Schreiben auf `0002`, Benachrichtigungen von `0003` (ersatzweise Nordic UART).
- Schlüsseltausch: öffentliche Schlüssel auf secp160r1 tauschen, gemeinsamer Schlüssel → AES-Schlüssel und IV (MD5), dann Sitzungsschlüssel aus Startwert und fester Tabelle.
- Anmeldung: `35:89` (Status), `35:86` mit MD5(Benutzer-ID + Seriennummer) als Hex-Text; lokal binden mit `35:85` und gleichem Inhalt.
- Werte: feste Strukturen der Module PD (`0x02`), EMS (`0x03`), Wechselrichter (`0x04`), MPPT (`0x05`) und BMS (`20:32`), Paketversion 2.

## Lizenz

GNU GPL Version 3 mit zusätzlichen Bedingungen (Urhebervermerk bleibt erhalten, veränderte Fassungen sind zu kennzeichnen), siehe [LICENSE](LICENSE) und [NOTICE.md](../../NOTICE.md). Name und Logo „VanNode“ sind nicht Teil der Lizenz: [NAME-UND-LOGO.md](../../NAME-UND-LOGO.md). Fremde Teile: Protokoll, Wertestrukturen, Befehle und Schlüsseltabelle nach [rabits/ha-ef-ble](https://github.com/rabits/ha-ef-ble) (Apache-2.0, [LICENSE-Apache-2.0](LICENSE-Apache-2.0)), Schlüsseltausch nach [lollokara/ESP32-Ecoflow-BLE](https://github.com/lollokara/ESP32-Ecoflow-BLE) (GPL-3.0), lokales Binden nach [arselzer/ecoflow-bluetooth](https://github.com/arselzer/ecoflow-bluetooth) (MIT).

Ohne Gewähr, Nutzung auf eigene Gefahr; die Haftung ist ausgeschlossen, soweit gesetzlich zulässig (siehe [NOTICE.md](../../NOTICE.md)). Produkt- und Firmennamen sind Marken ihrer Inhaber, VanNode hat keine Verbindung zu ihnen.
