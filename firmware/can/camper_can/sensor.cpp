// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Reads the CAN bus of the vehicle with the controller of the ESP32 (TWAI) and a 3.3 V transceiver.
//
// LISTEN ONLY BY CONSTRUCTION: the controller runs in TWAI_MODE_LISTEN_ONLY and never sends, not even
// an acknowledge bit or an error frame. There is no transmit call in this firmware. Keep it that way.
//
// The bit rate is found by listening: 50 kbit/s (body bus) first, then the others. Another rate than
// 50 means the wires are on another bus of the vehicle; the web page says so.
#include "sensor.h"
#include "can_x290.h"
#include "evlog.h"

#include <driver/twai.h>

const ValueDef VALUES[] = {
//   key              name                     unit      device_class   icon                          dec  bin    total
    {"bus",            "Fahrzeug-Bus wach",     "",       "connectivity", "mdi:car-connected",          0, true,  false},
    {"ignition",       "Zündung",               "",       "power",       "mdi:key-variant",            0, true,  false},
    {"engine",         "Motor läuft",           "",       "running",     "mdi:engine",                 0, true,  false},
    {"speed",          "Geschwindigkeit",       "km/h",   "speed",       "mdi:speedometer",            0, false, false},
    {"rpm",            "Drehzahl",              "rpm",    nullptr,       "mdi:gauge",                  0, false, false},
    {"odometer",       "Kilometerstand",        "km",     "distance",    "mdi:counter",                0, false, true},
    {"range",          "Reichweite",            "km",     "distance",    "mdi:map-marker-distance",    0, false, false},
    {"fuel",           "Tank",                  "%",      nullptr,       "mdi:gas-station",            0, false, false},
    {"consumption",    "Verbrauch",             "l/100km", nullptr,      "mdi:fuel",                   1, false, false},
    {"coolant",        "Kühlwasser",            "°C",     "temperature", "mdi:coolant-temperature",    0, false, false},
    {"outside",        "Außentemperatur",       "°C",     "temperature", "mdi:thermometer",            1, false, false},
    {"voltage",        "Bordspannung (etwa)",   "V",      "voltage",     "mdi:car-battery",            1, false, false},
    {"oil_km",         "Ölwechsel in",          "km",     "distance",    "mdi:oil",                    0, false, false},
    {"service_km",     "Service in",            "km",     "distance",    "mdi:wrench-clock",           0, false, false},
    {"handbrake",      "Handbremse",            "",       nullptr,       "mdi:car-brake-parking",      0, true,  false},
    {"reverse",        "Rückwärtsgang",         "",       nullptr,       "mdi:car-parking-lights",     0, true,  false},
    {"door_driver",    "Fahrertür",             "",       "door",        "mdi:car-door",               0, true,  false},
    {"door_passenger", "Beifahrertür",          "",       "door",        "mdi:car-door",               0, true,  false},
    {"door_sliding",   "Schiebetür",            "",       "door",        "mdi:van-passenger",          0, true,  false},
    {"door_rear",      "Hecktüren",             "",       "door",        "mdi:car-back",               0, true,  false},
    {"belt_open",      "Fahrergurt offen",      "",       nullptr,       "mdi:seatbelt",               0, true,  false},
    {"low_beam",       "Abblendlicht",          "",       "light",       "mdi:car-light-dimmed",       0, true,  false},
    {"high_beam",      "Fernlicht",             "",       "light",       "mdi:car-light-high",         0, true,  false},
    {"rear_fog",       "Nebelschlussleuchte",   "",       "light",       "mdi:car-light-fog",          0, true,  false},
    {"indicator",      "Blinker",               "",       nullptr,       "mdi:arrow-left-right",       0, false, false},
};
const uint8_t VALUE_COUNT = sizeof(VALUES) / sizeof(VALUES[0]);
static_assert(sizeof(VALUES) / sizeof(VALUES[0]) == X_COUNT, "VALUES[] and X290Value differ");
static_assert(X_COUNT <= MAX_VALUES, "Too many values, raise MAX_VALUES");

static X290 van;

// ---- Bit rate search ----
static const uint16_t RATES[] = {50, 500, 125, 250};
static const uint8_t RATE_COUNT = sizeof(RATES) / sizeof(RATES[0]);
static const uint32_t SEARCH_MS = 2000;      // per bit rate
static const uint32_t SEARCH_FRAMES = 10;    // this many frames within that time: found
static const uint32_t QUIET_MS = 3000;       // no frame for this long: the bus sleeps (it repeats every second)
static const uint32_t LOST_MS = 10000;       // quiet although the ignition was on: values are not valid any more
static const uint32_t RETRY_MS = 5000;       // quiet on a wrong bus: search again (wires moved)

