// SPDX-License-Identifier: GPL-3.0-only AND Apache-2.0
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// Portions from rabits/ha-ef-ble (Apache-2.0) - see firmware/powerstation/LICENSE-Apache-2.0,
// and from lollokara/ESP32-Ecoflow-BLE (GPL-3.0).
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Plugin "ecoflow": EcoFlow power station of the Delta 2 family (made for the Delta 2 Max)
// over Bluetooth, without cloud.
//
// Connection: encrypted session (ECDH secp160r1, AES-128-CBC), then login with
// MD5(user id + serial number). The user id is either the one of the EcoFlow account or a
// local id: with "Lokal binden" the node binds the power station to that id once
// (35:85) - afterwards the EcoFlow app may refuse the device until it is reset.
// Values arrive by themselves about once per second; commands switch AC / USB / 12 V,
// set the charge limits, the AC charging power and the energy backup.
//
// Topics: <prefix>/<id>/soc, input_w, output_w, ... and <prefix>/cmd/<id>/<key>/set
// (docs/TOPICS.md).

#include "../core/plugin.h"
#include "../core/devlog.h"

#if PLUGIN_ECOFLOW

#include <NimBLEDevice.h>
#include "../core/ble_link.h"
#include "../core/settings.h"
#include "ecoflow_proto.h"
#include "ecoflow_crypto.h"
#include "esp_random.h"
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <ArduinoJson.h>
#include "mbedtls/base64.h"

