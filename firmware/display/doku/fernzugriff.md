# Display-Node: Fernzugriff mit Tailscale

← [Display-Node](../README.md) · Das Display von unterwegs erreichen, ohne Portfreigabe.

## Fernzugriff mit Tailscale

Das Display kann selbst in dein [Tailscale](https://tailscale.com)-Netz (Tailnet): Webseite, Live-Werte und ein eingeschalteter eigener Broker sind dann von unterwegs unter seiner 100.x-Adresse erreichbar – ohne Portfreigabe am Router und ohne zusätzlichen Rechner im Camper. Grundlage ist [microlink](https://github.com/CamM2325/microlink) (MIT), ein unabhängiger, Tailscale-kompatibler Client für den ESP32. Er stammt nicht von Tailscale Inc. und kann nur einen Teil dessen, was der offizielle Client kann.

- **Einschalten:** *Einstellungen → Verbindung → Tailscale*, Haken setzen, speichern. Ab Werk aus; jede Änderung in dieser Karte startet das Display neu.
- **Anmelden per Link (ohne Auth-Key):** Nach dem Neustart steht in der Karte *Anmelde-Link öffnen*. Link öffnen und mit dem Tailscale-Konto bestätigen, das Display verbindet sich von selbst. Danach in der Tailscale-Verwaltung beim Display **Disable key expiry** wählen: Läuft der Schlüssel ab, kann sich das Display nicht selbst erneuern und muss neu angemeldet werden.
- **Anmelden mit Auth-Key:** In der Tailscale-Verwaltung einen Auth-Key erzeugen und im Feld *Auth-Key* eintragen. Der Key liegt nur im Display (NVS), nicht im Repo und nicht in der Sicherungsdatei.
- **Gerätename im Tailnet:** leer = Hostname (`display-node`). Mit MagicDNS ist das Display dann auch unter `http://display-node/` erreichbar.
- **Stand:** Die Karte zeigt Zustand, 100.x-Adresse, Anzahl Geräte im Tailnet und den freien internen RAM. Die Systemseite zeigt die Tailscale-Adresse (Display: unter dem QR-Code, Webseite: Zeile *IP*), *Ereignisse* die Anmeldung und Verbindungswechsel.
- **Abmelden** (Knopf in der Karte) löscht die Schlüssel des Displays und startet neu, danach neu anmelden. *Werkseinstellungen* löschen sie ebenfalls.
- **Nur das Display** ist im Tailnet, nicht die anderen Geräte (kein Subnet-Router). Wer alle Geräte von unterwegs erreichen will, braucht weiterhin einen Subnet-Router im Camper-Netz.
- **Tailnet Lock:** Ist er im Tailnet eingeschaltet, muss das Display von einem Signier-Knoten signiert werden. Bis es verbunden ist, zeigt die Karte dafür den fertigen Befehl `tailscale lock sign nodekey:…`. Vorab signierte Auth-Keys gehen nicht, die kann microlink nicht auswerten. Ungetestet.
- Die Zugriffsregeln (ACL) des Tailnets gelten auch für das Display. Der Web-Login des Displays gilt zusätzlich, außer bei *Login: Nur im WLAN* (dann über Tailscale ohne Login) oder *Aus*.
- Relais (DERP): bevorzugt Frankfurt. Sobald eine direkte Verbindung klappt, läuft der Verkehr direkt.
- **Speicher:** microlink braucht internen RAM für seine Tasks und die verschlüsselte Verbindung zum Relais. Unter 60 kB freiem internem RAM startet es nicht (Hinweis in der Karte und unter *Ereignisse*). Wird der RAM mit Tailscale knapp, können Wetterabfragen und Pushover fehlschlagen (siehe [Hinweise](../README.md#hinweise)) – dann den eigenen Broker oder Tailscale wieder abschalten.
- **RAM messen:** Die Karte zeigt neben dem freien internen RAM den größten freien Block (Wetter und Pushover brauchen rund 40–50 kB am Stück) und für jede microlink-Task die **Stack-Reserve** (nie benutzter Teil / Größe). Mit diesen Werten lassen sich die Stacks in `src/microlink/ml_arduino_config.h` verkleinern.
- Ohne Tailscale bauen: `#define WITH_TAILSCALE 0` in `config_local.h` (kleinere Firmware, die Karte meldet dann „Nicht in dieser Firmware“).
