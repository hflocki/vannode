---
title: Von Null zum ersten Gerät
---

<a class="back" href="index.html">← Startseite</a>

# Von Null zum ersten Gerät

## 1. So hängt alles zusammen

- **Gerät (Node):** ein kleiner Mikrocontroller (ESP32 oder ESP8266) mit VanNode-Software. Jedes Gerät hat eine Aufgabe, z. B. Temperaturen messen.
- **WLAN:** kommt von deinem Router im Camper.
- **MQTT-Broker:** die „Poststelle“. Geräte schicken ihre Werte dorthin, Displays holen sie dort ab. Manche Router bringen einen mit (z. B. Teltonika RUT956).

Du brauchst **nicht alle Geräte**. Fang mit einem an. Jedes hat eine eigene Webseite und funktioniert auch ohne Display.

## 2. Was du brauchst

Als erstes Projekt eignet sich der **Temperatur-Node**:

- ESP32-C3-Board (oder Wemos D1 mini / NodeMCU)
- Temperatursensor DS18B20
- Widerstand 4,7 kΩ
- USB-**Datenkabel** (reine Ladekabel gehen nicht)
- Computer mit Chrome oder Edge
- WLAN, für die Werteübertragung zusätzlich ein MQTT-Broker

Andere Geräte: [Übersicht mit Hardware](../README.md#geräte).

## 3. Anschließen

| Sensor | Board |
| --- | --- |
| DATA | GPIO4 (beim D1 mini: D2) |
| VDD | 3,3 V |
| GND | GND |

Der 4,7-kΩ-Widerstand kommt zwischen DATA und 3,3 V.

## 4. Software herunterladen

Unter [Releases](https://github.com/hflocki/vannode/releases) beim Temperatur-Node die Datei nehmen, die **zu deinem Chip passt** und auf **`-full.bin`** endet, z. B. `temp-node-esp32c3-v…-full.bin`.

## 5. Auf das Board spielen

1. Board per USB an den Computer stecken.
2. Den [Web-Flasher](flasher.md) in Chrome oder Edge öffnen.
3. Gerät *Temperatur* und dein Board wählen, **Installieren** anklicken, Anschluss wählen, Löschen bestätigen.
4. Kurz die Taste **RST** drücken.

Den Download aus Schritt 4 brauchst du dafür nicht – der Web-Flasher holt die Datei selbst. Ohne Web-Flasher geht es auch mit [web.esphome.io](https://web.esphome.io): **Connect**, **Install**, die `-full.bin` wählen.

Verbindet es nicht: **BOOT** gedrückt halten, kurz **RST** drücken, BOOT loslassen. Mehr Wege und Hilfe: [Flashen](flasher.md#andere-wege).

## 6. Einrichten

1. Am Handy das WLAN `Temp-Node-XXXXXX` wählen, Passwort `camptemp1234`.
2. Öffnet sich keine Seite, `http://192.168.4.1` eingeben.
3. Anmelden mit `admin` / `admin`.
4. Dein WLAN eintragen, dann die Adresse deines MQTT-Brokers, speichern.
5. **Passwörter ändern** – die Werkspasswörter sind öffentlich ([Einrichten](einrichten.md#passwörter-ändern)).

## 7. Prüfen

Handy wieder ins normale WLAN, dann `http://temp-node.local` öffnen. Siehst du eine Temperatur, ist alles fertig.

Weitere Einstellungen: [Temp-Node im Detail](../firmware/temp/README.md).

**Weiter:** [Betrieb](betrieb.md) – Updates, Sicherung und was alle Geräte gemeinsam haben.