// Root certificates that come with the ESP32 core (Mozilla bundle), used to verify api.ecoflow.com
extern const uint8_t x509_crt_bundle_start[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t x509_crt_bundle_end[]   asm("_binary_x509_crt_bundle_end");

#define EF_COMPANY 0xB5B5

struct EfCfg {
    char mac[18];
    uint8_t auth;        // 0 = user id of the account, 1 = local binding
    char userId[24];
    char bindId[20];     // local id, created at the first binding
};

static const Field EF_FIELDS[] = {
    FLD_MAC(EfCfg, mac, "mac", "Powerstation-MAC", "Über \"Suchen\" aus der Liste wählen (Name \"EF-R35…\")"),
    FLD_SELECT(EfCfg, auth, "auth", "Anmeldung", "Benutzer-ID aus dem EcoFlow-Konto|Lokal binden (ohne Konto)",
               "Lokal binden: der Node meldet die Powerstation einmalig auf sich an. Danach lehnt die EcoFlow-App "
               "sie unter Umständen ab, bis die Powerstation zurückgesetzt wird. Mit der Konto-ID bleibt die App nutzbar."),
    FLD_TEXT(EfCfg, userId, "user_id", "Benutzer-ID (Konto)",
             "Nur bei \"Benutzer-ID aus dem EcoFlow-Konto\": die Zahl aus dem Konto. Am einfachsten auf der Live-Seite "
             "über \"Benutzer-ID per Login holen\", sonst Anleitung in der README"),
    fieldExpert(FLD_TEXT(EfCfg, bindId, "bind_id", "Lokale Kennung",
                         "Wird beim ersten lokalen Binden erzeugt. Nicht ändern, sonst muss neu gebunden werden.")),
};

static const char* const MAX_OPTS = "50|55|60|65|70|75|80|85|90|95|100";
static const char* const MIN_OPTS = "0|5|10|15|20|25|30";
static const char* const BACKUP_OPTS = "5|10|15|20|25|30|35|40|45|50|55|60|65|70|75|80|85|90|95|100";
static const char* const ACW_OPTS = "200|300|400|500|600|700|800|900|1000|1100|1200|1300|1400|1500|1600|1700|1800|"
                                    "1900|2000|2100|2200|2300|2400";

static const Entity EF_ENTITIES[] = {
    {E_SENSOR, "soc",          "Ladestand",          "%",   "battery",     "measurement", "mdi:battery", 0, nullptr},
    {E_SENSOR, "input_w",      "Eingang",            "W",   "power",       "measurement", "mdi:transmission-tower-import", 0, nullptr},
    {E_SENSOR, "output_w",     "Ausgang",            "W",   "power",       "measurement", "mdi:transmission-tower-export", 0, nullptr},
    {E_SENSOR, "remaining",    "Restzeit",           "min", "duration",    "measurement", "mdi:timer-sand", 0, nullptr},
    {E_SENSOR, "ac_in_w",      "AC-Eingang",         "W",   "power",       "measurement", "mdi:power-plug", 0, nullptr},
    {E_SENSOR, "ac_out_w",     "AC-Ausgang",         "W",   "power",       "measurement", "mdi:power-socket-de", 0, nullptr},
    {E_SENSOR, "solar_w",      "Solar / XT60",       "W",   "power",       "measurement", "mdi:solar-power", 0, nullptr},
    {E_SENSOR, "solar2_w",     "Solar / XT60 2",     "W",   "power",       "measurement", "mdi:solar-power", 0, nullptr},
    {E_SENSOR, "usb_w",        "USB",                "W",   "power",       "measurement", "mdi:usb-port", 0, nullptr},
    {E_SENSOR, "car_w",        "12 V",               "W",   "power",       "measurement", "mdi:car-battery", 0, nullptr},
    {E_SENSOR, "voltage",      "Akkuspannung",       "V",   "voltage",     "measurement", "mdi:sine-wave", EF_DIAG, nullptr},
    {E_SENSOR, "temperature",  "Akkutemperatur",     "°C",  "temperature", "measurement", "mdi:thermometer", 0, nullptr},
    {E_SENSOR, "inv_temp",     "Wechselrichter-Temperatur", "°C", "temperature", "measurement", "mdi:thermometer", EF_DIAG, nullptr},
    {E_SENSOR, "mppt_temp",   "Solarregler-Temperatur", "°C", "temperature", "measurement", "mdi:thermometer", EF_DIAG, nullptr},
    {E_SENSOR, "mppt2_temp",  "Solarregler-Temperatur 2", "°C", "temperature", "measurement", "mdi:thermometer", EF_DIAG, nullptr},
    {E_SENSOR, "car_temp",    "12-V-Temperatur", "°C", "temperature", "measurement", "mdi:thermometer", EF_DIAG, nullptr},
    {E_SENSOR, "usbc_temp",   "USB-C-Temperatur", "°C", "temperature", "measurement", "mdi:thermometer", EF_DIAG, nullptr},
    {E_BINARY, "fan",          "Lüfter",             nullptr, "running", nullptr, "mdi:fan", EF_DIAG, nullptr},
    {E_SENSOR, "cycles",       "Zyklen",             nullptr, nullptr,     "total_increasing", "mdi:battery-sync", EF_DIAG, nullptr},
    {E_SENSOR, "soh",          "Akkuzustand",        "%",   nullptr,       "measurement", "mdi:battery-heart-variant", EF_DIAG, nullptr},
    {E_SENSOR, "extra1_soc",   "Zusatzakku 1",       "%",   "battery",     "measurement", "mdi:battery-plus", 0, nullptr},
    {E_SENSOR, "extra2_soc",   "Zusatzakku 2",       "%",   "battery",     "measurement", "mdi:battery-plus", 0, nullptr},
    {E_SWITCH, "ac",           "AC-Ausgang",         nullptr, nullptr, nullptr, "mdi:power-socket-de", 0, nullptr},
    {E_SWITCH, "usb",          "USB-Ausgänge",       nullptr, nullptr, nullptr, "mdi:usb-port", 0, nullptr},
    {E_SWITCH, "car",          "12-V-Ausgang",       nullptr, nullptr, nullptr, "mdi:car-battery", 0, nullptr},
    {E_SWITCH, "ac_charging",  "Laden über AC",      nullptr, nullptr, nullptr, "mdi:battery-charging", EF_CONFIG, nullptr},
    {E_SELECT, "ac_charge_w",  "AC-Ladeleistung",    nullptr, nullptr, nullptr, "mdi:speedometer", EF_CONFIG, ACW_OPTS},
    {E_SELECT, "charge_max",   "Laden bis",          nullptr, nullptr, nullptr, "mdi:battery-arrow-up", EF_CONFIG, MAX_OPTS},
    {E_SELECT, "discharge_min","Entladen bis",       nullptr, nullptr, nullptr, "mdi:battery-arrow-down", EF_CONFIG, MIN_OPTS},
    {E_SWITCH, "backup",       "Energiereserve",     nullptr, nullptr, nullptr, "mdi:shield-home", EF_CONFIG, nullptr},
    {E_SELECT, "backup_soc",   "Energiereserve bis", nullptr, nullptr, nullptr, "mdi:battery-lock", EF_CONFIG, BACKUP_OPTS},
    {E_SENSOR, "ble_rssi",     "Bluetooth Signal",   "dBm", "signal_strength", "measurement", "mdi:bluetooth", EF_DIAG | EF_HIDDEN, nullptr},
    {E_BINARY, "connected",    "Verbindung",         nullptr, "connectivity", nullptr, "mdi:bluetooth-connect", EF_DIAG | EF_ALWAYS, nullptr},
    {E_SENSOR, "login",        "Anmeldung",          nullptr, nullptr,     nullptr,       "mdi:account-key", EF_DIAG | EF_ALWAYS, nullptr},
    {E_SWITCH, "release",      "Bluetooth für App freigeben", nullptr, nullptr, nullptr, "mdi:bluetooth-off", EF_CONFIG | EF_ALWAYS, nullptr},
};

// GATT layouts (tried in turn when the characteristic is missing)
struct EfUuids {
    const char* notify;
    const char* write;
};
static const EfUuids EF_LAYOUTS[] = {
    {"00000003-0000-1000-8000-00805f9b34fb", "00000002-0000-1000-8000-00805f9b34fb"},
    {"6e400003-b5a3-f393-e0a9-e50e24dcca9e", "6e400002-b5a3-f393-e0a9-e50e24dcca9e"},
};
#define EF_LAYOUT_COUNT (uint8_t)(sizeof(EF_LAYOUTS) / sizeof(EF_LAYOUTS[0]))

static bool isOn(int32_t v) { return v != EF_NAN_I && v != 0; }
static bool has(int32_t v) { return v != EF_NAN_I; }

class EcoflowPlugin : public Plugin {
public:
    explicit EcoflowPlugin(uint8_t index) : Plugin("ecoflow", "EcoFlow Delta 2 / 2 Max", "Powerstation", index) {
        portMUX_INITIALIZE(&mux);
        setDefaults();
    }

    size_t fields(const Field*& out) override {
        out = EF_FIELDS;
        return sizeof(EF_FIELDS) / sizeof(EF_FIELDS[0]);
    }
    void* cfg() override { return &c; }
    void setDefaults() override { memset(&c, 0, sizeof(c)); }
    void onConfigChanged() override {
        if (strcmp(c.mac, lastMac) != 0) {
            strlcpy(lastMac, c.mac, sizeof(lastMac));
            portENTER_CRITICAL(&mux);
            serial[0] = '\0';
            encType = 0xFF;
            portEXIT_CRITICAL(&mux);
            v = EfValues();
            hasData = false;
            updates++;
        }
        authFail = 0;
        failText[0] = '\0';
        if (begun) {
            link.disconnect();   // log in again with the new settings
            applyTarget();
        }
    }

    uint8_t bleUse() const override { return BLE_LINK; }
    const char* bleAddress() const override { return c.mac; }
    bool bleCandidate(int32_t company, const char* uuid, const char* name) const override {
        return company == EF_COMPANY || (name && !strncmp(name, "EF-", 3));
    }
    const char* manufacturer() const override { return "EcoFlow"; }
    const char* model() const override { return efModelName(modelNow()); }

    void begin() override {
        link.begin(id, "", EF_LAYOUTS[0].notify, EF_LAYOUTS[0].write);
        link.setSilenceTimeout(EF_SILENCE_MS);
        begun = true;
        applyTarget();
    }

    // Serial number and encryption type from the advertisement (NimBLE host task)
    void onAdvertisement(const NimBLEAdvertisedDevice* dev, const char* addr) override {
        if (c.mac[0] == '\0' || strcmp(addr, c.mac) != 0) return;
        for (uint8_t k = 0; k < dev->getManufacturerDataCount(); k++) {
            std::string m = dev->getManufacturerData(k);   // includes the 2-byte company id
            if (m.size() < 19) continue;
            const uint8_t* d = (const uint8_t*)m.data();
            if ((d[0] | (d[1] << 8)) != EF_COMPANY) continue;
            char sn[17];
            memcpy(sn, d + 3, 16);   // data byte 0 = protocol version, 1..16 = serial
            sn[16] = '\0';
            for (uint8_t i = 0; i < 16; i++)
                if (sn[i] < 0x20 || sn[i] > 0x7E) return;
            portENTER_CRITICAL(&mux);
            strlcpy(serial, sn, sizeof(serial));
            encType = efEncryptType(d + 2, m.size() - 2);
            advRssi = dev->getRSSI();
            portEXIT_CRITICAL(&mux);
            return;
        }
    }

    void loop() override {
        unsigned long now = millis();
        loginApply();
        // Connect only when the serial number is known (needed for the login)
        if (!targetSet && serialKnown()) applyTarget();
        link.loop();

        if (link.changes != lastLinkChanges) {
            lastLinkChanges = link.changes;
            if (!strcmp(link.state(), "Falsches Gerät?")) {
                layout = (layout + 1) % EF_LAYOUT_COUNT;
                devlogf(id, "Trying GATT layout %s", EF_LAYOUTS[layout].notify);
                link.setUuids("", EF_LAYOUTS[layout].notify, EF_LAYOUTS[layout].write);
            }
            updates++;
        }

        bool up = link.connected();
        if (up && !wasUp) startHandshake(now);
        if (!up && wasUp) {
            step = S_IDLE;
            rx.clear();
        }
        wasUp = up;

        BlePacket pkt;
        while (link.receive(pkt)) {
            rx.feed(pkt.data, pkt.len);
            uint8_t type;
            int n;
            while ((n = rx.next(frame, sizeof(frame), type)) >= 0) onFrame(type, frame, (size_t)n, now);
        }

        if (up && step != S_IDLE && step != S_RUN && now - stepAt > EF_STEP_TIMEOUT_MS) {
            failed("Keine Antwort beim Anmelden");
            link.disconnect();
        }

        if (dirty && now - lastPublish >= EF_PUBLISH_MS) {
            dirty = false;
            lastPublish = now;
            updates++;
        }

        bool avail = available();
        if (avail != lastAvail) {
            lastAvail = avail;
            updates++;
        }
        int r = link.connected() ? link.rssi() : advRssi;
        if (r) rssi = r;
    }

    bool missPaused() override { return link.released(); }   // released for the phone app

    bool available() override { return hasData && millis() - lastData <= EF_STALE_MS; }

    void live(JsonObject o) override {
        o["state"] = stateText();
        o["ok"] = available();
        if (hasData) {
            int32_t soc = socNow();
            if (has(soc)) {
                JsonObject g = o["gauge"].to<JsonObject>();
                g["v"] = soc;
                g["unit"] = "%";
                g["label"] = "Ladestand";
                g["max"] = 100;
            }
            liveZone(o, "AC", has(v.acOutW) ? (float)v.acOutW : NAN, 0, "W", nullptr, "ac", isOn(v.acOn));
            liveZone(o, "USB", has(v.usbW) ? (float)v.usbW : NAN, 0, "W", nullptr, "usb", isOn(v.usbOn));
            liveZone(o, "12 V", has(v.carW) ? (float)v.carW : NAN, 0, "W", nullptr, "car", isOn(v.carOn));
            row(o, "Eingang", v.wattsIn, "W");
            row(o, "Ausgang", v.wattsOut, "W");
            int32_t rem = remainingMin();
            if (has(rem) && rem > 0) liveRowNum(o, isCharging() ? "Voll in" : "Leer in", rem / 60.0f, 1, "h");
            row(o, "AC-Eingang", v.acInW, "W");
            row(o, "Solar / XT60", solar1(), "W");
            if (modelNow() == EF_DELTA2_MAX) row(o, "Solar / XT60 2", solar2(), "W");
            if (v.bat[0].voltage > 0) liveRowNum(o, "Akkuspannung", v.bat[0].voltage, 2, "V");
            row(o, "Akkutemperatur", v.bat[0].temp, "°C");
            row(o, "Wechselrichter", v.invTemp, "°C");
            if (modelNow() == EF_DELTA2_MAX) {
                row(o, "Solarregler", v.mpptTemp, "°C");
                row(o, "Solarregler 2", v.mppt2Temp, "°C");
                row(o, "12-V-Ausgang", v.carTemp, "°C");
                row(o, "USB-C", v.usbcTemp, "°C");
                if (has(v.fan)) liveRowText(o, "Lüfter", v.fan ? "läuft" : "aus");
            }
            if (has(v.bat[0].cycles)) liveRowNum(o, "Zyklen", (float)v.bat[0].cycles, 0, "");
            for (uint8_t i = 1; i < 3; i++)
                if (v.bat[i].seen && v.bat[i].soc >= 0)
                    liveRowNum(o, i == 1 ? "Zusatzakku 1" : "Zusatzakku 2", v.bat[i].soc, 0, "%");
            if (has(v.maxChargeSoc))
                slider(o, "charge_max", "Laden bis (%)", v.maxChargeSoc, 50, 100);
            if (has(v.minDsgSoc))
                slider(o, "discharge_min", "Entladen bis (%)", v.minDsgSoc, 0, 30);
            if (modelNow() == EF_DELTA2_MAX) {
                if (has(v.acChgOn)) liveCtrl(o, "switch", "ac_charging", "Laden über AC")["v"] = isOn(v.acChgOn);
                if (has(v.acChgW)) slider(o, "ac_charge_w", "AC-Ladeleistung (W)", v.acChgW, 200, acChargeMax());
                if (has(v.backupOn)) liveCtrl(o, "switch", "backup", "Energiereserve")["v"] = isOn(v.backupOn);
                if (has(v.backupSoc) && isOn(v.backupOn))
                    slider(o, "backup_soc", "Energiereserve bis (%)", v.backupSoc, 5, 100);
            }
            liveRowNum(o, "Alter", (millis() - lastData) / 1000.0f, 0, "s");
        }
        char sn[20];
        serialCopy(sn, sizeof(sn));
        if (sn[0]) liveRowText(o, "Seriennummer", sn);
        liveRowNum(o, "Bluetooth", rssi ? (float)rssi : NAN, 0, "dBm");
        if (failText[0]) liveRowText(o, "Letzter Fehler", failText);
        else if (link.lastError()) liveRowText(o, "Letzter BT-Fehler", link.lastErrorText());
        liveCtrl(o, "switch", "release", "Bluetooth für App freigeben")["v"] = link.released();
        if (c.auth == 0) {
            JsonObject l = liveCtrl(o, "login", "ef_login", "Benutzer-ID per Login holen");
            l["open"] = !c.userId[0];
            l["busy"] = lgState == LG_RUN;
            if (lgMsg[0]) l["msg"] = lgMsg;
        }
    }

    size_t entities(const Entity*& out) override {
        out = EF_ENTITIES;
        return sizeof(EF_ENTITIES) / sizeof(EF_ENTITIES[0]);
    }
    bool entityActive(const Entity& e) override {
        const char* k = e.key;
        bool max = modelNow() == EF_DELTA2_MAX || modelNow() == EF_UNKNOWN;
        if (!strcmp(k, "solar2_w") || !strcmp(k, "ac_charging") || !strcmp(k, "ac_charge_w") || !strcmp(k, "backup") ||
            !strcmp(k, "backup_soc") || !strcmp(k, "mppt_temp") || !strcmp(k, "mppt2_temp") || !strcmp(k, "car_temp") ||
            !strcmp(k, "usbc_temp") || !strcmp(k, "fan"))
            return max;
        return true;
    }
    uint32_t publishIntervalMs() const override { return 30000; }

    void publish(MqttOut& out) override {
        out.onoff("connected", link.connected());
        out.onoff("release", link.released());
        out.text("login", loginText());
        if (rssi) out.integer("ble_rssi", rssi);
        if (!available()) return;
        pubInt(out, "soc", socNow());
        pubInt(out, "input_w", v.wattsIn);
        pubInt(out, "output_w", v.wattsOut);
        int32_t rem = remainingMin();
        if (has(rem) && rem > 0) out.integer("remaining", rem);
        else out.text("remaining", "None");
        pubInt(out, "ac_in_w", v.acInW);
        pubInt(out, "ac_out_w", v.acOutW);
        pubInt(out, "solar_w", solar1());
        if (modelNow() == EF_DELTA2_MAX) pubInt(out, "solar2_w", solar2());
        pubInt(out, "usb_w", v.usbW);
        pubInt(out, "car_w", v.carW);
        if (v.bat[0].voltage > 0) out.num("voltage", v.bat[0].voltage, 2);
        pubInt(out, "temperature", v.bat[0].temp);
        pubInt(out, "inv_temp", v.invTemp);
        pubInt(out, "cycles", v.bat[0].cycles);
        pubInt(out, "soh", v.bat[0].soh);
        for (uint8_t i = 1; i < 3; i++)
            if (v.bat[i].seen && v.bat[i].soc >= 0) out.num(i == 1 ? "extra1_soc" : "extra2_soc", v.bat[i].soc, 0);
        if (has(v.acOn)) out.onoff("ac", isOn(v.acOn));
        if (has(v.usbOn)) out.onoff("usb", isOn(v.usbOn));
        if (has(v.carOn)) out.onoff("car", isOn(v.carOn));
        if (has(v.maxChargeSoc)) pubOption(out, "charge_max", v.maxChargeSoc, 50, 100, 5);
        if (has(v.minDsgSoc)) pubOption(out, "discharge_min", v.minDsgSoc, 0, 30, 5);
        if (modelNow() == EF_DELTA2_MAX) {
            pubInt(out, "mppt_temp", v.mpptTemp);
            pubInt(out, "mppt2_temp", v.mppt2Temp);
            pubInt(out, "car_temp", v.carTemp);
            pubInt(out, "usbc_temp", v.usbcTemp);
            if (has(v.fan)) out.onoff("fan", v.fan != 0);
            if (has(v.acChgOn)) out.onoff("ac_charging", isOn(v.acChgOn));
            if (has(v.acChgW)) pubOption(out, "ac_charge_w", v.acChgW, 200, 2400, 100);
            if (has(v.backupOn)) out.onoff("backup", isOn(v.backupOn));
            if (has(v.backupSoc)) pubOption(out, "backup_soc", v.backupSoc, 5, 100, 5);
        }
    }

    void command(const char* key, const char* value) override {
        // Fetch the user id with the account login: mail, password, then start.
        // The password stays in RAM only until the request is done; it is never saved.
        if (!strcmp(key, "ef_mail")) { strlcpy(lgMail, value, sizeof(lgMail)); return; }
        if (!strcmp(key, "ef_pass")) { strlcpy(lgPass, value, sizeof(lgPass)); return; }
        if (!strcmp(key, "ef_login")) { loginStart(); return; }
        if (!strcmp(key, "release")) {
            link.setReleased(payloadOn(value));
            updates++;
            return;
        }
        EfModel m = modelNow();
        EfCommand cmd;
        bool ok = false;
        int num = atoi(value);
        if (!strcmp(key, "ac")) ok = efCmdAc(m, payloadOn(value), cmd);
        else if (!strcmp(key, "usb")) ok = efCmdUsb(payloadOn(value), cmd);
        else if (!strcmp(key, "car")) ok = efCmdCar(payloadOn(value), cmd);
        else if (!strcmp(key, "charge_max")) ok = efCmdMaxCharge(num, cmd);
        else if (!strcmp(key, "discharge_min")) ok = efCmdMinDischarge(num, cmd);
        else if (!strcmp(key, "ac_charging")) ok = efCmdAcCharging(m, payloadOn(value), cmd);
        else if (!strcmp(key, "ac_charge_w")) ok = efCmdAcChargeWatts(m, constrain(num, 200, acChargeMax()), cmd);
        else if (!strcmp(key, "backup")) {
            int soc = has(v.backupSoc) && v.backupSoc > 0 ? v.backupSoc : 50;
            ok = efCmdBackup(m, payloadOn(value), clampBackup(soc), cmd);
        } else if (!strcmp(key, "backup_soc")) {
            ok = efCmdBackup(m, true, clampBackup(num), cmd);
        } else {
            return;
        }
        if (!ok) {
            devlogf(id, "Command %s=%s not possible (model %s)", key, value, efModelName(m));
            return;
        }
        if (step != S_RUN) {
            devlogf(id, "Command %s=%s dropped: not logged in", key, value);
            return;
        }
        devlogf(id, "Command %s=%s", key, value);
        sendPacket(cmd.dst, cmd.cmdSet, cmd.cmdId, cmd.payload, cmd.len, cmd.src);
    }

private:
    enum Step : uint8_t { S_IDLE, S_PUBKEY, S_KEYINFO, S_STATUS, S_AUTH, S_BIND, S_RUN };

    EfCfg c;
    BleLink link;
    EfCrypto crypto;
    EfFrameRx rx;
    EfValues v;
    portMUX_TYPE mux;
    bool begun = false;
    bool targetSet = false;
    bool wasUp = false;
    uint8_t layout = 0;
    uint32_t lastLinkChanges = 0;
    char lastMac[18] = "";

    // From the advertisement (host task, guarded by mux)
    char serial[17] = "";
    uint8_t encType = 0xFF;
    int advRssi = 0;

    Step step = S_IDLE;
    unsigned long stepAt = 0;
    bool bound = false;          // binding done in this connection
    uint8_t authFail = 0;
    char failText[64] = "";

    // ---- user id via EcoFlow account login (web page, one-time) ----
    enum LoginState : uint8_t { LG_IDLE, LG_RUN, LG_OK, LG_FAIL };
    volatile uint8_t lgState = LG_IDLE;
    char lgMail[48] = "";
    char lgPass[48] = "";
    char lgUid[24] = "";
    char lgMsg[72] = "";

    static void wipe(char* p, size_t n) {
        volatile char* v = p;
        while (n--) *v++ = 0;
    }

    void loginStart() {
        if (lgState == LG_RUN) return;
        if (!lgMail[0] || !lgPass[0]) {
            wipe(lgPass, sizeof(lgPass));
            strlcpy(lgMsg, "E-Mail und Passwort eingeben", sizeof(lgMsg));
            updates++;
            return;
        }
        lgState = LG_RUN;
        strlcpy(lgMsg, "Anmeldung bei EcoFlow …", sizeof(lgMsg));
        updates++;
        if (xTaskCreate(loginTask, "ef_login", 8192, this, 1, nullptr) != pdPASS) {
            wipe(lgPass, sizeof(lgPass));
            strlcpy(lgMsg, "Zu wenig Speicher, später erneut versuchen", sizeof(lgMsg));
            lgState = LG_FAIL;
        }
    }

    static void loginTask(void* arg) {
        static_cast<EcoflowPlugin*>(arg)->loginRun();
        vTaskDelete(nullptr);
    }

    // Runs in its own task: POST https://api.ecoflow.com/auth/login, read data.user.userId
    void loginRun() {
        char msg[72] = "";
        char uid[24] = "";
        unsigned char b64[72];
        size_t b64Len = 0;
        int rc = mbedtls_base64_encode(b64, sizeof(b64) - 1, &b64Len, (const unsigned char*)lgPass, strlen(lgPass));
        wipe(lgPass, sizeof(lgPass));
        b64[rc == 0 ? b64Len : 0] = '\0';

        String body;
        {
            JsonDocument req;
            req["email"] = lgMail;
            req["password"] = (const char*)b64;
            req["scene"] = "IOT_APP";
            req["userType"] = "ECOFLOW";
            serializeJson(req, body);
        }
        wipe((char*)b64, sizeof(b64));

        if (rc != 0) {
            strlcpy(msg, "Passwort zu lang", sizeof(msg));
        } else {
            NetworkClientSecure client;
            client.setCACertBundle(x509_crt_bundle_start, x509_crt_bundle_end - x509_crt_bundle_start);
            HTTPClient http;
            http.setTimeout(10000);
            if (!http.begin(client, "https://api.ecoflow.com/auth/login")) {
                strlcpy(msg, "Verbindung zu EcoFlow fehlgeschlagen", sizeof(msg));
            } else {
                http.addHeader("Content-Type", "application/json");
                http.addHeader("lang", "de-de");
                int code = http.POST(body);
                if (code == 200) {
                    JsonDocument res;
                    JsonDocument filter;
                    filter["code"] = true;
                    filter["message"] = true;
                    filter["data"]["user"]["userId"] = true;
                    if (deserializeJson(res, http.getStream(), DeserializationOption::Filter(filter))) {
                        strlcpy(msg, "Antwort von EcoFlow nicht lesbar", sizeof(msg));
                    } else {
                        JsonVariant u = res["data"]["user"]["userId"];
                        if (u.is<const char*>()) strlcpy(uid, u.as<const char*>(), sizeof(uid));
                        else if (u.is<long long>()) snprintf(uid, sizeof(uid), "%lld", u.as<long long>());
                        if (!uid[0]) {
                            const char* m = res["message"] | "";
                            snprintf(msg, sizeof(msg), "Login abgelehnt%s%s", m[0] ? ": " : "", m);
                        }
                    }
                } else if (code < 0) {
                    snprintf(msg, sizeof(msg), "Keine Verbindung zu EcoFlow (Internet?) (%d)", code);
                } else {
                    snprintf(msg, sizeof(msg), "EcoFlow antwortet mit HTTP %d", code);
                }
                http.end();
            }
        }
        body = String();   // the request held the encoded password
        if (uid[0]) {
            strlcpy(lgUid, uid, sizeof(lgUid));
            strlcpy(lgMsg, "Benutzer-ID geholt und gespeichert", sizeof(lgMsg));
            lgState = LG_OK;
        } else {
            strlcpy(lgMsg, msg, sizeof(lgMsg));
            lgState = LG_FAIL;
        }
    }

    // Main task: take over the id from loginRun()
    void loginApply() {
        if (lgState == LG_OK) {
            lgState = LG_IDLE;
            strlcpy(c.userId, lgUid, sizeof(c.userId));
            c.auth = 0;
            saveConfig();
            devlogf(id, "Account login: user id received");
            onConfigChanged();
            updates++;
        } else if (lgState == LG_FAIL) {
            lgState = LG_IDLE;
            devlogf(id, "Account login: %s", lgMsg);
            updates++;
        }
    }
    char token[33] = "";

    bool hasData = false;
    bool dirty = false;
    unsigned long lastPublish = 0;
    bool lastAvail = false;
    unsigned long lastData = 0;
    int rssi = 0;

    uint8_t frame[EF_RX_BUF];
    uint8_t plain[EF_RX_BUF];

    bool serialKnown() {
        portENTER_CRITICAL(&mux);
        bool k = serial[0] != '\0';
        portEXIT_CRITICAL(&mux);
        return k;
    }
    void serialCopy(char* out, size_t n) {
        portENTER_CRITICAL(&mux);
        strlcpy(out, serial, n);
        portEXIT_CRITICAL(&mux);
    }
    EfModel modelNow() const {
        char sn[17];
        portENTER_CRITICAL(const_cast<portMUX_TYPE*>(&mux));
        strlcpy(sn, serial, sizeof(sn));
        portEXIT_CRITICAL(const_cast<portMUX_TYPE*>(&mux));
        return efModelFromSerial(sn);
    }

    void applyTarget() {
        targetSet = c.mac[0] && serialKnown();
        link.setTarget(targetSet ? c.mac : "");
    }

    void failed(const char* why) {
        strlcpy(failText, why, sizeof(failText));
        devlogf(id, "%s", why);
        step = S_IDLE;
        updates++;
    }

    void setStep(Step s, unsigned long now) {
        step = s;
        stepAt = now;
        updates++;
    }

    // ---- Sending ----
    void sendFrame(uint8_t type, const uint8_t* d, size_t n) {
        uint8_t out[EF_PACKET_MAX + EF_FRAME_OVERHEAD + 16];
        size_t k = efFrameBuild(type, d, n, out, sizeof(out));
        if (k) link.write(out, k, true);
    }

    void sendPacket(uint8_t dst, uint8_t cmdSet, uint8_t cmdId, const uint8_t* pl, size_t n, uint8_t src = 0x21) {
        uint8_t pkt[EF_PACKET_MAX];
        size_t k = efPacketBuild(2, src, dst, cmdSet, cmdId, pl, n, pkt, sizeof(pkt));
        if (!k) return;
        uint8_t enc[EF_PACKET_MAX + 16];
        size_t m = crypto.encrypt(pkt, k, enc, sizeof(enc));
        if (m) sendFrame(EF_FRAME_PROTOCOL, enc, m);
    }

    // ---- Handshake ----
    void startHandshake(unsigned long now) {
        rx.clear();
        bound = false;
        portENTER_CRITICAL(&mux);
        uint8_t et = encType;
        portEXIT_CRITICAL(&mux);
        if (et != 7) {
            char t[64];
            snprintf(t, sizeof(t), "Verschlüsselung Typ %u wird nicht unterstützt", (unsigned)et);
            failed(t);
            link.setTarget("");   // stays off until the settings change
            targetSet = true;
            return;
        }
        if (!makeToken()) return;
        uint8_t pl[42] = {0x01, 0x00};
        if (!crypto.generate(pl + 2)) {
            failed("Schlüssel konnte nicht erzeugt werden");
            return;
        }
        devlogf(id, "Key exchange");
        setStep(S_PUBKEY, now);
        sendFrame(EF_FRAME_COMMAND, pl, sizeof(pl));
    }

    // Login token MD5(user id + serial) as upper case hex
    bool makeToken() {
        const char* uid = c.userId;
        if (c.auth == 1) {
            if (!c.bindId[0]) {   // first local binding: create and store a 16-digit id
                for (uint8_t i = 0; i < 16; i++) c.bindId[i] = (char)('0' + esp_random() % 10);
                c.bindId[16] = '\0';
                if (c.bindId[0] == '0') c.bindId[0] = '1';
                saveConfig();
                devlogf(id, "Local id created");
            }
            uid = c.bindId;
        }
        if (!uid[0]) {
            failed("Benutzer-ID fehlt (Einstellungen)");
            link.setTarget("");
            targetSet = true;   // stays off until the settings change
            return false;
        }
        char sn[17];
        serialCopy(sn, sizeof(sn));
        char buf[48];
        snprintf(buf, sizeof(buf), "%s%s", uid, sn);
        uint8_t md[16];
        EfCrypto::md5((const uint8_t*)buf, strlen(buf), md);
        efHexUpper(md, token);
        return true;
    }

    void onFrame(uint8_t type, const uint8_t* d, size_t n, unsigned long now) {
        if (type == EF_FRAME_COMMAND) {   // handshake answers (plain)
            if (step == S_PUBKEY && n >= 3 && d[0] == 0x01) {
                size_t ks = efPubKeySize(d[2]);
                if (ks != 40 || n < 3 + ks || !crypto.shared(d + 3, ks)) {
                    failed("Schlüsseltausch fehlgeschlagen");
                    link.disconnect();
                    return;
                }
                setStep(S_KEYINFO, now);
                const uint8_t req[1] = {0x02};
                sendFrame(EF_FRAME_COMMAND, req, 1);
            } else if (step == S_KEYINFO && n >= 17 && d[0] == 0x02) {
                size_t m = crypto.decrypt(d + 1, n - 1, plain, sizeof(plain));
                uint8_t mat[32];
                if (m < 18 || !efSessionKeyMaterial(plain + 16, plain, mat)) {
                    failed("Sitzungsschlüssel ungültig");
                    link.disconnect();
                    return;
                }
                crypto.session(mat);
                setStep(S_STATUS, now);
                sendPacket(0x35, 0x35, 0x89, nullptr, 0);
            }
            return;
        }
        if (step < S_STATUS) return;
        size_t m = crypto.decrypt(d, n, plain, sizeof(plain));
        EfPacket p;
        if (!m || !efPacketParse(plain, m, p)) return;
        onPacket(p, now);
    }

    void onPacket(const EfPacket& p, unsigned long now) {
        bool auth = p.src == 0x35 && p.cmdSet == 0x35;
        if (auth && step == S_STATUS) {
            setStep(S_AUTH, now);
            sendPacket(0x35, 0x35, 0x86, (const uint8_t*)token, 32);
            return;
        }
        if (auth && p.cmdId == 0x86 && step == S_AUTH) {
            uint8_t code = p.len ? p.payload[0] : 0;
            if (code == 0) {
                loggedIn(now);
            } else if (code == 0x04 && c.auth == 1 && !bound) {
                devlogf(id, "Not bound yet: binding to the local id");
                setStep(S_BIND, now);
                sendPacket(0x35, 0x35, 0x85, (const uint8_t*)token, 32);
            } else {
                loginFailed(code);
            }
            return;
        }
        if (auth && p.cmdId == 0x85 && step == S_BIND) {
            uint8_t code = p.len ? p.payload[0] : 0;
            if (code != 0) {
                loginFailed(code);
                return;
            }
            devlogf(id, "Bound");
            bound = true;
            setStep(S_AUTH, now);
            sendPacket(0x35, 0x35, 0x86, (const uint8_t*)token, 32);
            return;
        }
        if (auth) return;   // other answers of the login set (e.g. 35:89)
        if (step == S_AUTH) loggedIn(now);   // data without an answer to 35:86 also means OK
        if (step != S_RUN) return;
        if (efDecode(p, v, modelNow())) {
            if (!hasData) updates++;
            hasData = true;
            lastData = now;
            dirty = true;   // published by loop(), at most every EF_PUBLISH_MS
        }
    }

    void loggedIn(unsigned long now) {
        devlogf(id, "Logged in (%s)", efModelName(modelNow()));
        failText[0] = '\0';
        authFail = 0;
        setStep(S_RUN, now);
    }

    void loginFailed(uint8_t code) {
        char t[80];
        snprintf(t, sizeof(t), "Anmeldung: %s (%u)", efAuthText(code), (unsigned)code);
        failed(t);
        link.disconnect();
        // Repeated refusals: stop trying until the settings change (saves the device)
        if (++authFail >= EF_AUTH_TRIES) {
            link.setTarget("");
            targetSet = true;   // keep it off, onConfigChanged() resets
            devlogf(id, "Login refused %u times - paused until the settings change", (unsigned)authFail);
        }
    }

    // ---- Values ----
    int32_t socNow() const {
        if (v.socExact >= 0) return (int32_t)lroundf(v.socExact);
        return v.soc;
    }
    bool isCharging() const { return has(v.wattsIn) && has(v.wattsOut) && v.wattsIn > v.wattsOut; }
    int32_t remainingMin() const {
        if (isCharging()) return has(v.chgRemainMin) ? v.chgRemainMin : EF_NAN_I;
        if (has(v.dsgRemainMin)) return v.dsgRemainMin;
        return has(v.remainMin) && v.remainMin > 0 ? v.remainMin : EF_NAN_I;
    }
    int32_t solar1() const {
        if (modelNow() == EF_DELTA2_MAX && has(v.pv1W)) return v.pv1W;
        return v.dcInW;
    }
    int32_t solar2() const {
        if (has(v.pv2W)) return v.pv2W;
        return v.pv2InW;
    }
    int acChargeMax() const { return has(v.acChgRated) && v.acChgRated >= 200 && v.acChgRated <= 2400 ? v.acChgRated : 1800; }
    int clampBackup(int soc) const {
        int lo = has(v.minDsgSoc) ? v.minDsgSoc : 5;
        int hi = has(v.maxChargeSoc) ? v.maxChargeSoc : 100;
        return constrain(soc, lo < 5 ? 5 : lo, hi);
    }

    static void row(JsonObject o, const char* label, int32_t val, const char* unit) {
        if (has(val)) liveRowNum(o, label, (float)val, 0, unit);
    }
    static void slider(JsonObject o, const char* key, const char* label, int val, int lo, int hi) {
        JsonObject s = liveCtrl(o, "slider", key, label);
        s["v"] = val;
        s["min"] = lo;
        s["max"] = hi;
    }
    static void pubInt(MqttOut& out, const char* key, int32_t val) {
        if (has(val)) out.integer(key, val);
    }
    // Select entities: the nearest option of the list (HA rejects other values)
    static void pubOption(MqttOut& out, const char* key, int32_t val, int lo, int hi, int step) {
        int x = constrain((int)val, lo, hi);
        x = lo + ((x - lo + step / 2) / step) * step;
        if (x > hi) x = hi;
        out.integer(key, x);
    }

    const char* loginText() const {
        switch (step) {
            case S_RUN: return "angemeldet";
            case S_IDLE: return failText[0] ? failText : "getrennt";
            case S_BIND: return "bindet";
            default: return "meldet an";
        }
    }

    const char* stateText() {
        if (!c.mac[0]) return "Keine MAC eingestellt";
        if (link.released()) return "Für App freigegeben";
        if (!serialKnown()) return "Suche Powerstation …";
        if (step == S_RUN) return available() ? "Verbunden" : "Warte auf Werte";
        if (link.connected()) return step == S_BIND ? "Binde …" : "Anmeldung …";
        if (!link.hasTarget() && failText[0]) return authFail >= EF_AUTH_TRIES ? "Anmeldung abgelehnt" : failText;
        return link.state();
    }
};

Plugin* createEcoflow(uint8_t index) { return new EcoflowPlugin(index); }

#endif // PLUGIN_ECOFLOW
