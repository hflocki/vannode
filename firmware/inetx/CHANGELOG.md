# Änderungen – inetx-node

Neueste Version oben. Der Abschnitt einer Version erscheint beim Tag `inetx-v<version>` automatisch als Text im GitHub-Release.

| Version | Änderungen |
|---|---|
| 0.1.1 | **Wiederverbinden:** Der Node koppelt sich jetzt mit fester Bluetooth-Adresse und gibt dem Panel keinen Identitätsschlüssel mehr. Mit dieser Einstellung verbindet sich ein ähnliches Projekt nach einem Abbruch wieder, ohne dass man das Panel aus- und einschalten muss. Wer schon gekoppelt hat, muss nach dem Update **einmal neu koppeln**: am Panel den alten Eintrag löschen, dann dort „Gerät hinzufügen“ öffnen und hier *Koppeln* drücken. **Hängende Verbindung:** Antwortet das Panel nicht mehr, meldet sich der Node erst bis zu zweimal über die offene Bluetooth-Verbindung neu an und trennt sie nur, wenn das nicht hilft. **Neu:** *Keine Wärmequelle an* (Topic `no_heat_source`), wenn Heizung oder Warmwasser an ist, aber Gas, Diesel und Heizstab aus sind. **Behoben:** Meldet eine Diesel-Combi auch einen Gas-Wert, stand *Gas / Diesel erlaubt* auf „Aus“. An einem echten Panel noch nicht getestet. |
| 0.1.0 | **Erste Version, zum Testen:** Verbindet sich per Bluetooth mit einem Truma-iNet-X-Panel und zeigt die Werte der Heizung (Truma Combi oder Alde). Nur Anzeige, es wird nichts geschaltet. Die Werte kommen unter den gemeinsamen Heizungs-Topics `camper/heater/…`, damit das Display (Heizung: *Truma iNet X*) und Home Assistant sie wie beim heater-node zeigen. Mit Log zum Herunterladen für die Fehlersuche. An einem echten Panel noch nicht getestet. |
