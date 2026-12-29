// Mockup runtime: replaces the device API (fetch, WebSocket, upload) with a simulation.
// The device script before this one defines M = {config, state(), route(), wsCmd(), wsOpen()}.
(function () {
  const KEY = 'mock:' + (M.id || location.pathname);
  // Settings survive the "restart" reload of the page (per browser tab only).
  let saved = {};
  try { saved = JSON.parse(sessionStorage.getItem(KEY) || '{}'); } catch (e) {}
  M.cfg = Object.assign({}, M.config, saved);
  M.save = function (patch) {
    Object.assign(M.cfg, patch);
    Object.assign(saved, patch);
    try { sessionStorage.setItem(KEY, JSON.stringify(saved)); } catch (e) {}
  };
  M.t0 = Date.now();
  M.up = () => (M.uptime0 || 93780) + Math.floor((Date.now() - M.t0) / 1000);

  const json = (o, status) => Promise.resolve(new Response(typeof o === 'string' ? o : JSON.stringify(o),
    { status: status || 200, headers: { 'Content-Type': typeof o === 'string' ? 'text/plain' : 'application/json' } }));
  function bodyOf(opt) {
    const b = opt && opt.body;
    if (!b) return {};
    if (typeof b === 'string') {
      try { return JSON.parse(b); } catch (e) { return Object.fromEntries(new URLSearchParams(b)); }
    }
    if (b instanceof URLSearchParams || b instanceof FormData) return Object.fromEntries(b);
    return {};
  }
  window.fetch = function (url, opt) {
    opt = opt || {};
    const u = new URL(url, location.href);
    const method = (opt.method || 'GET').toUpperCase();
    const body = bodyOf(opt);
    const r = M.route ? M.route(u.pathname, method, body, u.searchParams) : undefined;
    if (r !== undefined) return json(r);
    // firmware info and event log (fwcheck / evlog), the same example for every device
    if (u.pathname === '/api/sso') {   // shared key of display and nodes
      if (method === 'POST') { M.sso = !!body.key; return json({ok: true}); }
      return json({set: !!M.sso});
    }
    if (u.pathname === '/api/time' && method === 'POST') return json({ok: true});
    if (u.pathname === '/api/system' && method === 'GET') {
      const S3 = M.id === 'level' || M.id === 'display';
      const chip = M.chip || (S3 ? 'esp32s3' : 'esp32c3');   // M.chip: device script may set its chip
      const chipId = {esp32: 0, esp32s3: 9, esp32c3: 5}[chip] ?? 5;
      // M.fw: device script may add fields, e.g. name and dir for the about card (battery-node)
      // clock card: only the devices with a clock (clockset.h), here set from the browser
      const clock = ['display', 'heater', 'ble', 'battery'].includes(M.id) ? {t: Math.floor(Date.now() / 1000), ok: true, src: 'browser'} : undefined;
      // ?lang=en in the mockup address shows the page in English (UI_LANG of the firmware)
      const lang = new URLSearchParams(location.search).get('lang') || 'de';
      return json({fw: Object.assign({dev: M.id, ver: VERS[M.id] || '1.0.0', chip, chip_id: chipId, hw: M.hw || chip, max: 1966080, lang}, M.fw || {}),
                   clock, up: 5400, log: [
        {b: 0, t: 5380, m: 'MQTT verbunden'}, {b: 0, t: 5378, m: 'WLAN verbunden (192.168.8.31, -61 dBm)'},
        {b: 0, t: 3600, m: 'Update abgelehnt: das ist die -full.bin (komplettes Flash-Abbild für USB) – bitte die .bin ohne „full“ nehmen'},
        {b: 0, t: 3598, m: 'Firmware-Upload gestartet (1340 kB)'}, {b: 0, t: 3, m: 'MQTT verbunden'},
        {b: 0, t: 2, m: 'WLAN verbunden (192.168.8.31, -63 dBm)'}, {b: 0, t: 0, m: 'Start v' + (VERS[M.id] || '1.0.0') + ', Grund: Neustart (Software)'},
        {b: 1, t: 812, m: 'Update auf v' + (VERS[M.id] || '1.0.0') + ' ok (1187 kB), Neustart'}, {b: 1, t: 0, m: 'Start v1.6.0, Grund: Einschalten'}]});
    }
    if (u.pathname === '/api/config' && method === 'GET') return json(M.cfg);
    if (u.pathname === '/api/config' && method === 'POST') {
      const p = Object.assign({}, body);
      for (const k of Object.keys(p)) if (/pass|token/i.test(k)) delete p[k];  // never echo secrets
      M.save(p);
      return json({ ok: true });
    }
    return json({ ok: true });
  };

  // WebSocket: pushes M.state() every M.wsInterval ms, M.wsCmd() gets what the page sends
  class FakeWS {
    constructor() {
      this.readyState = 0;
      setTimeout(() => {
        this.readyState = 1;
        if (this.onopen) this.onopen({});
        if (M.wsOpen) M.wsOpen((o) => this._emit(o));
        this._tick();
      }, 120);
      this._timer = setInterval(() => this._tick(), M.wsInterval || 1000);
    }
    _emit(o) { if (this.onmessage) this.onmessage({ data: JSON.stringify(o) }); }
    _tick() { if (M.state) this._emit(M.state()); }
    send(d) {
      let o = d;
      try { o = JSON.parse(d); } catch (e) {}
      const reply = M.wsCmd ? M.wsCmd(o) : null;
      if (reply) this._emit(reply);
      setTimeout(() => this._tick(), 150);
    }
    close() { clearInterval(this._timer); this.readyState = 3; }
    addEventListener(ev, fn) { this['on' + ev] = fn; }
  }
  FakeWS.CONNECTING = 0; FakeWS.OPEN = 1; FakeWS.CLOSING = 2; FakeWS.CLOSED = 3;
  window.WebSocket = FakeWS;

  // File upload: simulated progress, answers like the firmware ("OK" or "OK web" for a .gz page)
  class FakeXHR {
    constructor() { this.upload = {}; this.status = 0; this.responseText = ''; }
    open(m, u) { this._u = u; }
    setRequestHeader() {}
    send(fd) {
      let name = '';
      try { for (const v of fd.values()) if (v && v.name) name = v.name; } catch (e) {}
      let p = 0;
      const iv = setInterval(() => {
        p += 25;
        if (this.upload.onprogress) this.upload.onprogress({ lengthComputable: true, loaded: p, total: 100 });
        if (p >= 100) {
          clearInterval(iv);
          this.status = 200;
          this.responseText = /\.gz$/i.test(name) ? 'OK web' : 'OK';
          if (this.onload) this.onload();
        }
      }, 250);
    }
  }
  window.XMLHttpRequest = FakeXHR;

  // Dialogs are blocked in some embedded viewers; the mockup always answers "yes"
  window.confirm = () => true;
  window.alert = (m) => console.log('[alert]', m);

  // Banner
  document.addEventListener('DOMContentLoaded', () => {
    const b = document.createElement('div');
    b.textContent = 'Mockup mit Beispieldaten – keine Verbindung zu einem Gerät';
    b.style.cssText = 'position:sticky;top:0;z-index:9999;background:#d4a017;color:#000;text-align:center;font:600 12px system-ui;padding:4px';
    document.body.prepend(b);
    // body as a flex row (e.g. BLE node on wide screens): the bar would become a column,
    // so it is fixed on top and the body moves down by its height
    const cs = getComputedStyle(document.body);
    if (cs.display.includes('flex') && !cs.flexDirection.startsWith('column')) {
      b.style.position = 'fixed'; b.style.left = '0'; b.style.right = '0';
      document.body.style.paddingTop = ((parseFloat(cs.paddingTop) || 0) + b.offsetHeight) + 'px';
    }
  });
})();