static bool driverUp = false, driverFailed = false;
static uint16_t rate = 0;
static bool locked = false;
static uint8_t rateIdx = 0;
static uint32_t searchStart = 0, searchFrames = 0;
static uint32_t frames = 0, lastFrame = 0, lockedAt = 0;
static uint32_t searchErrors = 0;            // bus errors during the last full search round: "something is there"
static uint32_t roundErrors = 0;

// ---- Every identifier seen, for the debug page ----
struct Seen { uint32_t id; uint32_t count; bool ext; uint8_t len; uint8_t data[8]; };
static const uint8_t MAX_IDS = 96;
static Seen seen[MAX_IDS];
static volatile uint8_t seenCount = 0;
static portMUX_TYPE seenMux = portMUX_INITIALIZER_UNLOCKED;   // loop() writes, the web task reads

static bool timing(uint16_t k, twai_timing_config_t& t) {
    switch (k) {
    case 50:  t = TWAI_TIMING_CONFIG_50KBITS(); return true;
    case 125: t = TWAI_TIMING_CONFIG_125KBITS(); return true;
    case 250: t = TWAI_TIMING_CONFIG_250KBITS(); return true;
    case 500: t = TWAI_TIMING_CONFIG_500KBITS(); return true;
    }
    return false;
}

static void stopDriver() {
    if (!driverUp) return;
    twai_stop();
    twai_driver_uninstall();
    driverUp = false;
}

static bool startDriver(uint16_t k) {
    stopDriver();
    twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT((gpio_num_t)CAN_TX_PIN, (gpio_num_t)config.rx_pin, TWAI_MODE_LISTEN_ONLY);
    g.rx_queue_len = 200;                       // about 2 s of the body bus while loop() is busy
    g.tx_queue_len = 0;
    twai_timing_config_t t;
    twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();
    if (!timing(k, t) || twai_driver_install(&g, &t, &f) != ESP_OK) return false;
    if (twai_start() != ESP_OK) { twai_driver_uninstall(); return false; }
    driverUp = true;
    rate = k;
    return true;
}

static uint32_t busErrors() {
    twai_status_info_t s;
    return driverUp && twai_get_status_info(&s) == ESP_OK ? s.bus_error_count : 0;
}

static void startSearch() {
    locked = false;
    rateIdx = 0;
    searchStart = 0;
    searchFrames = 0;
    roundErrors = searchErrors = 0;
}

static void searchRate(uint32_t now) {
    if (searchStart && now - searchStart < SEARCH_MS && searchFrames < SEARCH_FRAMES) return;
    if (searchFrames >= SEARCH_FRAMES) {
        locked = true;
        lockedAt = now;
        if (rate == 50) evlog::add("CAN-Bus gefunden: 50 kbit/s (Karosserie)");
        else evlog::add("CAN-Bus mit %u kbit/s gefunden, nicht der Karosserie-Bus", (unsigned)rate);
        return;
    }
    if (searchStart) {
        roundErrors += busErrors();
        rateIdx++;
        if (rateIdx >= RATE_COUNT) { rateIdx = 0; searchErrors = roundErrors; roundErrors = 0; }
    }
    if (!startDriver(RATES[rateIdx])) {
        if (!driverFailed) evlog::add("CAN-Controller startet nicht (RX GPIO%d)", config.rx_pin);
        driverFailed = true;
    } else {
        driverFailed = false;
    }
    searchStart = now ? now : 1;
    searchFrames = 0;
}

static void remember(const twai_message_t& m, uint8_t len) {
    if (m.extd && x290Private(m.identifier)) return;
    portENTER_CRITICAL(&seenMux);
    int i = 0;
    while (i < seenCount && !(seen[i].id == m.identifier && seen[i].ext == (bool)m.extd)) i++;
    if (i < MAX_IDS) {
        if (i == seenCount) { seen[i] = {}; seen[i].id = m.identifier; seen[i].ext = m.extd; seenCount = i + 1; }
        seen[i].count++;
        seen[i].len = len;
        memcpy(seen[i].data, m.data, len);
    }
    portEXIT_CRITICAL(&seenMux);
}

void sensorInit() {
    for (uint8_t i = 0; i < MAX_VALUES; i++) sensorData.values[i] = NAN;
    Serial.printf("[CAN] Listen only, RX GPIO%d\n", config.rx_pin);
}

