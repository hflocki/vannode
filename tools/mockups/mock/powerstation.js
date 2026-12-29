// base: ble
// powerstation-node: same core and web page as the ble-node (ble.js above), only the EcoFlow type.
M.id = 'powerstation';
M.hw = 'esp32s3';
M.chip = 'esp32s3';
M.fw = {name: 'Powerstation Node', dir: 'powerstation'};
M.config.schemas.ecoflow = [
  {k: 'mac', l: 'Powerstation-MAC', t: 'mac', h: 'Über "Suchen" aus der Liste wählen (Name "EF-R35…")'},
  {k: 'auth', l: 'Anmeldung', t: 'select', o: 'Benutzer-ID aus dem EcoFlow-Konto|Lokal binden (ohne Konto)',
   h: 'Lokal binden: der Node meldet die Powerstation einmalig auf sich an. Danach lehnt die EcoFlow-App sie unter Umständen ab, bis die Powerstation zurückgesetzt wird. Mit der Konto-ID bleibt die App nutzbar.'},
  {k: 'user_id', l: 'Benutzer-ID (Konto)', t: 'text', max: 23, h: 'Nur bei "Benutzer-ID aus dem EcoFlow-Konto": die Zahl aus dem Konto, Anleitung in der README'},
  {k: 'bind_id', l: 'Lokale Kennung', t: 'text', max: 19, h: 'Wird beim ersten lokalen Binden erzeugt. Nicht ändern, sonst muss neu gebunden werden.', x: true}];
Object.assign(M.config, {
  version: VERS.ecoflow, device: 'powerstation-node', title: 'Powerstation Node', ha_node: 'camper_ecoflow',
  core: Object.assign({}, M.config.core, {ap_ssid: 'Powerstation-Node-A1B2C3', mqtt_prefix: 'camper/powerstation', node_name: 'powerstation-node'}),
  plugins: [
    P('ecoflow', 'ecoflow', 'Powerstation: EcoFlow Delta 2 / 2 Max', 2, {name: 'Powerstation', mac: MAC(30), auth: 0, user_id: '1234567890123456789', bind_id: ''})],
  types: [{type: 'ecoflow', name: 'Powerstation: EcoFlow Delta 2 / 2 Max', ble: 2}],
  max_devices: 3,
  max_links: 3
});

// Switch / slider state of the example power station (changed by the web UI commands)
M.ef = {ac: true, usb: true, car: false, ac_charging: true, ac_charge_w: 1200, charge_max: 95, discharge_min: 10, backup: false, backup_soc: 50};
const efBaseLive = M.live;
M.live = function (p, t) {
  if (p.type !== 'ecoflow') return efBaseLive.call(M, p, t);
  const e = M.ef;
  const wave = (base, amp, per) => Math.round((base + Math.sin(t / per) * amp) * 100) / 100;
  const solar = Math.round(wave(310, 40, 45));
  const acOut = e.ac ? Math.round(wave(145, 25, 30)) : 0;
  const usb = e.usb ? 18 : 0, car = e.car ? 42 : 0;
  const out = acOut + usb + car + 6, inp = solar;
  const ctrl = [
    {t: 'slider', k: 'charge_max', l: 'Laden bis (%)', v: e.charge_max, min: 50, max: 100},
    {t: 'slider', k: 'discharge_min', l: 'Entladen bis (%)', v: e.discharge_min, min: 0, max: 30},
    {t: 'switch', k: 'ac_charging', l: 'Laden über AC', v: e.ac_charging},
    {t: 'slider', k: 'ac_charge_w', l: 'AC-Ladeleistung (W)', v: e.ac_charge_w, min: 200, max: 2400},
    {t: 'switch', k: 'backup', l: 'Energiereserve', v: e.backup}];
  if (e.backup) ctrl.push({t: 'slider', k: 'backup_soc', l: 'Energiereserve bis (%)', v: e.backup_soc, min: 5, max: 100});
  ctrl.push({t: 'switch', k: 'release', l: 'Bluetooth für App freigeben', v: !!M.released[p.id]});
  return {state: 'Verbunden', ok: true, gauge: {v: 78, unit: '%', label: 'Ladestand', max: 100},
    zones: [{l: 'AC', v: acOut, unit: 'W', k: 'ac', on: e.ac}, {l: 'USB', v: usb, unit: 'W', k: 'usb', on: e.usb},
            {l: '12 V', v: car, unit: 'W', k: 'car', on: e.car}],
    rows: [['Eingang', inp, 'W'], ['Ausgang', out, 'W'], [inp > out ? 'Voll in' : 'Leer in', 2.4, 'h'], ['AC-Eingang', 0, 'W'],
           ['Solar / XT60', solar, 'W'], ['Solar / XT60 2', 0, 'W'], ['Akkuspannung', 51.84, 'V'], ['Akkutemperatur', 24, '°C'],
           ['Wechselrichter', 38, '°C'], ['Zyklen', 41, ''], ['Alter', 1, 's'], ['Seriennummer', 'R351ZEB4ZE000000', ''],
           ['Bluetooth', -64, 'dBm']],
    ctrl};
};
const efBaseRoute = M.route;
M.route = function (path, method, body) {
  if (path === '/api/scan') {
    return {active: true, devices: [
      {mac: MAC(30), name: 'EF-R35A1B2C', rssi: -64, mfg: 'B5B5', uuid: '', age: 1, fits: ['ecoflow'], use: 'Powerstation'},
      {mac: MAC(12), name: 'GVH5075_1A2B', rssi: -83, mfg: '88EC', uuid: '', age: 5, fits: []}]};
  }
  if (path === '/api/cmd') {
    const dev = M.cfg.plugins.find(p => p.id === body.p) || {};
    if (dev.type === 'ecoflow' && body.k in M.ef) {
      const v = M.ef[body.k];
      M.ef[body.k] = typeof v === 'boolean' ? (body.v === 'ON' || body.v === 'true' || body.v === '1') : +body.v;
      return {status: 'ok'};
    }
  }
  return efBaseRoute.call(M, path, method, body);
};
