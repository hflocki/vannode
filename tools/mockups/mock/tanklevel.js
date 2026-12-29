// tanklevel-node: fresh/grey water and toilet tank (ADC) and gas bottle (BLE)
const M = {
  id: 'tanklevel',
  config: {
    version: VERS.tanklevel, reset_reason: 'Einschalten', wifi_ssid: 'Camper-WLAN', ap_ssid: 'Tank-Node-A1B2C3',
    wifi_tx_power: 70, ap_always: false, mqtt_server: '192.168.1.1', mqtt_port: 1883, mqtt_user: '',
    mqtt_prefix: 'camper/tanklevel', web_user: 'admin',
    water_enabled: true, grey_enabled: true, black_enabled: true, gas_enabled: true,
    tank_size: 100, calib: [{v: 0.12, l: 0}, {v: 0.9, l: 30}, {v: 1.7, l: 65}, {v: 2.45, l: 100}],
    grey_tank_size: 80, grey_calib: [{v: 0.1, l: 0}, {v: 2.4, l: 100}], grey_type: 1, fresh_type: 0,
    black_tank_size: 10, black_calib: [{v: 0.05, l: 0}, {v: 2.3, l: 100}], black_type: 3, black_warn: 80,
    ss_mac: '', ss_channel: 1, ss_empty: 0, ss_full: 0, grey_ss_mac: '60:8A:10:00:2C:D6', grey_ss_channel: 2, grey_ss_empty: 0, grey_ss_full: 0,
    sim_mac: '7C:DF:A1:00:12:34', sim_key_set: false, grey_sim_mac: '', grey_sim_key_set: false, black_sim_mac: '', black_sim_key_set: false,
    sensor_mac: 'AA:BB:CC:11:22:33', capacity: 11, fill_stop_on: true, fill_stop: 80,
    gas_type: 0, lpg_propane: 100, mopeka_empty_mm: 38, mopeka_full_mm: 366,
    sensor_def: {model: 'Beispiel-Gassensor', source: 0, company: 'FFFF', uuid: '', level_offset: 2, level_len: 1,
                 battery: true, battery_offset: 1, battery_len: 1}
  },
  filter: {water: true, grey: false, black: true},
  route(path, method, body, q) {
    if (path === '/api/filter') {
      const k = ['grey', 'black'].includes(q.get('tank')) ? q.get('tank') : 'water';
      M.filter[k] = !M.filter[k];
      return {filter: M.filter[k] ? 'ON' : 'OFF'};
    }
    if (path === '/api/scan') return {devices: [
      {mac: 'AA:BB:CC:11:22:33', name: 'Gassensor', mfg: 'FFFF', rssi: -71},
      {mac: 'C4:7C:8D:6A:12:34', name: '', mfg: '0059', rssi: -80},
      {mac: '60:8A:10:00:2C:D6', name: 'SSBT2CD6', mfg: '', rssi: -74, ss: true},
      {mac: '7C:DF:A1:00:12:34', name: 'STR1-1234', mfg: '', rssi: -66, sim: true},
      {mac: '5A:01:23:45:67:89', name: 'Kühlbox', svc: '0000fe95', rssi: -88}]};
    if (path === '/api/ss_release') return {released: false};
  },
  tank(pct, size, calib) {
    const l = pct / 100 * size;
    // voltage from the calibration table (percent of size -> volt), linear between points
    const pts = calib.slice().sort((a, b) => a.l - b.l);
    let v = pts.length ? pts[0].v : 0;
    for (let i = 1; i < pts.length; i++) {
      const a = pts[i - 1], b = pts[i];
      const la = a.l / 100 * size, lb = b.l / 100 * size;
      if (l >= la && l <= lb) { v = a.v + (b.v - a.v) * (l - la) / Math.max(0.001, lb - la); break; }
      if (l > lb) v = b.v;
    }
    return {percent: pct, liters: l, voltage: v};
  },
  state() {
    const t = (Date.now() - M.t0) / 1000, c = M.cfg;
    const wp = Math.max(0, 68 - t / 60);           // fresh water slowly used
    const gp = Math.min(95, 31 + t / 120);          // grey water slowly fills
    const w = Object.assign(M.tank(wp, c.tank_size, c.calib), {filter: M.filter.water});
    const g = Object.assign(M.tank(gp, c.grey_tank_size, c.grey_calib), {filter: M.filter.grey});
    const bp = Math.min(98, 42 + t / 90);          // toilet tank slowly fills
    const b = Object.assign(M.tank(bp, c.black_tank_size, c.black_calib), {filter: M.filter.black});
    // SuperSense as sender: raw value instead of the voltage (liters = raw * factor)
    // SuperSense box: raw value of the tank's sensor (2475 = 100 %) instead of the voltage
    const ss = (o, ch) => {
      const raw = Math.round(o.percent * 24.75);
      const box = [1820, -1, -1, -1];
      box[(ch || 1) - 1] = raw;
      const bcd = box.map(v => v < 0 ? '99 99' : String(v).padStart(4, '0').replace(/(..)(..)/, '$1 $2')).join(' ');
      Object.assign(o, {voltage: raw, ss: {state: 'OK', has_data: true, raw, box, temp: 8.5, rssi: -74, age: Math.floor(t % 20),
        hex: bcd, released: false}});
    };
    if (c.fresh_type === 2) ss(w, c.ss_channel);
    if (c.grey_type === 2) ss(g, c.grey_ss_channel);
    // Simarine radar sensor over Bluetooth: sends the finished level
    [[w, c.fresh_type, c.tank_size, 1], [g, c.grey_type, c.grey_tank_size, 2], [b, c.black_type, c.black_tank_size, 3]].forEach(([o, type, size, kind]) => {
      if (type === 4) o.sim = {state: 'OK', name: 'STR1-1234', mode: 4, raw: Math.round(o.percent * 10) / 10, volume: size, type: kind, rssi: -66, age: Math.floor(t % 3)};
    });
    const level = 57;
    return {
      water: w, grey: g, black: b,
      gas: {ble_state: 'OK', has_data: true, level, content: level / 100 * c.capacity, raw: level, ble_rssi: -71,
            battery: 88, mm: null, quality: null, temp: null, age: Math.floor(t % 30), scanning: true,
            adv_count: 1200 + Math.floor(t * 2), raw_hex: '0158390000'},
      wifi: 'Verbunden', mqtt: true, rssi: -58, uptime: M.up(), wifi_drops: 0, wifi_reason: '-'
    };
  }
};
