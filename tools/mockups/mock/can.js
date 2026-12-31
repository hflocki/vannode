// can-node: vehicle data from the body CAN bus, read only
const M = {
  id: 'can',
  config: {
    version: VERS.can, name: 'CAN Node', hostname: 'can-node', reset_reason: 'Einschalten',
    wifi_ssid: 'Camper-WLAN', ap_ssid: 'CAN-Node-A1B2C3', wifi_tx_power: 70, ap_always: false,
    mqtt_server: '192.168.1.1', mqtt_port: 1883, mqtt_user: '', mqtt_prefix: 'camper/can', web_user: 'admin',
    interval: 5, rx_pin: 4, rx_pin_def: 4},
  fw: {name: 'CAN-Node', dir: 'can'},
  can() {
    const t = (Date.now() - M.t0) / 1000;
    return {state: 2, text: 'Verbunden', rate: 50, frames: 18400 + Math.floor(t * 95), known: 9100 + Math.floor(t * 47), ids: 33, age: 0};
  },
  route(path) {
    if (path === '/api/can') return {can: M.can(), list: ['08014000 214 40000000', '06214000 846 200400000000003F', '0C054003 212 0630DD4F84D40000',
      '04394000 2140 00000000', '04214001 3650 0000008200000000', '063D4000 424 6A55000000000000', '02214000 902 006800000000']};
  },
  state() {
    const v = [['bus', 'Fahrzeug-Bus wach', '', 0, 1, 1], ['ignition', 'Zündung', '', 0, 1, 1], ['engine', 'Motor läuft', '', 0, 0, 1],
      ['speed', 'Geschwindigkeit', 'km/h', 0, 0], ['rpm', 'Drehzahl', 'rpm', 0, 0], ['odometer', 'Kilometerstand', 'km', 0, 56655],
      ['range', 'Reichweite', 'km', 0, 540], ['fuel', 'Tank', '%', 0, 63], ['consumption', 'Verbrauch', 'l/100km', 1, 9.8],
      ['coolant', 'Kühlwasser', '°C', 0, 74], ['outside', 'Außentemperatur', '°C', 1, 13], ['voltage', 'Bordspannung (etwa)', 'V', 1, 12.6],
      ['oil_km', 'Ölwechsel in', 'km', 0, 21400], ['service_km', 'Service in', 'km', 0, 18250],
      ['handbrake', 'Handbremse', '', 0, 1, 1], ['reverse', 'Rückwärtsgang', '', 0, 0, 1], ['door_driver', 'Fahrertür', '', 0, 1, 1],
      ['door_passenger', 'Beifahrertür', '', 0, 0, 1], ['door_sliding', 'Schiebetür', '', 0, 0, 1], ['door_rear', 'Hecktüren', '', 0, 0, 1],
      ['belt_open', 'Fahrergurt offen', '', 0, 1, 1], ['low_beam', 'Abblendlicht', '', 0, 1, 1], ['high_beam', 'Fernlicht', '', 0, 0, 1],
      ['rear_fog', 'Nebelschlussleuchte', '', 0, 0, 1], ['indicator', 'Blinker', '', 0, 0]];
    return {values: v.map(([key, name, unit, dec, val, bin]) => ({key, name, unit, dec, v: val, ...(bin ? {bin: true} : {})})), ok: true, age: 0,
      can: M.can(), wifi: 'Verbunden', mqtt: true, rssi: -61, uptime: M.up(), heap: 182000, wifi_drops: 0, wifi_reason: ''};
  }
};
