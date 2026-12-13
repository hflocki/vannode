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
<img src="bilder/7zoll-home.png" alt="Startseite auf dem 7-Zoll-Display">
</section>

<div class="points">
<div class="point"><b>Jedes Gerät für sich</b><span>Eigene Webseite zum Einstellen und Anschauen, auch ohne Display und ohne Server.</span></div>
<div class="point"><b>MQTT verbindet alles</b><span>Der Broker läuft oft schon auf dem Router. Displays lesen direkt von dort.</span></div>
<div class="point"><b>Updates im Browser</b><span>Mit Prüfung der Datei und Rückfall auf die alte Firmware, wenn etwas schiefgeht.</span></div>
<div class="point"><b>Offen und frei</b><span>Arduino-Firmware unter GPL-3.0, fertige Dateien zum Flashen bei jedem Release.</span></div>
</div>

> VanNode ist ein Hobbyprojekt ohne Gewähr und keine Sicherheitseinrichtung. Lies vor dem Nachbau den [Haftungsausschluss](https://github.com/hflocki/vannode#haftungsausschluss--nutzung-auf-eigene-gefahr).

## Geräte

Du brauchst nicht alle. Fang mit einem an – jedes funktioniert allein.

<div class="nodes">
<div class="node"><h3>tanklevel</h3><div class="hw">ESP32-C3</div><p>Frischwasser, Grauwasser und Gasflasche.</p><div class="links"><a href="https://github.com/hflocki/vannode/tree/main/firmware/tanklevel">Doku</a><a href="mockups/tanklevel.html">Mockup</a></div></div>
<div class="node"><h3>temp</h3><div class="hw">ESP8266 / ESP32-C3</div><p>Bis zu 8 Temperatursensoren (DS18B20) mit Alarm-Grenzwerten, z. B. für den Kühlschrank.</p><div class="links"><a href="https://github.com/hflocki/vannode/tree/main/firmware/temp">Doku</a><a href="mockups/temp.html">Mockup</a></div></div>
<div class="node"><h3>io</h3><div class="hw">ESP32-C3</div><p>Relais, Eingänge und Messwerte, komplett in der Weboberfläche eingerichtet.</p><div class="links"><a href="https://github.com/hflocki/vannode/tree/main/firmware/io">Doku</a><a href="mockups/io.html">Mockup</a></div></div>
<div class="node"><h3>ble</h3><div class="hw">ESP32-C3 / ESP32-S3</div><p>Bluetooth-Geräte als Plugins: Dachhaube, Wasserpumpe, Kühlschrank, Tank- und Reifendrucksensoren, Thermometer.</p><div class="links"><a href="https://github.com/hflocki/vannode/tree/main/firmware/ble">Doku</a><a href="mockups/ble.html">Mockup</a></div></div>
<div class="node"><h3>battery</h3><div class="hw">M5Stack AtomS3 Lite</div><p>Batterien per Bluetooth: Daly, JBD, JK, LiTime, Victron und weitere.</p><div class="links"><a href="https://github.com/hflocki/vannode/tree/main/firmware/battery">Doku</a><a href="mockups/battery.html">Mockup</a></div></div>
<div class="node"><h3>ecoflow</h3><div class="hw">ESP32-S3</div><p>EcoFlow-Powerstation Delta 2 Max per Bluetooth, ohne Cloud. In Entwicklung.</p><div class="links"><a href="https://github.com/hflocki/vannode/tree/main/firmware/ecoflow">Doku</a><a href="mockups/ecoflow.html">Mockup</a></div></div>
<div class="node"><h3>heater</h3><div class="hw">ESP32 + LIN-Transceiver</div><p>Truma Combi / Vario Heat anzeigen und steuern.</p><div class="links"><a href="https://github.com/hflocki/vannode/tree/main/firmware/heater">Doku</a><a href="mockups/heater.html">Mockup</a></div></div>
<div class="node"><h3>alde</h3><div class="hw">ESP32 + LIN-Transceiver</div><p>Alde Compact 3020 HE auslesen und optional steuern. In Entwicklung.</p><div class="links"><a href="https://github.com/hflocki/vannode/tree/main/firmware/alde">Doku</a><a href="mockups/alde.html">Mockup</a></div></div>
<div class="node"><h3>maxxfan</h3><div class="hw">ESP32-C3 + VanTurtle</div><p>MaxxFan-Dachlüfter schalten.</p><div class="links"><a href="https://github.com/hflocki/vannode/tree/main/firmware/maxxfan">Doku</a><a href="mockups/maxxfan.html">Mockup</a></div></div>
<div class="node"><h3>level</h3><div class="hw">ESP32 + BNO085 oder MPU-6050</div><p>Neigung längs und quer, Keilhöhe für jedes Rad.</p><div class="links"><a href="https://github.com/hflocki/vannode/tree/main/firmware/level">Doku</a><a href="mockups/level.html">Mockup</a></div></div>
<div class="node"><h3>omg</h3><div class="hw">ESP32 / ESP32-C3</div><p>Bluetooth-Thermometer (Govee, Ruuvi, Xiaomi …) über OpenMQTTGateway.</p><div class="links"><a href="https://github.com/hflocki/vannode/tree/main/firmware/omg">Doku</a></div></div>
<div class="node"><h3>display</h3><div class="hw">Guition 4″ oder 7″</div><p>Wandpanel und gleiche Webseite fürs Handy: zeigt und steuert alles, mit Wetter, Warnungen und Pushover.</p><div class="links"><a href="https://github.com/hflocki/vannode/tree/main/firmware/display">Doku</a><a href="mockups/display.html">Mockup</a></div></div>
<div class="node"><h3>pocket</h3><div class="hw">M5Stack Core2</div><p>Kleines mobiles Akku-Display mit Magnet, z. B. beim Wasserfüllen.</p><div class="links"><a href="https://github.com/hflocki/vannode/tree/main/firmware/pocket">Doku</a><a href="mockups/pocket.html">Mockup</a></div></div>
</div>

## So sieht es aus

<div class="shots">
<figure><img src="bilder/7zoll-heizung.png" alt="Heizung am 7-Zoll-Display"><figcaption>Heizung</figcaption></figure>
<figure><img src="bilder/7zoll-dachhaube.png" alt="Dachhaube am 7-Zoll-Display"><figcaption>Dachhaube</figcaption></figure>
<figure><img src="bilder/7zoll-batterie.png" alt="Batterie am 7-Zoll-Display"><figcaption>Batterie</figcaption></figure>
</div>

## Weiter

- [**Von Null zum ersten Gerät**](start.html) – Schritt für Schritt, ohne Vorwissen
- [**Häufige Fragen**](fragen.html)
- [Alle MQTT-Topics](https://github.com/hflocki/vannode/blob/main/docs/TOPICS.md) · [Flashen im Detail](https://github.com/hflocki/vannode/blob/main/docs/FLASHEN.md) · [Arduino IDE einrichten](https://github.com/hflocki/vannode/blob/main/docs/ARDUINO.md)
