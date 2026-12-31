---
title: Start
---
<section class="hero">
<div>
<h1>Elektronik für den Camper, die zusammenspielt</h1>
<p class="lead">Tanks, Temperaturen, Batterien, Heizung, Dachlüfter und Displays – alles läuft lokal über MQTT. Ohne Cloud, ohne Konto, und Home Assistant ist eine Option, keine Voraussetzung.</p>
<div class="btns">
<a class="btn primary" href="start.html">Los geht’s</a>
<a class="btn" href="mockups/index.html">Weboberflächen ausprobieren</a>
</div>
</div>
<img src="bilder/startseite.png" alt="Web-Oberfläche des Displays: Startseite mit Tanks, Klima und Temperaturen">
</section>

<div class="points">
<div class="point"><b>Jeder Node für sich</b><span>Eigene Webseite zum Einstellen und Anschauen, auch ohne Display und ohne Server.</span></div>
<div class="point"><b>MQTT verbindet alles</b><span>Der Broker läuft oft schon auf dem Router – sonst übernimmt das Display. Displays lesen direkt von dort.</span></div>
<div class="point"><b>Updates im Browser</b><span>Mit Prüfung der Datei und Rückfall auf die alte Firmware, wenn etwas schiefgeht.</span></div>
<div class="point"><b>Offen und frei</b><span>Arduino-Firmware unter GPL-3.0, fertige Dateien zum Flashen bei jedem Release.</span></div>
</div>

