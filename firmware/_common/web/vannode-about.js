// VanNode page "Über": logo, author, license, link to the third-party list and project link. Opened by the
// entry in the menu (laptop) or the line at the end of the settings (phone). Shared copy from firmware/_common/web
// (tools/common/sync_common.py) - edit it there.
// Page and line are part of the Appropriate Legal Notices of VanNode. Under the additional terms of
// its GNU GPL v3 license (section 7 b/c, see NOTICE.md) the author attribution, the project link
// and the license information must stay in every copy and modified version.
(function () {
  const REPO = 'https://github.com/hflocki/vannode';
  const CHAT = 'https://t.me/+8d_u9IbIokQ1NjFi';
  const COPY = 'Copyright © 2026 hflocki';
  const A = (href, text) => '<a href="' + href + '" target="_blank" rel="noopener">' + text + '</a>';
  const GPL = 'Dieses Programm ist freie Software: Du kannst es unter den Bedingungen der GNU General Public License Version 3, wie von der Free Software Foundation veröffentlicht, weitergeben und/oder verändern. Es wird in der Hoffnung bereitgestellt, dass es nützlich ist, aber OHNE JEDE GEWÄHRLEISTUNG – sogar ohne die implizite Gewährleistung der MARKTREIFE oder der EIGNUNG FÜR EINEN BESTIMMTEN ZWECK.';
  const TERMS = 'Zusätzliche Bedingungen nach Abschnitt 7 der GPL: Dieser Urhebervermerk, der Link zum Projekt und die Lizenzangaben müssen in allen Kopien und veränderten Fassungen erhalten bleiben. Veränderte Fassungen müssen als solche gekennzeichnet sein und dürfen nicht als eigenes Werk ausgegeben werden. Name und Logo „VanNode“ sind nicht Teil der Lizenz: Forks brauchen einen eigenen Namen und ein eigenes Logo.';
  const RISK = 'Nutzung auf eigene Gefahr: VanNode ist ein privates, unentgeltliches Hobbyprojekt und keine Sicherheitseinrichtung. Es ersetzt weder die Schutzfunktionen der Hersteller noch Gas-, CO- oder Rauchmelder; angezeigte Werte und Warnungen können falsch sein oder ausbleiben. Soweit gesetzlich zulässig, ist jede Haftung für Schäden ausgeschlossen. Produkt- und Firmennamen gehören ihren Inhabern, VanNode hat keine Verbindung zu ihnen.';
  // firmware id (FW_DEVICE) -> name and repo folder. Third-party parts are not listed on the
  // devices: the card links to the one central NOTICE.md of the repository (sorted by node).
  const DEV = {
    tanklevel: {n: 'Tanklevel-Node', d: 'tanklevel'},
    temp:      {n: 'Temp-Node', d: 'temp'},
    maxxfan:   {n: 'MaxxFan-Node', d: 'maxxfan'},
    example:   {n: 'Vorlage', d: '_template'},
    toolbox:   {n: 'BLE-Node', d: 'ble'},
    heater:    {n: 'Heater-Node', d: 'heater'},
    level:     {n: 'Level-Node', d: 'level'},
    alde:      {n: 'Alde-Node', d: 'alde'},
    pocket:    {n: 'Pocket-Node', d: 'pocket'},
  };
  DEV.ble = DEV.toolbox;   // mockups use the folder name
  DEV.template = DEV.example;
  const HW = {esp32: 'ESP32', esp32c3: 'ESP32-C3', esp32s3: 'ESP32-S3', esp32c6: 'ESP32-C6', esp8266: 'ESP8266', atoms3: 'AtomS3', core2: 'Core2'};
  const esc = (s) => String(s == null ? '' : s).replace(/[&<>"]/g, (c) => ({'&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;'}[c]));

  const info = () => DEV[fw.dev] || {n: fw.name || fw.dev || 'VanNode', d: fw.dir || ''};
  const show = (on) => { document.documentElement.classList.toggle('vn-open', on); scrollTo(0, 0); setTimeout(title); };
  // Phone: one line at the end of the settings (hidden on wide screens, the menu has the entry)
  function line(upd) {
    const c = document.createElement('button');
    c.type = 'button';
    c.id = 'vn-about';
    c.innerHTML = '<span><b>Über VanNode</b><br>' + esc(info().n) + ' ' + esc(fw.ver || '') + ' · © 2026 hflocki · GPL-3.0 · ohne Gewähr</span><i>›</i>';
    c.addEventListener('click', open);
    upd.insertAdjacentElement('afterend', c);
  }
  // The page with the full text, built on first use; it takes the place of the current tab
  function open() {
    if (!document.getElementById('vn-page')) {
      const base = info().d ? REPO + '/blob/main/firmware/' + info().d + '/' : REPO + '/blob/main/';
      const d = document.createElement('div');
      d.id = 'vn-page';
      d.innerHTML = '<button type="button" class="vn-back">‹ Zurück</button>' +
        '<div class="card"><i class="vnlogo" role="img" aria-label="VanNode"></i>' +
        '<p><b>' + esc(info().n) + '</b> · Firmware ' + esc(fw.ver || '--') + (fw.hw ? ' · ' + esc(HW[fw.hw] || fw.hw) : '') + '<br>Teil von VanNode – Camper-Elektronik über MQTT<br>' + COPY + '</p>' +
        '<div class="vn-links">' + A(REPO, 'GitHub<small>github.com/hflocki/vannode</small>') + A(CHAT, 'Telegram-Gruppe<small>Fragen und Hilfe</small>') + '</div></div>' +
        '<div class="card"><h4>Ohne Gewähr</h4><p translate="no">' + RISK + '</p></div>' +
        '<div class="card"><h4>Lizenz: GNU GPL Version 3</h4><p translate="no">' + GPL + '</p><p translate="no">' + TERMS + '</p>' +
        '<p>' + A(base + 'LICENSE', 'Lizenztext (GPL-3.0)') + ' · ' + A(REPO + '/blob/main/NOTICE.md', 'Hinweise und fremde Teile') + '</p></div>';
      d.querySelector('.vn-back').addEventListener('click', () => { show(false); scrollTo(0, document.body.scrollHeight); });
      const bar = document.querySelector('.tabs, nav');
      bar.insertAdjacentElement('afterend', d);
    }
    show(true);
  }
  // Laptop: button "Schnell" in the header, like the display's web page: state, update, restart
  function quick(dots) {
    const b = document.createElement('button'), m = document.createElement('div');
    b.type = 'button';
    b.className = 'vn-quick';
    b.setAttribute('aria-haspopup', 'true');
    b.innerHTML = '<svg class="i" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M4 6h9M17 6h3M4 12h3M11 12h9M4 18h11M19 18h1M15 4v4M9 10v4M17 16v4"/></svg><span>Schnell</span>';
    m.id = 'vn-qm';
    m.hidden = true;
    const draw = (ask) => {
      m.innerHTML = ask
        ? '<b>Gerät neu starten?</b><p>Die Seite lädt nach etwa 10 Sekunden neu.</p><div><button type="button" data-q="no">Abbrechen</button><button type="button" class="red" data-q="go">Neu starten</button></div>'
        : '<b>Schnellaktionen</b><p>' + esc(info().n) + ' · Firmware ' + esc(fw.ver || '--') + (fw.hw ? ' · ' + esc(HW[fw.hw] || fw.hw) : '') + '</p><div><button type="button" data-q="upd">Firmware-Update</button><button type="button" class="red" data-q="ask">Neu starten</button></div>';
    };
    const shut = () => { m.hidden = true; b.setAttribute('aria-expanded', 'false'); };
    b.addEventListener('click', () => load(() => { draw(); m.hidden = !m.hidden; b.setAttribute('aria-expanded', String(!m.hidden)); }));
    document.addEventListener('click', (e) => { if (!m.hidden && !b.contains(e.target) && !m.contains(e.target)) shut(); }, true);
    document.addEventListener('keydown', (e) => { if (e.key === 'Escape') shut(); });
    m.addEventListener('click', async (e) => {
      const q = (e.target.closest('[data-q]') || {dataset: {}}).dataset.q;
      if (q === 'ask') draw(true);
      if (q === 'no') draw();
      if (q === 'upd') {
        const t = document.querySelector('[data-tab="system"], [data-tab="sys"], [data-t="sys"], #nav-sys');
        shut();
        if (t) t.click();
        setTimeout(() => { const c = document.getElementById('fwu-cur'); if (c) c.closest('.card').scrollIntoView({block: 'center'}); }, 400);
      }
      if (q === 'go') {
        m.innerHTML = '<b>Startet neu …</b><p>Die Seite lädt gleich neu.</p>';
        try {
          await fetch(fw.dev === 'heater' || fw.dev === 'maxxfan' ? '/api/reboot' : '/api/restart', {method: 'POST'});
          setTimeout(() => location.reload(), 10000);
        } catch (x) { m.innerHTML = '<b>Keine Verbindung zum Gerät</b>'; }
      }
    });
    dots.append(b);
    document.body.append(m);
  }
  // Laptop: name of the open tab in the header, like the display's web page
  function title() {
    const dots = document.querySelector('.status-dots, .dots');
    if (!dots) return;
    let t = dots.querySelector('.vn-title');
    if (!t) { t = document.createElement('b'); t.className = 'vn-title'; dots.prepend(t); }
    const on = document.documentElement.classList.contains('vn-open') ? document.querySelector('.vn-nav')
      : document.querySelector('.tab.active, .tab.on, nav button.on');
    if (!dots.querySelector('.vn-quick')) quick(dots);
    const text = on ? on.textContent.trim() : '';
    if (t.textContent !== text) t.textContent = text;
  }
  // Entry in the menu; every other entry closes the page again
  function menu() {
    const bar = document.querySelector('.tabs, nav');
    if (!bar || !bar.children.length || bar.querySelector('.vn-nav')) return;
    const a = document.createElement('a');
    a.className = 'vn-nav';
    a.tabIndex = 0;
    a.setAttribute('role', 'button');
    a.innerHTML = '<svg class="i" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><circle cx="12" cy="12" r="9"/><path d="M12 11v5M12 8h.01"/></svg><span>Über</span>';
    a.addEventListener('click', () => load(open));
    a.addEventListener('keydown', (e) => { if (e.key === 'Enter') load(open); });
    bar.append(a);
    if (bar.dataset.vn) return;
    bar.dataset.vn = 1;
    bar.addEventListener('click', (e) => { if (!e.target.closest('.vn-nav')) show(false); }, true);
    addEventListener('click', () => setTimeout(title));   // tabs opened by a button on the page
  }

  let fw = null, busy = false;
  function load(then) {
    if (fw) return then();
    if (busy) return;
    busy = true;
    fetch('/api/system', {cache: 'no-store'}).then((r) => r.json()).then((j) => { fw = j.fw || {}; })
      .catch(() => { fw = {}; }).finally(() => { busy = false; then(); });
  }
  function place() {
    menu();
    title();
    const cur = document.getElementById('fwu-cur');
    const upd = cur && cur.closest('.card');
    if (!upd || document.getElementById('vn-about')) return;
    load(() => { if (!document.getElementById('vn-about') && upd.isConnected) line(upd); });
  }
  // The update card is built by the page (sometimes only when its tab opens): watch for it
  new MutationObserver(place).observe(document.documentElement, {childList: true, subtree: true});
  document.addEventListener('DOMContentLoaded', place);
})();