CanState canState() {
    if (driverFailed) return CAN_NO_DRIVER;
    if (!locked) return CAN_SEARCH;
    if (rate != 50) return CAN_WRONG_BUS;
    const bool quiet = millis() - lastFrame > QUIET_MS;
    if (!van.known()) return millis() - lockedAt < 5000 ? CAN_SEARCH : CAN_UNKNOWN;
    return quiet ? CAN_SLEEP : CAN_OK;
}

void sensorLoop() {
    const uint32_t now = millis();
    if (!locked) searchRate(now);

    twai_message_t m;
    for (int i = 0; driverUp && i < 300 && twai_receive(&m, 0) == ESP_OK; i++) {
        if (m.rtr) continue;
        const uint8_t len = m.data_length_code > 8 ? 8 : m.data_length_code;
        frames++;
        searchFrames++;
        lastFrame = now;
        remember(m, len);
        if (rate == 50 && m.extd && van.frame(m.identifier, m.data, len, now)) {
            sensorData.readCount++;
            sensorData.last_ok = now;
        }
    }
    van.tick(now);

    const bool quiet = !locked || now - lastFrame > QUIET_MS;
    if (locked && rate != 50 && now - lastFrame > RETRY_MS) startSearch();   // wires moved to other pins

    for (uint8_t i = 1; i < X_COUNT; i++) sensorData.values[i] = van.value((X290Value)i);
    sensorData.values[X_BUS] = !quiet && van.known() ? 1 : 0;
    sensorData.ok = !quiet && van.known();

    // Normally the ignition is reported "off" long before the bus falls asleep. Quiet with the ignition
    // still on means a broken connection: forget everything instead of showing an old speed.
    static bool lost = false;
    if (sensorData.ok) lost = false;
    else if (!lost && van.known() && van.value(X_IGNITION) == 1 && now - lastFrame > LOST_MS) {
        lost = true;
        van.reset();
        startSearch();
        evlog::add("CAN-Bus bei Zündung an verstummt: Verbindung prüfen");
    }
}

static const char* stateText(CanState s) {
    switch (s) {
    case CAN_NO_DRIVER: return "CAN-Controller startet nicht (Pin prüfen)";
    case CAN_SEARCH:    return searchErrors ? "Signal da, aber nicht lesbar (Leitungen vertauscht?)" : "Kein Signal: Zündung einschalten, Pins und Kabel prüfen";
    case CAN_OK:        return "Verbunden";
    case CAN_UNKNOWN:   return "50 kbit/s, aber unbekanntes Fahrzeug";
    case CAN_WRONG_BUS: return "Falscher Bus: andere Pins der OBD-Buchse nehmen";
    case CAN_SLEEP:     return "Fahrzeug-Bus schläft, letzte Werte";
    }
    return "";
}

void canStatusJson(JsonObject o) {
    const CanState s = canState();
    o["state"] = (uint8_t)s;
    o["text"] = stateText(s);
    o["rate"] = locked ? rate : 0;
    o["frames"] = frames;
    o["known"] = van.known();
    o["ids"] = (uint8_t)seenCount;
    o["age"] = lastFrame ? (long)((millis() - lastFrame) / 1000) : -1;
}

static int idLine(char* out, size_t size, const Seen& e) {
    int n = snprintf(out, size, e.ext ? "%08lX" : "%03lX", (unsigned long)e.id);
    n += snprintf(out + n, size - n, " %lu ", (unsigned long)e.count);
    for (int i = 0; i < e.len && n < (int)size - 3; i++) n += snprintf(out + n, size - n, "%02X", e.data[i]);
    return n;
}

static bool seenAt(uint8_t i, Seen& e) {
    portENTER_CRITICAL(&seenMux);
    const bool ok = i < seenCount;
    if (ok) e = seen[i];
    portEXIT_CRITICAL(&seenMux);
    return ok;
}

void canIdsJson(JsonArray a) {
    Seen e;
    char line[48];
    for (uint8_t i = 0; seenAt(i, e); i++) {
        idLine(line, sizeof(line), e);
        a.add(line);
    }
}

void canPrintIds() {
    Seen e;
    char line[48];
    Serial.printf("[CAN] %s, %u kbit/s, %u frames\n", stateText(canState()), locked ? rate : 0, (unsigned)frames);
    for (uint8_t i = 0; seenAt(i, e); i++) { idLine(line, sizeof(line), e); Serial.println(line); }
}

void sensorPrint() {
    for (uint8_t i = 0; i < VALUE_COUNT; i++) {
        Serial.printf("[READ] %-22s %10.*f %s -> %s/%s\n", VALUES[i].name, VALUES[i].decimals,
                      sensorData.values[i], VALUES[i].unit, config.mqtt_prefix, VALUES[i].key);
    }
}