> VanNode ist ein Hobbyprojekt ohne Gewähr und keine Sicherheitseinrichtung. Lies vor dem Nachbau den [Haftungsausschluss](https://github.com/hflocki/vannode#haftungsausschluss--nutzung-auf-eigene-gefahr).

<p class="system"><img src="bilder/vannode-camper.svg" alt="VanNode im Camper: das Display in der Mitte, die Nodes drumherum, alle über MQTT verbunden. Du brauchst nicht alle – jeder funktioniert auch allein."></p>

## Nodes

<!-- devices:start -->
### Displays

<div class="nodes screens">
<div class="node"><img src="bilder/geraete/display-panel.png" alt="" loading="lazy"><h3>Display-Node</h3><div class="hw">Guition ESP32-4848S040 (4″) oder ESP32-8048S070C (7″)</div><p>4″- oder 7″-Wandpanel und Webseite</p><div class="links"><span class="st st-1">im Test</span><a href="geraete/display.html">Doku</a><a href="mockups/display.html">Mockup</a></div></div>
<div class="node"><img src="bilder/geraete/pocket-panel.png" alt="" loading="lazy"><h3>Pocket-Node</h3><div class="hw">M5Stack Core2</div><p>kleines mobiles Display (M5Stack Core2)</p><div class="links"><span class="st st-0">stabil</span><a href="geraete/pocket.html">Doku</a><a href="mockups/pocket.html">Mockup</a></div></div>
</div>

### Sensoren und Steuerung

<div class="nodes">
<div class="node"><img src="bilder/geraete/tanklevel.png" alt="" loading="lazy"><h3>Tanklevel-Node</h3><div class="hw">ESP32-C3 Super Mini (oder klassischer ESP32)</div><p>Frischwasser, Grauwasser und Gas</p><div class="links"><span class="st st-0">stabil</span><a href="geraete/tanklevel.html">Doku</a><a href="mockups/tanklevel.html">Mockup</a></div></div>
<div class="node"><img src="bilder/geraete/temp.png" alt="" loading="lazy"><h3>Temp-Node</h3><div class="hw">ESP32-C3 Super Mini + DS18B20</div><p>bis zu 8 Temperaturfühler mit Alarm-Grenzwerten</p><div class="links"><span class="st st-0">stabil</span><a href="geraete/temp.html">Doku</a><a href="mockups/temp.html">Mockup</a></div></div>
<div class="node"><img src="bilder/geraete/maxxfan.png" alt="" loading="lazy"><h3>MaxxFan-Node</h3><div class="hw">ESP32-C3 + VanTurtle-Board</div><p>Dachlüfter über das VanTurtle-Board</p><div class="links"><span class="st st-0">stabil</span><a href="geraete/maxxfan.html">Doku</a><a href="mockups/maxxfan.html">Mockup</a></div></div>
<div class="node"><img src="bilder/geraete/level.png" alt="" loading="lazy"><h3>Level-Node</h3><div class="hw">ESP32 (S3, C3 oder klassisch) + BNO085 oder MPU-6050</div><p>Neigung und Keilhöhe für jedes Rad</p><div class="links"><span class="st st-0">stabil</span><a href="geraete/level.html">Doku</a><a href="mockups/level.html">Mockup</a></div></div>
<div class="node"><img src="bilder/geraete/io.png" alt="" loading="lazy"><h3>IO-Node</h3><div class="hw">ESP32-C3 Super Mini</div><p>Relais, Eingänge und Messwerte frei belegt</p><div class="links"><span class="st st-1">im Test</span><a href="geraete/io.html">Doku</a><a href="mockups/io.html">Mockup</a></div></div>
<div class="node"><img src="bilder/geraete/ble.png" alt="" loading="lazy"><h3>BLE-Node</h3><div class="hw">ESP32-S3 (empfohlen) oder ESP32-C3</div><p>Bluetooth-Geräte im Camper als Plugins</p><div class="links"><span class="st st-1">im Test</span><a href="geraete/ble.html">Doku</a><a href="mockups/ble.html">Mockup</a></div></div>
<div class="node"><img src="bilder/geraete/battery.png" alt="" loading="lazy"><h3>Battery-Node</h3><div class="hw">M5Stack AtomS3 Lite, ESP32, ESP32-C3 oder ESP32-S3</div><p>Batterien per Bluetooth</p><div class="links"><span class="st st-1">im Test</span><a href="geraete/battery.html">Doku</a><a href="mockups/battery.html">Mockup</a></div></div>
<div class="node"><img src="bilder/geraete/powerstation.png" alt="" loading="lazy"><h3>Powerstation-Node</h3><div class="hw">ESP32-S3</div><p>Powerstation per Bluetooth, ohne Cloud</p><div class="links"><span class="st st-1">im Test</span><a href="geraete/powerstation.html">Doku</a><a href="mockups/powerstation.html">Mockup</a></div></div>
<div class="node"><img src="bilder/geraete/heater.png" alt="" loading="lazy"><h3>Heater-Node</h3><div class="hw">ESP32 (DevKit, S3 oder C3) + LIN-Transceiver</div><p>Truma-Heizung und -Klimaanlage am LIN-Bus</p><div class="links"><span class="st st-1">im Test</span><a href="geraete/heater.html">Doku</a><a href="mockups/heater.html">Mockup</a></div></div>
<div class="node"><img src="bilder/geraete/alde.png" alt="" loading="lazy"><h3>Alde-Node</h3><div class="hw">ESP32 (DevKit, S3 oder C3) + LIN-Transceiver</div><p>Alde-Heizung auslesen und steuern</p><div class="links"><span class="st st-2">experimentell</span><a href="geraete/alde.html">Doku</a><a href="mockups/alde.html">Mockup</a></div></div>
<div class="node"><img src="bilder/geraete/inetx.png" alt="" loading="lazy"><h3>iNetX-Node</h3><div class="hw">ESP32 (DevKit oder S3), keine Verkabelung</div><p>Heizung am Truma-iNet-X-Panel per Bluetooth anzeigen</p><div class="links"><span class="st st-2">experimentell</span><a href="geraete/inetx.html">Doku</a><a href="mockups/inetx.html">Mockup</a></div></div>
<div class="node"><img src="bilder/geraete/can.png" alt="" loading="lazy"><h3>CAN-Node</h3><div class="hw">ESP32-C3 Super Mini, ESP32-S3 oder ESP32 DevKit + CAN-Modul SN65HVD230 (3,3 V)</div><p>Fahrzeugdaten vom Karosserie-CAN-Bus mitlesen</p><div class="links"><span class="st st-2">experimentell</span><a href="geraete/can.html">Doku</a><a href="mockups/can.html">Mockup</a></div></div>
<div class="node"><h3>OMG-Node</h3><div class="hw">ESP32 DevKit oder ESP32-C3</div><p>Bluetooth-Thermometer über OpenMQTTGateway</p><div class="links"><span class="st st-2">experimentell</span><a href="geraete/omg.html">Doku</a></div></div>
</div>
<!-- devices:end -->

## Weiter

- [**Von Null zum ersten Node**](start.md) – Schritt für Schritt, ohne Vorwissen
- [**Alle Nodes**](../README.md#nodes) – Übersicht mit Hardware und Status
- [**Weboberflächen ausprobieren**](mockups/index.html) – klickbare Mockups aller Nodes, mit Beispieldaten
- [**Telegram-Gruppe**](https://t.me/+8d_u9IbIokQ1NjFi) – Fragen, Hilfe und Austausch
- [Flashen](flasher.md) · [Einrichten](einrichten.md) · [Betrieb](betrieb.md) · [Selbst bauen](ARDUINO.md) · [MQTT-Topics](TOPICS.md) · [Häufige Fragen](fragen.md)
