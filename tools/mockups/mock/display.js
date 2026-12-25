// display-node: wall panel; the web page mirrors it over a WebSocket (t: cfg / v / f / err)
const M = {
  sig: Array.from({length: 40}, (_, i) => Math.round(-108 + i / 4)), aim: 0,
  gone: [],   // devices removed with ✕ on the system page
  id: 'display',
  wsInterval: 2000,
  config: {
    hostname: 'display-node', displayName: 'Camper', apPass: '********', webUser: 'admin', webPass: '********', webAuthMode: 1,
    wifiSsid: 'Camper-WLAN', wifiPass: '********', staticIp: false, ip: '', gateway: '', subnet: '', dns: '',
    mqttHost: '192.168.1.1', mqttPort: 1883, mqttUser: '', mqttPass: '',
    tsOn: true, tsName: '', tsKey: '', ts: {built: true, on: true, code: 4, ip: '100.101.102.103', peers: 3, name: 'display-node', heap: 112},
    prefixSelf: 'camper/display', prefixTank: 'camper/tanklevel', prefixLevel: 'camper/level', prefixHeater: 'camper/heater',
    prefixFan: 'camper/maxxfan', prefixTemp: 'camper/temp', prefixBattery: 'camper/battery', prefixBle: 'camper/tool', prefixBle2: '', prefixBle3: '', prefixAlde: 'camper/alde', prefixIo: 'camper/io', fanPort: 1,
    ntpServer: 'pool.ntp.org', tz: 'CET-1CEST,M3.5.0,M10.5.0/3',
    poOn: true, poClear: true, poPrio: 0, poCat: {temp: 2, heater: 1, bat: 1, water: 3, gas: 1, frost: 1, weather: 1, depart: 1, tile: 3, rule: 3, contact: -3}, poRetry: 300, poExpire: 3600, poToken: '********', poUser: '********', poStatus: 'OK 14:02',
    brightness: 80, dimBrightness: 10, screenTimeout: 120, warnWake: false, dimLogo: true, nightOn: true, nightFrom: 22, nightTo: 7, nightBri: 15,
    wxOn: true, wxLat: '47.6600', wxLon: '9.1750', wxName: 'Stellplatz am See', wxTopic: '', wxGust: 60, wxEvery: 60, wxGustHyst: 10, wnWater: 10, wnGas: 15, wnBat: 20, wnHystPct: 3, wnFrostOn: false, wnFrost: 3, wnHystT: 1, poQuiet: 30, outName: '', fgName: '', fgLimit: 7, awnSrc: '', awnGust: 40, dpOn: true, dpTopic: 'camper/rut', dpDoor: 'camper/door', dpDoorInv: false, dpSpeed: 5, dpSecs: 10, dpCont: true, ovTempSel: '', ovBatSel: '',
    builtin: [true, true, true, true, true, true, true, true, true, true, true, false, false, true, true, true],
    pageNames: ['Home', 'Truma', 'MaxxFan', 'Level', 'Temperatur', 'Batterie', 'Wetter', 'Sensoren', 'Warnungen', 'Licht', 'Schalter', 'Energie', 'Extra', 'Dachhaube', 'Klima', 'Router', 'System'],
    pageIcons: ['', '', '', '', '', '', '', '', '', '', '', '', '', '', '', '', ''],
    navSel: 'heater,temp,actors,light,switch,warn', heaterSrc: 0, rtOn: true, rtHost: '192.168.1.1', rtUser: 'vannode', rtPass: '********', rtLink: '192.168.36.1', rtLog: true, rtSms: false, rtSmsNo: '',
    ovTiles: 'water,gas,heater,lights,heki,switches,temp,bat1,status',
    devNames: {'camper/ble/rvtech': 'Heki vorne', 'camper/ble/rvtech2': 'Heki hinten'},
    webTiles: 'water,grey,gas,pump,heater,fan,heki,heki2,temp,fridge,bat,dev:camper/ble/govee,level,actors,lights,switches',
    fw: VERS.display, mac: '24:0A:C4:00:00:01',
    // In the mockup the device links open the other mockups
    links: [{n: 'Truma', u: 'heater.html'}, {n: 'MaxxFan', u: 'maxxfan.html'}, {n: 'Tanks', u: 'tanklevel.html'},
            {n: 'Level', u: 'level.html'}, {n: 'Temperatur', u: 'temp.html'}, {n: 'Batterie', u: 'battery.html'}]
  },
  pages: {pages: [{name: 'Licht'}],
          tiles: [{name: 'Licht innen', page: 0, type: 1, topic: 'zigbee2mqtt/licht', key: 'state', cmdTopic: 'zigbee2mqtt/licht/set', payloadOn: 'ON', payloadOff: 'OFF'},
                  {name: 'Helligkeit', page: 0, type: 3, topic: 'zigbee2mqtt/licht', key: 'brightness', cmdTopic: 'zigbee2mqtt/licht/set', min: 0, max: 254, step: 1},
                  {name: 'Landstrom', page: 0, type: 0, topic: 'zigbee2mqtt/steckdose', key: 'power', unit: 'W', decimals: 0}]},
  H: {gas: 'ON', el: '1', hvac: 'heat', set: 21, fan: 'eco', wmode: 'eco', room: 18.6, decoke: false, drem: 0},
  AC: {mode: 'off', set: 22, temp: 26.4},
  T: {t0: 'ON', t1: '180', t2: '0'},
  awake: true, bri: 80, night: false, mqTest: 0, finderOn: false, awn: 0,
  sensors: {zbBase: 'camper/zigbee/data', bleBase: 'camper/OMG/BTtoMQTT', tempDiv: 10, humDiv: 1, devices: [
    {name: 'Küche', bus: 0, kind: 1, addr: '0x00158d0000000001', alt: '1a01', icon: '', warn: false, show: 3},
    {name: 'Heki', bus: 0, kind: 0, addr: '0x00158d0000000002', alt: '1a02', icon: 'door', warn: false, show: 6},
    {name: 'Bullauge vorn', bus: 0, kind: 0, addr: '0x00158d0000000003', alt: '1a03', icon: 'door', warn: true, show: 6},
    {name: 'Govee Außen', bus: 1, kind: 1, addr: 'A4C1380000AA', icon: '', warn: false, show: 8},
    {name: 'LED Eingang', bus: 0, kind: 2, addr: '0xa4c1380000000004', icon: '', warn: false, show: 16},
    {name: 'Steckdose Kühlbox', bus: 0, kind: 3, addr: '0xa4c1380000000005', icon: '', warn: false, show: 32}]},
  rules: {rules: [{name: 'Eingangslicht', on: true, inTopic: 'camper/door', inKey: 'Door.state', cond: 0, inVal: 'open',
    outTopic: 'camper/zigbee/led_eingang/set', onPayload: '{"state":"ON"}', offPayload: '{"state":"OFF"}', offDelay: 10,
    onlyOwn: true, when: 2, from: '19:00', to: '07:00', icon: 'door', warn: false}]},
  cfgMsg() {
    const c = M.cfg;
    return {t: 'cfg', fw: c.fw, host: c.hostname, name: c.displayName, links: c.links, ap: false, setup: false,
            builtin: c.builtin, ovTiles: c.ovTiles, webTiles: c.webTiles, ovTempSel: c.ovTempSel, ovBatSel: c.ovBatSel, pageNames: c.pageNames, navSel: c.navSel, heaterSrc: c.heaterSrc, rtOn: true, rtHost: c.rtHost, rtLink: c.rtLink, rtLog: c.rtLog, pageIcons: c.pageIcons, pages: M.pages.pages.map(p => p.name),
            tiles: M.pages.tiles.map(t => Object.assign({n: t.name, p: t.page, y: t.type, u: t.unit || ''},
              t.type === 1 ? {son: t.stateOn || 'ON'} : {}, t.type === 3 ? {min: t.min, max: t.max, step: t.step} : {}))};
  },
  wxMsg() {
    const c = M.cfg, now = Math.floor(Date.now() / 1000);
    if (!c.wxOn) return {t: 'wx', w: {on: false, status: 'Wetter aus', name: c.wxName, warn: ''}};
    const g = 41, warn = c.wxGust > 0 && g >= c.wxGust ? 'Wind: Böen bis ' + g + ' km/h' : '';
    return {t: 'wx', w: {on: true, status: 'Stand ' + new Date().toTimeString().slice(0, 5), name: c.wxName, warn,
      lat: +c.wxLat, lon: +c.wxLon, gps: !!c.wxTopic, place: c.wxTopic ? 'Konstanz' : '', t: 13.2, f: 11.4, h: 71, w: 24, g, dir: 'W', c: 2, day: true, txt: 'Teils bewölkt', rn: 0.2, pn: 35, at: now,
      d: [{c: 2, hi: 14, lo: 7, r: 0.8, p: 40, g: 45}, {c: 63, hi: 12, lo: 6, r: 6.4, p: 90, g: 52},
          {c: 3, hi: 11, lo: 5, r: 1.2, p: 45, g: 38}, {c: 0, hi: 15, lo: 4, r: 0, p: 5, g: 20}]}};
  },
  // BLE plugin devices as the display learns them from the discovery of the BLE nodes:
  // entity [key, value, kind (0 sensor 1 binary 2 switch 3 select 4 button 5 cover), name, unit, options, flags (1 diag 2 config 4 hidden 8 measure)]
  BD: [
    {id: 'camper/ble/fridge', p: 'fridge', m: 'WCS Kühlschrank', e: [
      ['temp1', '4.5', 0, 'Ist-Temperatur Kühlen', '°C', '', 8], ['temp2', '-16.0', 0, 'Ist-Temperatur Gefrieren', '°C', '', 8],
      ['set1', '4', 0, 'Soll-Temperatur Kühlen', '°C', '', 0], ['set2', '-18', 0, 'Soll-Temperatur Gefrieren', '°C', '', 0],
      ['fan', 'ON', 2, 'Umluft', '', '', 0], ['night', 'OFF', 2, 'Nachtmodus', '', '', 0], ['quick1', 'OFF', 2, 'Schnellkühlen Kühlen', '', '', 0],
      ['power', 'ON', 2, 'Power Gesamt', '', '', 0], ['target1', '4', 3, 'Soll Kühlen einstellen', '', '2|3|4|5|6|7|8', 0],
      ['target2', '-18', 3, 'Soll Gefrieren einstellen', '', '-22|-20|-18|-16|-14', 0], ['voltage', '13.2', 0, 'Spannung', 'V', '', 8],
      ['error', 'Kein Fehler', 0, 'Fehler', '', '', 0], ['connected', 'ON', 1, 'Verbindung', '', '', 1]]},
    {id: 'camper/ble/rvtech', p: 'rvtech', m: 'Dachhaube', e: [['cover', 'open', 5, 'Dachhaube', '', '', 0], ['connected', 'ON', 1, 'Verbindung', '', '', 1]]},
    {id: 'camper/ble/rvtech2', p: 'rvtech2', m: 'Dachhaube 2', e: [['cover', 'closed', 5, 'Dachhaube', '', '', 0], ['connected', 'ON', 1, 'Verbindung', '', '', 1]]},
    {id: 'camper/ble/wipro', p: 'wipro', m: 'WiPro III', e: [['armed', 'OFF', 2, 'Scharf', '', '', 0], ['reason', 'Kein Alarm', 0, 'Alarmgrund', '', '', 0],
      ['open', '-', 0, 'Offene Kontakte', '', '', 0], ['connected', 'ON', 1, 'Verbindung', '', '', 1]]},
    {id: 'camper/ble/govee', p: 'govee', m: 'Govee H5075', e: [['temperature', '8.6', 0, 'Temperatur', '°C', '', 8], ['humidity', '81', 0, 'Luftfeuchte', '%', '', 8],
      ['battery', '100', 0, 'Batterie', '%', '', 9]]}],
  bdMsg(meta) {
    const names = M.cfg.devNames || {};
    return {t: 'bd', m: meta ? 1 : 0, l: M.BD.map(d => Object.assign({id: d.id, on: true, e: meta ? d.e : d.e.map(e => [e[0], e[1]])},
      meta ? {p: d.p, m: d.m, n: names[d.id] || d.m} : {}))};
  },
  wsOpen(emit) { emit(M.cfgMsg()); emit(M.wxMsg()); emit(M.bdMsg(true)); M.emit = emit; },
  state() {
    const t = (Date.now() - M.t0) / 1000, H = M.H;
    if (H.hvac === 'heat' && H.room < H.set) H.room = Math.min(H.set, H.room + 0.05);
    else if (H.hvac !== 'heat') H.room = Math.max(14, H.room - 0.02);
    if (H.decoke) { H.drem = Math.max(0, H.drem - 1 / 30); if (!H.drem) H.decoke = false; }
    const pitch = 1.2 * Math.cos(t / 25), roll = -0.7 * Math.sin(t / 18);
    const charging = Math.floor(t / 120) % 2 === 0;
    const d = {
      tank_status: 'online', water_pct: (68 - t / 60).toFixed(0), water_l: (68 - t / 60).toFixed(1), grey_pct: '35', grey_l: '28.0',
      gas_status: 'online', gas_pct: '57', gas_l: '6.3', gas_bat: '88',
      lvl_status: 'online', lvl_pitch: pitch.toFixed(2), lvl_roll: roll.toFixed(2),
      lvl_ok: Math.abs(pitch) <= 0.5 && Math.abs(roll) <= 0.5 ? 'ON' : 'OFF', lvl_tol: '0.5',
      lvl_fl: Math.max(0, -pitch * 3 - roll * 1.4).toFixed(1), lvl_fr: Math.max(0, -pitch * 3 + roll * 1.4).toFixed(1),
      lvl_rl: Math.max(0, pitch * 3 - roll * 1.4).toFixed(1), lvl_rr: Math.max(0, pitch * 3 + roll * 1.4).toFixed(1),
      heat_status: 'online', heat_alive: 'ON', heat_room: H.room.toFixed(1), heat_set: String(H.set), heat_hvac: H.hvac,
      heat_action: H.hvac === 'heat' && H.room < H.set ? 'heating' : 'idle', heat_fan: H.fan, heat_wmode: H.wmode,
      ac_mode: M.AC.mode, ac_set: String(M.AC.set), ac_temp: M.AC.temp.toFixed(1), ac_online: 'ON',
      ac_action: M.AC.mode === 'off' ? 'off' : M.AC.mode === 'fan_only' ? 'fan' : M.AC.temp > M.AC.set ? 'cooling' : 'idle',
      heat_water: H.wmode === 'off' ? '18' : '42', heat_op: H.hvac === 'heat' ? 'on' : 'off', heat_err: '0', heat_errflag: 'OFF',
      heat_decoke: H.decoke ? 'ON' : 'OFF', heat_drem: String(Math.ceil(H.drem)),
      fan_status: 'online', fan_hold: 'OFF', fan_led: 'ON',
      tb_status: 'online', heki_cover: 'open', heki_pos: '40', heki_rep: '40', heki_conn: 'ON',
      tb2_status: 'online', heki2_cover: 'closed', heki2_pos: '0', heki2_rep: '0', heki2_conn: 'ON',
      wp_armed: 'OFF', wp_reason: 'Kein Alarm', wp_open: '-', wp_conn: 'ON',
      fr_t1: '4.5', fr_t2: '-16', fr_s1: '4', fr_s2: '-18', fr_err: '0', fr_conn: 'ON',
      pu_run: 'OFF', pu_en: 'ON', pu_pres: '2.4', pu_conn: 'ON', sh_out: 'ON', sh_pow: '42', sh_conn: 'ON',
      tp_warn: 'OFF', tp_text: '', ob_run: 'OFF', ob_fuel: '63', ob_adb: '80', ob_speed: '0', ob_conn: 'ON',
      temp_status: 'online',
      temp_list: JSON.stringify([{id: 'temp1', name: 'Kühlschrank', t: 5.1 + Math.sin(t / 40) * 0.4, alarm: 0},
                                 {id: 'temp2', name: 'Gefrierfach', t: -17.9, alarm: 0},
                                 {id: 'temp3', name: 'Innenraum', t: H.room - 0.4, alarm: 0}]),
      temp_alarm: '',
      bat_status: 'online',
      bat_list: JSON.stringify([
        {name: 'Aufbau', ok: true, soc: 74, v: 13.3, w: charging ? 90 : -45, rt: charging ? null : 1960, st: '', p: charging, pt: charging ? 'Ladezustand zu hoch (Stufe 1)' : ''},
        {name: 'Starter', ok: true, soc: 82, v: 12.6, w: null, rt: null, st: 'Normal', p: false}]),
      t0: M.T.t0, t1: M.T.t1, t2: (charging ? 0 : 1650 + Math.round(Math.sin(t / 5) * 40)).toString()
    };
    if (M.cfg.heaterSrc === 2) Object.assign(d, {heat_fan: '', heat_op: '', al_gas: H.gas, al_el: H.el, al_mains: 'ON', al_out: '4.3', al_msg: ''});
    // router page: the signal history runs, faster after "Start"
    M.sig.push(Math.round(-98 + 6 * Math.sin(t / 30) + 2 * Math.random()));
    if (M.sig.length > 60) M.sig.shift();
    const aim = Math.max(0, Math.round((M.aim - Date.now()) / 1000));
    const rt = {on: true, ok: true, age: 4, model: 'RUTX50', fw: 'RUTX_R_00.07.26.4', inet: true, inetKnown: true, sig: M.sig,
      mob: {id: '2-1', sim: 1, sims: 2, op: 'Telekom', mcc: '262', cc: 'DE', roam: false, net: 'LTE', band: 'B20', conn: 'Connected', rsrp: M.sig[M.sig.length - 1], sinr: 9},
      ifs: [{id: 'ifWan', n: 'WLAN-Uplink', sim: 0, wan: true, en: true, fo: 'offline'}, {id: 'mob1s1a1', n: 'mob1s1a1', sim: 1, wan: true, en: true, fo: 'online'}],
      portal: true, day: 412e6, month: 6.1e9, lim: [{n: 'SIM 1', used: 3.2e9, lim: 10e9}],
      gps: {lat: 47.66, lon: 9.175, spd: 0, fix: 1, sats: 9, age: 4}, auto: {on: true, save: true, mode: 0, pref: 'ifWan', prefOk: false, need: true},
      park: {lat: 47.66, lon: 9.175, t: Math.floor(Date.now() / 1000) - 7200, n: 'Beispielort'}};
    if (aim) rt.aim = aim;
    const door = Math.floor(t / 20) % 3 === 0;
    const sen = [{n: 'Küche', k: 1, b: 0, t: 19.4, h: 54, bat: 87, age: 40, i: '', sh: 3},
      {n: 'Heki', k: 0, b: 0, o: door ? 1 : 0, bat: 92, age: 12, i: 'door', sh: 6},
      {n: 'Bullauge vorn', k: 0, b: 0, o: 1, bat: 65, age: 300, i: 'door', sh: 6},
      {n: 'Govee Außen', k: 1, b: 1, t: 8.6, h: 81, bat: 100, age: 8, i: '', sh: 8},
      {n: 'LED Eingang', k: 2, b: 0, o: door ? 1 : 0, lv: 180, col: '#ff8000', age: 20, i: '', sh: 16},
      {n: 'Steckdose Kühlbox', k: 3, b: 0, o: 1, age: 30, i: '', sh: 32}];
    return {t: 'v', d, s: {rt, wifi: true, rssi: -52, mqtt: true, ip: '192.168.1.17', bri: M.bri, night: M.night, finder: M.finderOn, awake: M.awake, ind: [], open: door ? 2 : 1, sen, awn: M.awn, awnSw: true, dp: {drv: false, gps: true, spd: 0, it: [{n: 'Tür', s: 'zu', ok: 1}, {n: 'Markise', s: M.awn === 1 ? 'ausgefahren' : 'eingefahren', ok: M.awn === 1 ? 0 : 1}, {n: 'Heki', s: door ? 'offen' : 'zu', ok: door ? 0 : 1}]}, outd: {n: 'Außen', t: 6.4, h: 81, st: false}}};
  },
  wsCmd(o) {
    const H = M.H;
    if (o.c === 'heat') {
      if (o.k === 'hvac_mode') H.hvac = o.v;
      else if (o.k === 'room_setpoint') H.set = +o.v;
      else if (o.k === 'fan_mode') H.fan = o.v;
      else if (o.k === 'water_mode') H.wmode = o.v;
      else if (o.k === 'gas') H.gas = o.v;
      else if (o.k === 'el_level') H.el = o.v;
      else if (o.k === 'decoke') { H.decoke = o.v === 'ON'; H.drem = H.decoke ? 30 : 0; }
      else if (o.k === 'aircon_mode') M.AC.mode = o.v;
      else if (o.k === 'aircon_setpoint') M.AC.set = +o.v;
    } else if (o.c === 'rt') {
      if (o.k === 'aim') M.aim = Date.now() + o.v * 60000;
    } else if (o.c === 'tile') {
      if (o.i === 0 && o.v === 'toggle') M.T.t0 = M.T.t0 === 'ON' ? 'OFF' : 'ON';
      else if (o.i === 1) M.T.t1 = String(o.v);
    } else if (o.c === 'bri') M.bri = +o.v;
    else if (o.c === 'screen') M.awake = o.v !== 'off';
    else if (o.c === 'night') M.night = o.v === 'on';
    else if (o.c === 'awning') M.awn = M.awn === 1 ? 0 : 1;
    else if (o.c === 'devdel') M.gone.push(o.v);
    else if (o.c === 'dev') {   // BLE plugin device: switch, select, button
      const d = M.BD[o.i], e = d && d.e.find(x => x[0] === o.k);
      if (e && e[2] !== 4) e[1] = o.v;
      return M.bdMsg(false);
    }
    else if (o.c === 'finder') {
      M.finderOn = !!o.on;
      return {t: 'f', on: M.finderOn, filter: o.f || '', l: M.finderOn ? [
        ['zigbee2mqtt/licht', '{"state":"' + M.T.t0 + '","brightness":' + M.T.t1 + '}'],
        ['zigbee2mqtt/tuer', '{"contact":true,"battery":97}'],
        ['zigbee2mqtt/steckdose', '{"power":0,"energy":12.4}']] : []};
    }
    return null;
  },
  route(path, method, body) {
    if (path === '/api/settings' && method === 'GET') return M.cfg;
    if (path === '/api/settings') {
      const b = Object.assign({}, body);
      for (const k of Object.keys(b)) if (/pass|token|user/i.test(k) && k !== 'webUser' && k !== 'mqttUser') delete b[k];
      M.save(b);
      if (M.emit) setTimeout(() => { M.emit(M.cfgMsg()); M.emit(M.wxMsg()); M.emit(M.bdMsg(true)); }, 300);
      return {ok: true, msg: 'Gespeichert'}; }
    if (path === '/api/pages' && method === 'GET') return M.pages;
    if (path === '/api/sensors' && method === 'GET') return M.sensors;
    if (path === '/api/sensors') { M.sensors = body; return {ok: true, msg: 'Sensoren gespeichert'}; }
    if (path === '/api/router/scan') return {st: 2, l: [{n: 'Campingplatz-Gast', b: '2.4 GHz', s: -61, c: 6}, {n: 'Seeblick-WLAN', b: '5 GHz', s: -70, c: 44, e: true}]};
    if (path === '/api/router/stops') return 'Datum;Uhrzeit;Ort;Land;Breite;Länge;Karte\r\n2026-10-02;17:40;Beispielort;DE;47.66000;9.17500;\r\n2026-10-04;16:05;Musterdorf;AT;47.40000;9.74000;\r\n';
    if (path === '/api/mem') return {if: 121 * 1024, ib: 55 * 1024, im: 88 * 1024, it: 318 * 1024, pf: 5.1 * 1048576, pt: 8 * 1048576};
    if (path === '/api/devices') {
      const up = Math.floor((Date.now() - M.t0) / 1000);
      const D = (id, n, v, rssi, base, hw) => ({id, n, on: 1, v, hw, ip: '192.168.8.' + (20 + id.length), rssi, up: base + up, rst: 'power on', age: 20});
      return [D('display', 'Display', VERS.display, -52, 86400, 'esp32s3'), D('heater', 'Heizung', VERS.heater, -63, 7200, 'esp32'), D('level', 'Level', '2.10.0', -58, 3600, 'esp32s3'),
              D('maxxfan', 'Dachlüfter', VERS.maxxfan, -66, 7100, 'esp32c3'), D('tanklevel', 'Tanks', VERS.tanklevel, -61, 90000, 'esp32c3'), D('temp', 'Temperatur', VERS.temp, -70, 4000, 'esp32c3'),
              D('battery', 'Batterien', VERS.battery, -55, 5400, 'atoms3'), D('ble', 'BLE-Node', VERS.ble, -60, 5300, 'esp32c3'), {id: 'pocket', n: 'Pocket-Node', on: 0, v: VERS.pocket, ip: '192.168.8.40', rssi: -71, up: 600, rst: 'deep sleep', age: 900},
              // left-overs of old firmware on the broker (removable with ✕)
              {id: 'gaslevel', n: 'gaslevel', on: 1}, {id: 'truma', n: 'Heizung (truma)', on: 0}].filter(d => !M.gone.includes(d.id))
              .map(d => d.id === 'heater' ? Object.assign(d, {n: M.gone.includes('truma') ? 'Heizung' : 'Heizung (heater)'}) : d);
    }
    if (path === '/api/sensors/unknown') return [{bus: 0, addr: '00158d0000000009', ago: 25}, {bus: 1, addr: 'A4C1380000BB', ago: 70}];
    if (path === '/api/rules' && method === 'GET') return M.rules;
    if (path === '/api/rules') { M.rules = body; return {ok: true, msg: 'Automationen gespeichert'}; }
    if (path === '/api/rules/state') {
      const door = Math.floor((Date.now() - M.t0) / 20000) % 3 === 0;
      return M.rules.rules.map((r, i) => i === 0 ? {known: true, active: door, owned: door, allowed: true, last: door ? 'an 19:42' : 'aus 19:40'} : {known: false, active: false, owned: false, allowed: true, last: ''});
    }
    if (path === '/api/pages') { M.pages = body; return {ok: true, msg: 'Seiten gespeichert'}; }
    if (path === '/api/tailscale/logout') return {ok: true, msg: 'Abgemeldet, Neustart ...', reboot: true};
    if (path === '/api/tailscale') return M.cfg.ts || {built: true, on: false, code: -1};
    if (path === '/api/scan') return {running: false, nets: [{ssid: 'Camper-WLAN', rssi: -48}, {ssid: 'Campingplatz-Gast', rssi: -77}]};
    if (path === '/api/pushover/test') { M.save({poStatus: 'OK ' + new Date().toTimeString().slice(0, 5)}); return {ok: true, msg: 'Testnachricht wird gesendet'}; }
    if (path === '/api/history') {
      // 24 h of sample data: fridge cycling, freezer, room with a day curve, battery discharging at night
      const n = 288, step = 300, last = Math.floor(Date.now() / 1000);
      const S = (name, k, f) => ({n: name, k, v: Array.from({length: n}, (_, i) => Math.round(f(i) * 10) / 10)});
      return {step, last, n, s: [
        S('Kühlschrank', 't', i => 5 + Math.sin(i / 6) * 0.8 + (i > 200 && i < 215 ? 3 : 0)),
        S('Gefrierfach', 't', i => -18 + Math.sin(i / 9) * 0.6),
        S('Innenraum', 't', i => 17 + 4 * Math.sin((i - 60) / n * 2 * Math.PI)),
        S('Aufbau', 'b', i => i < 120 ? 95 - i * 0.25 : i < 200 ? 65 - (i - 120) * 0.1 : Math.min(100, 57 + (i - 200) * 0.6)),
        S('Starter', 'v', i => 12.6 + (i > 210 && i < 260 ? 1.6 : 0) - i * 0.0005)]};
    }
    if (path === '/update') return {ok: true, msg: 'Update ok – Neustart (simuliert)'};
    if (path === '/api/mqtttest') { M.mqTest = Date.now(); M.mqHost = body.host; return {ok: true, msg: 'Teste die Verbindung ...'}; }
    if (path === '/api/mqtttest/state') return Date.now() - M.mqTest < 1500 ? {st: 1, msg: 'Teste ...'} : M.mqHost ? {st: 2, msg: 'Verbunden mit ' + M.mqHost + ':1883.'} : {st: 3, msg: 'Keine Broker-Adresse eingetragen.'};
    if (path === '/api/reboot' || path === '/api/factory') return {ok: true, msg: 'Neustart (simuliert)'};
  }
};
