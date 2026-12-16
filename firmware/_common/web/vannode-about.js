// VanNode "Über" card: logo, author, license, link to the third-party list and project link, placed right
// below the firmware update card of every device page. Shared copy from firmware/_common/web
// (tools/common/sync_common.py) - edit it there.
// This card is part of the Appropriate Legal Notices of VanNode. Under the additional terms of
// its GNU GPL v3 license (section 7 b/c, see NOTICE.md) the author attribution, the project link
// and the license information must stay in every copy and modified version.
(function () {
  const REPO = 'https://github.com/hflocki/vannode';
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
  const small = 'margin:6px 0;font-size:.85em;opacity:.8';

  function card(upd, fw) {
    // Devices not listed above: name and folder from /api/system (fw.name, fw.dir), if sent
    const info = DEV[fw.dev] || {n: fw.name || fw.dev || 'VanNode', d: fw.dir || ''};
    const c = document.createElement('div');
    c.className = upd.className;
    c.id = 'vn-about';
    c.style.marginTop = '12px';
    const t = upd.firstElementChild;
    const title = document.createElement(t ? t.tagName : 'h2');
    if (t) title.className = t.className;
    title.textContent = 'Über VanNode';
    const base = info.d ? REPO + '/blob/main/firmware/' + info.d + '/' : REPO + '/blob/main/';
    c.append(title);
    c.insertAdjacentHTML('beforeend',
      '<i class="vnlogo" role="img" aria-label="VanNode" style="margin:4px 0 10px"></i>' +
      '<p style="margin:6px 0"><b>' + esc(info.n) + '</b> · Firmware ' + esc(fw.ver || '--') + (fw.hw ? ' · ' + esc(HW[fw.hw] || fw.hw) : '') + '</p>' +
      '<p style="margin:6px 0">' + COPY + '<br>Teil von VanNode – Camper-Elektronik über MQTT<br>' + A(REPO, 'github.com/hflocki/vannode') + '</p>' +
      '<p style="margin:6px 0">Lizenz: <b>GNU GPL Version 3</b>. ' + GPL + '</p>' +
      '<p style="' + small + '">' + TERMS + '</p>' +
      '<p style="margin:6px 0;font-size:.85em"><b>Ohne Gewähr.</b> ' + RISK + '</p>' +
      '<p style="margin:6px 0;font-size:.85em">' + A(base + 'LICENSE', 'Lizenztext (GPL-3.0)') + ' · ' + A(REPO + '/blob/main/NOTICE.md', 'Hinweise und fremde Teile') + '</p>');
    // Language of the web page, stored in this browser (only pages with vannode-i18n.js).
    // German page on the device has no word lists: a choice only with a language file
    // (vnLang.pack) or on a page that carries its own (English page, embedded pages).
    if (typeof vnLang !== 'undefined' && vnLang.choose) (vnLang.ready || Promise.resolve()).then(() => {
      if (vnLang.langs().length < 2) return;
      const NAMES = {de: 'Deutsch', en: 'English', fr: 'Français', nl: 'Nederlands', it: 'Italiano', es: 'Español', da: 'Dansk'};
      const pack = vnLang.pack ? vnLang.pack() : '';
      const devLang = (vnLang.page && vnLang.page()) || pack || fw.lang || 'de';
      const devName = NAMES[devLang] || devLang;
      const p = document.createElement('p');
      p.style.margin = '10px 0 6px';
      p.innerHTML = '<label for="vn-lang" style="margin-right:8px">Sprache dieser Seite</label>';
      const s = document.createElement('select');
      s.id = 'vn-lang';
      s.style.width = 'auto';
      const opts = [['', 'wie am Gerät (' + devName + ')']].concat(vnLang.langs().map((l) => [l, NAMES[l] || l]));
      for (const [v, n] of opts) {
        const o = document.createElement('option');
        o.value = v;
        o.textContent = n;
        s.append(o);
      }
      s.value = vnLang.user();
      s.addEventListener('change', () => vnLang.choose(s.value));
      p.append(s);
      const h = document.createElement('p');
      h.style.cssText = small;
      h.textContent = 'Gilt nur in diesem Browser. Die Werkseinstellung des Geräts ist ' + devName + '.';
      c.append(p, h);
      if (pack) {
        // Language file on the device: remove it (German again for everybody)
        const q = document.createElement('p');
        q.style.cssText = small;
        q.textContent = 'Sprachdatei auf dem Gerät: ' + (NAMES[pack] || pack) + ' ';
        const b = document.createElement('button');
        b.type = 'button';
        b.className = 'btn btn-danger';
        b.style.cssText = 'min-height:34px;padding:0 12px;margin-left:6px';
        b.textContent = 'Sprachdatei entfernen';
        b.addEventListener('click', () => {
          if (confirm('Sprachdatei vom Gerät löschen? Die Seite ist danach wieder Deutsch.')) vnLang.clear().catch(() => alert('Fehler'));
        });
        q.append(b);
        c.append(q);
      }
    });
    upd.insertAdjacentElement('afterend', c);
  }

  let fw = null, busy = false;
  function place() {
    const cur = document.getElementById('fwu-cur');
    const upd = cur && cur.closest('.card');
    if (!upd || document.getElementById('vn-about')) return;
    if (fw) return card(upd, fw);
    if (busy) return;
    busy = true;
    fetch('/api/system', {cache: 'no-store'}).then((r) => r.json()).then((j) => { fw = j.fw || {}; })
      .catch(() => { fw = {}; }).finally(() => { busy = false; place(); });
  }
  // The update card is built by the page (sometimes only when its tab opens): watch for it
  new MutationObserver(place).observe(document.documentElement, {childList: true, subtree: true});
  document.addEventListener('DOMContentLoaded', place);
})();
