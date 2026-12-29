// inetx-node: heater values of a Truma iNet X panel (here: Truma Combi), display only
const M = {
  id: 'inetx',
  chip: 'esp32',
  config: {
    version: VERS.inetx, name: 'iNet X Node', hostname: 'inetx-node', reset_reason: 'Einschalten',
    wifi_ssid: 'Camper-WLAN', wifi_tx_power: 70, ap_ssid: 'iNetX-Node-A1B2C3', ap_always: false,
    mqtt_server: '192.168.1.1', mqtt_port: 1883, mqtt_user: '', mqtt_prefix: 'camper/inetx', web_user: 'admin',
    heater_prefix: 'camper/heater', debug: true
  },
  fw: {name: 'iNetX-Node', dir: 'inetx'},
  log: ['0:00:00.412 [INETX] Bluetooth started, bonds 1',
        '0:00:03.120 [INETX] Connected to 4d:6b:5f:62:51:68, MTU 247, RSSI -67',
        '0:00:04.815 [VAL] 0201 RoomClimate.Temp = 196'],
  route(path, method, b, q) {
    if (path === '/api/inetx') return M.panel();
    if (path === '/api/inetx_pair') { M.pairUntil = Date.now() + 180000; return {status: 'ok'}; }
    if (path === '/api/inetx_forget') return {status: 'ok'};
    if (path === '/api/log') return M.log.join('\n') + '\n';
    if (path === '/api/log_clear') { M.log = []; return {status: 'ok'}; }
  },
  panel() {
    const pairing = Math.max(0, Math.round(((M.pairUntil || 0) - Date.now()) / 1000));
    return {state: pairing ? 'Koppeln (Panel im Kopplungsmodus?)' : 'Verbunden', ready: true, bonds: 1, pairing,
            peer: '4d:6b:5f:62:51:68', rssi: -67, rx: 40 + M.up(), tx: 31, refused: 0, commands: 0, connects: 1, last_rx: 3,
            addr: '0502', heater: '0201', supplier: 'Truma', dropped: 0};
  },
  state() {
    const t = (Date.now() - M.t0) / 1000;
    const w = (base, amp, per) => (base + Math.sin(t / per) * amp).toFixed(1);
    const vals = [
      ['alive', 'Panel verbunden', '', 'ON'], ['heater_name', 'Heizung', '', 'Combi 4'],
      ['hvac_mode', 'Raumheizung', '', 'heat'], ['hvac_action', 'Zustand', '', 'heating'],
      ['current_temp_room', 'Raumtemperatur', '°C', w(19.6, 0.3, 60)], ['room_setpoint', 'Sollwert', '°C', '21.0'],
      ['fan_mode', 'Heizstufe', '', 'eco'], ['fan_level', 'Lüfterstufe', '', '3'],
      ['current_temp_water', 'Wassertemperatur', '°C', w(41, 1, 90)], ['water_mode', 'Warmwasser', '', 'eco'],
      ['target_temp_water', 'Warmwasser Ziel', '°C', '40'], ['water_fast', 'Warmwasser schnell', '', 'OFF'],
      ['energy_mix', 'Energieart', '', 'gas'], ['gas_enabled', 'Gas / Diesel erlaubt', '', 'ON'],
      ['el_power_level', 'Heizstab', 'W', '0'], ['mains', '230 V', '', 'OFF'], ['outdoor_temp', 'Außentemperatur', '°C', ''],
      ['heater_error', 'Störung', '', 'OFF'], ['error_code', 'Störungscode', '', '0'], ['no_heat_source', 'Keine Wärmequelle an', '', 'OFF'],
      ['target_temp_room', 'Raum-Ziel (0 = aus)', '°C', '21'], ['source', 'Quelle', '', 'inetx']];
    return {values: vals.map(([key, name, unit, v]) => ({key, name, unit, v})), ok: true, age: 0, inetx: M.panel(),
            wifi: 'Verbunden', rssi: -61, mqtt: true, uptime: M.up(), heap: 168000, wifi_drops: 0, wifi_reason: '--'};
  }
};
