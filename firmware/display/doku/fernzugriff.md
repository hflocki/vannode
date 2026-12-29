# Display-Node: Fernzugriff

← [Display-Node](../README.md) · Display und Nodes von unterwegs erreichen, ohne Portfreigabe.

## Fernzugriff

Von unterwegs geht es über ein Gerät im Camper-Netz, das [Tailscale](https://tailscale.com) als **Subnet-Router** betreibt. Das Handy erreicht darüber das ganze Netz: Display, alle Nodes und den Router, jeweils unter der gewohnten Adresse (z. B. `http://192.168.8.17`). Auf den Nodes selbst läuft dafür nichts.

Du brauchst ein Tailscale-Konto, die Tailscale-App auf dem Handy und eines dieser Geräte im Camper:

| Gerät | Tailscale | Anleitung |
| --- | --- | --- |
| Teltonika RUTX50 und andere RUTX/RUTM | als Paket im Router | [Teltonika RUTX/RUTM](#teltonika-rutxrutm) |
| Teltonika RUT956, RUT955, RUT2xx | zu wenig Speicher | zusätzlich ein [kleiner Rechner](#raspberry-pi-oder-anderer-linux-rechner) |
| GL.iNet mit Firmware 4.2 oder neuer | eingebaut (je nach Modell) | [GL.iNet](#glinet) |
| Raspberry Pi, NanoPi oder anderer Linux-Rechner | installieren | [Linux](#raspberry-pi-oder-anderer-linux-rechner) |

`192.168.8.0/24` steht in den Beispielen für das Camper-Netz. Hat dein Router z. B. die Adresse `192.168.1.1`, ist es `192.168.1.0/24`.

### Teltonika RUTX/RUTM

1. *System → Package Manager → Packages*: nach `Tailscale` suchen und installieren.
2. *Services → VPN → Tailscale* öffnen, als Anmeldung *Use login URL* wählen, einschalten und *Save & Apply*.
3. Es erscheint ein Anmelde-Link (sonst Seite neu laden). Öffnen und mit dem Tailscale-Konto bestätigen.
4. Auf derselben Seite das Camper-Netz `192.168.8.0/24` als Route eintragen, *Save & Apply*.
5. Weiter mit [Route freigeben](#route-freigeben).

### GL.iNet

1. *Applications → Tailscale* öffnen, einschalten und über den Link anmelden.
2. **Allow Remote Access LAN** einschalten (ab Firmware 4.9: *Advertise LAN Subnets*), *Apply*.
3. Weiter mit [Route freigeben](#route-freigeben).

### Raspberry Pi oder anderer Linux-Rechner

Der Rechner hängt am besten per LAN-Kabel am Router und bekommt dort eine feste Adresse.

```
curl -fsSL https://tailscale.com/install.sh | sh
echo 'net.ipv4.ip_forward = 1' | sudo tee -a /etc/sysctl.d/99-tailscale.conf
echo 'net.ipv6.conf.all.forwarding = 1' | sudo tee -a /etc/sysctl.d/99-tailscale.conf
sudo sysctl -p /etc/sysctl.d/99-tailscale.conf
sudo tailscale up --advertise-routes=192.168.8.0/24
```

Den angezeigten Link öffnen und bestätigen, dann weiter mit [Route freigeben](#route-freigeben). Für OpenWrt (z. B. NanoPi) gibt es eine [eigene Anleitung](https://openwrt.org/docs/guide-user/services/vpn/tailscale/start), dort braucht auch die Firewall eine Regel.

### Route freigeben

1. In der [Tailscale-Verwaltung](https://login.tailscale.com/admin/machines) das Gerät öffnen, bei *Subnets* die Route auswählen und speichern.
2. Beim selben Gerät **Disable key expiry** wählen. Läuft der Schlüssel ab, ist das Camper-Netz sonst von unterwegs nicht mehr erreichbar.
3. Testen: am Handy WLAN aus, Tailscale an, die Adresse des Displays öffnen. Handy, Mac und Windows übernehmen die Route von selbst, ein Linux-Rechner erst nach `sudo tailscale set --accept-routes`.

### Hinweise

- Den Nodes im Router feste Adressen geben. Namen wie `display-node.local` gehen über Tailscale nicht.
- Den Login der Weboberflächen anlassen und das Passwort ab Werk ändern.
- Steht die Route in der Verwaltung auf freigegeben, wird aber nicht mehr angeboten, ist meist der Schalter am Router nach einem Neustart oder Update aus.
- Camper-Netz und Heimnetz brauchen verschiedene Adressbereiche. Bieten zwei Geräte dasselbe Netz an, benutzt Tailscale nur eines davon.

## Tailscale auf dem Display (bis 2.51.1)

Bis 2.51.1 konnte das Display selbst ins Tailnet. Das ist seit 2.52.0 entfernt: Der eingebaute Client schrieb bei vollem Einstellungsspeicher mehrmals pro Sekunde in den Flash, das Bild sprang, und erreichbar war nur das Display. Seine Schlüssel und Einstellungen löscht das Display beim ersten Start von selbst. In der Tailscale-Verwaltung kann der Eintrag des Displays danach gelöscht werden. Wer noch 2.51.1 oder älter mit Tailscale nutzt, sollte es bis zum Update ausschalten.
