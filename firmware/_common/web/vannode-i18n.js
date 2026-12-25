// Language of the device web pages (shared copy from firmware/_common/web, see sync_common.py).
// The pages are written in German. When the firmware reports another language in
// /api/system (fw.lang, factory default UI_LANG in config_local.h), or the language was
// picked on the update card (stored in this browser, vnLangUser), this block replaces
// the German texts in the browser, also texts that arrive later (live values, messages from
// the device).
// Lookup: whole text, then each part around " · " / ": " / " – ", then longer phrases inside
// the text, then patterns with * (any text). Not found = stays German. Nothing is sent back to
// the device, so settings and MQTT stay as they are.
// Each page adds its own words with vnI18nAdd('en', {...}); the shared cards are below.
// tools/web/pack_web.py removes all vnI18nAdd blocks from the German page that goes to the
// device (smaller, LittleFS is tight) and builds a separate English page with
// VN_PAGE_LANG = 'en' set in front of this block. Pages embedded in the firmware keep both.
// Language file: a German page without word lists loads GET /lang.json (uploaded as
// <device>-node-lang-<xx>-v….json.gz, built by tools/web/pack_lang.py, firmware: langfile.h),
// {"lang":"fr","dev":"temp","ver":"…","words":{…}}. Its language is then the device default.
var VN_I18N = VN_I18N || {};
function vnI18nAdd(lang, words) {
  if (!VN_I18N) VN_I18N = {};   // called by a page before this block ran
  var d = VN_I18N[lang] || (VN_I18N[lang] = {});
  for (var k in words) d[k] = words[k];
}
var vnLang = (function () {
  // language of a page built for one language (English page from pack_web.py), wins over fw.lang
  var page = (typeof VN_PAGE_LANG !== 'undefined' && VN_PAGE_LANG) || '';
  var lang = page || 'de', dict = null, phrases = [], patterns = [], busy = false, user = '', dev = '', pack = '';
  try {
    user = localStorage.getItem('vnLangUser') || '';
    lang = user || page || localStorage.getItem('vnLang') || 'de';
  } catch (e) {}
  var readyDone, ready = new Promise(function (res) { readyDone = res; });   // language file checked
  var SKIP = {SCRIPT: 1, STYLE: 1, TEXTAREA: 1, CODE: 1, PRE: 1};
  var ATTRS = ['placeholder', 'title', 'aria-label'];

  function prepare() {
    dict = VN_I18N[lang] || null;
    phrases = []; patterns = [];
    if (!dict) return;
    for (var k in dict) {
      if (k.indexOf('*') >= 0) {
        var re = '^' + k.replace(/[.+?^${}()|[\]\\]/g, '\\$&').replace(/\*/g, '(.+?)') + '$';
        patterns.push([new RegExp(re), dict[k]]);
      } else if (k.length >= 12 && k.indexOf(' ') > 0) {
        phrases.push(k);
      }
    }
    phrases.sort(function (a, b) { return b.length - a.length; });
  }
  function word(t) {
    if (Object.prototype.hasOwnProperty.call(dict, t)) return dict[t];
    var c = t.replace(/[:…]+$/, '');   // "Label:" / "Lade …"
    if (c !== t && Object.prototype.hasOwnProperty.call(dict, c.trim())) return dict[c.trim()] + t.slice(c.length);
    return null;
  }
  function tr(s) {
    if (!dict || !s) return s;
    var t = s.trim();
    if (!t || !/[A-Za-zÄÖÜäöüß]/.test(t)) return s;
    var lead = s.slice(0, s.indexOf(t)), trail = s.slice(s.indexOf(t) + t.length);
    var w = word(t);
    if (w === null) {
      for (var i = 0; i < patterns.length; i++) {
        var m = patterns[i][0].exec(t);
        if (m) { var n = 1, out = patterns[i][1]; w = out.replace(/\*/g, function () { return tr(m[n++] || ''); }); break; }
      }
    }
    if (w === null && /( · | – |: |\|)/.test(t)) {
      var parts = t.split(/( · | – |: |\|)/), changed = false;
      for (var j = 0; j < parts.length; j += 2) {
        var p = word(parts[j].trim());
        if (p !== null) { parts[j] = parts[j].replace(parts[j].trim(), p); changed = true; }
      }
      if (changed) w = parts.join('');
    }
    if (w === null) {
      var x = t, hit = false;
      for (var k = 0; k < phrases.length; k++) {
        if (x.indexOf(phrases[k]) >= 0) { x = x.split(phrases[k]).join(dict[phrases[k]]); hit = true; }
      }
      if (hit) w = x;
    }
    return w === null ? s : lead + w + trail;
  }
  function walk(node) {
    if (node.nodeType === 3) {
      var p = node.parentNode;
      if (p && !SKIP[p.nodeName] && !(p.closest && p.closest('[translate=no]'))) {
        var v = tr(node.nodeValue);
        if (v !== node.nodeValue) node.nodeValue = v;
      }
      return;
    }
    if (node.nodeType !== 1 || SKIP[node.nodeName] || node.getAttribute('translate') === 'no') return;
    for (var a = 0; a < ATTRS.length; a++) {
      var at = node.getAttribute(ATTRS[a]);
      if (at) { var t = tr(at); if (t !== at) node.setAttribute(ATTRS[a], t); }
    }
    if (node.nodeName === 'INPUT' && (node.type === 'button' || node.type === 'submit') && node.value) {
      var bv = tr(node.value); if (bv !== node.value) node.value = bv;
    }
    for (var c = node.firstChild; c; c = c.nextSibling) walk(c);
  }
  function start() {
    prepare();
    if (!dict) return;
    document.documentElement.lang = lang;
    walk(document.body);
    new MutationObserver(function (list) {
      if (busy) return;
      busy = true;
      try {
        list.forEach(function (m) {
          if (m.type === 'characterData') walk(m.target);
          else if (m.type === 'attributes') walk(m.target);
          else m.addedNodes.forEach(walk);
        });
      } finally { busy = false; }
    }).observe(document.body, {childList: true, subtree: true, characterData: true, attributes: true, attributeFilter: ATTRS});
    ['alert', 'confirm', 'prompt'].forEach(function (f) {
      var orig = window[f];
      window[f] = function (msg) { var a = [].slice.call(arguments); a[0] = tr(String(msg == null ? '' : msg)); return orig.apply(window, a); };
    });
  }
  function set(l) {
    l = l || 'de';
    var old = lang;
    lang = l;
    try { localStorage.setItem('vnLang', l); } catch (e) {}
    if (l !== old) location.reload();   // back to German or another language: start clean
  }
  // Language picked in this browser ('' = as the device: fw.lang); reloads the page
  function choose(l) {
    user = l || '';
    try {
      if (user) localStorage.setItem('vnLangUser', user);
      else localStorage.removeItem('vnLangUser');
      localStorage.setItem('vnLang', user || dev || 'de');
    } catch (e) {}
    location.reload();
  }
  // Delete the language file on the device (page is German again); reloads the page
  function clear() {
    return fetch('/api/lang_clear', {method: 'POST'}).then(function (r) {
      if (!r.ok) throw new Error('HTTP ' + r.status);
      try { localStorage.removeItem('vnLangUser'); localStorage.setItem('vnLang', 'de'); } catch (e) {}
      location.reload();
    });
  }
  // Language file of the device, only for a page without word lists of its own
  function loadPack(done) {
    for (var k in VN_I18N) if (k !== 'de') return done();
    fetch('/lang.json', {cache: 'no-store'}).then(function (r) { return r.ok ? r.json() : null; })
      .then(function (j) {
        if (j && /^[a-z]{2,3}$/.test(j.lang || '') && j.words && typeof j.words === 'object') {
          vnI18nAdd(j.lang, j.words);
          pack = j.lang;
        }
      }).catch(function () {}).then(done);
  }
  // Language from the device (cached, so the next load translates right away); a language
  // picked in this browser wins
  function init() {
    loadPack(function () {
      readyDone();
      if (lang !== 'de') start();
      fetch('/api/system', {cache: 'no-store'}).then(function (r) { return r.ok ? r.json() : null; })
        .then(function (d) { if (d && d.fw) { dev = page || pack || d.fw.lang || 'de'; set(user || dev); } }).catch(function () {});
    });
  }
  // after all scripts of the page (their words are added further down)
  if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', init);
  else setTimeout(init, 0);
  return {
    t: tr,
    lang: function () { return lang; },
    user: function () { return user; },               // '' = as the device
    page: function () { return page; },               // '' = not built for one language
    pack: function () { return pack; },               // language of the language file, '' = none
    clear: clear,
    ready: ready,                                     // Promise: language file checked
    langs: function () { return ['de'].concat(Object.keys(VN_I18N).filter(function (k) { return k !== 'de'; })); },
    choose: choose
  };
})();
// Shared cards: update, backup, events, device, clock, about (vannode-system.js, -backup.js, -about.js).
// The license and liability texts of the about card stay German on purpose (original wording).
vnI18nAdd('en', {
  '). Die Datei wird vor dem Hochladen geprüft; die Einstellungen bleiben erhalten.': '). The file is checked before the upload; the settings are kept.',
  'Sprache dieser Seite': 'Language of this page', 'wie am Gerät (*)': 'as on the device (*)',
  'Die Auswahl gilt nur in diesem Browser.': 'The choice only applies in this browser.',
  'Gespeichert – die Seite fragt nach dem neuen Login': 'Saved – the page asks for the new login',
  ', ohne Neustart. Andere Sprache: die': ', no restart. Other language: upload the',
  '), danach Neustart. Die Datei wird vor dem Hochladen geprüft; die Einstellungen bleiben erhalten.': '), then restart. The file is checked before the upload; the settings are kept.',
  'Deutsch': 'German', 'WLAN': 'WiFi', 'Verbindung': 'Connection',
  'Firmware- & Web-Update': 'Firmware & web update', 'Firmware': 'Firmware', 'Hochladen': 'Upload', 'Durchsuchen': 'Browse',
  'Datei wählen …': 'Choose file …', '.bin wählen …': 'Choose .bin …',
  'Die Datei wird vor dem Hochladen geprüft.': 'The file is checked before uploading.',
  'Nur .bin (Firmware)': 'Only .bin (firmware)', 'Nur .bin (Firmware) oder .gz (Web-Oberfläche)': 'Only .bin (firmware) or .gz (web interface)',
  'Installiert': 'Installed', 'Installiert: …': 'Installed: …', 'Prüfe …': 'Checking …', 'Übertrage …': 'Transferring …', 'Wird geschrieben …': 'Writing …',
  'Keine ESP-Firmware': 'Not an ESP firmware', 'Keine gültige Datei': 'Not a valid file', 'Erst eine Datei wählen': 'Choose a file first',
  'Ohne Kennung hochladen': 'Upload without ID', 'Gerät beschäftigt': 'Device busy', 'Keine Verbindung zum Gerät': 'No connection to the device',
  'Keine Gerätekennung in der Datei: fremde Firmware oder eine Version vor der Kennung. Nur hochladen, wenn sicher ist, dass sie für dieses Gerät ist.':
    'No device ID in the file: foreign firmware or a version from before the ID. Only upload it if you are sure it is for this device.',
  'Das ist ein komplettes Flash-Abbild für die Erstinstallation per USB (-full.bin / .merged.bin). Bitte die .bin ohne „full“ bzw. „merged“ nehmen.': 'This is a complete flash image for the first install over USB (-full.bin / .merged.bin). Please take the .bin without "full" or "merged".',
  'Die Web-Oberfläche steckt bei diesem Gerät in der Firmware – nur die .bin hochladen': 'On this device the web interface is part of the firmware – only upload the .bin',
  'Ein LittleFS-Abbild (Dateiname mit „littlefs“) wird ebenfalls erkannt.': 'A LittleFS image (file name with "littlefs") is recognized as well.',
  'gleiche Version wie installiert': 'same version as installed', 'ÄLTER als die installierte (Downgrade)': 'OLDER than the installed one (downgrade)',
  'Trotzdem installieren?': 'Install anyway?', 'Das Gerät startet danach eventuell neu.': 'The device may restart afterwards.',
  '✓ Update ok – das Gerät startet neu, die Seite lädt gleich neu …': '✓ Update ok – the device restarts, the page reloads in a moment …',
  '✓ Web-Oberfläche ersetzt – Seite lädt neu …': '✓ Web interface replaced – page reloads …', '✕ Verbindung abgebrochen': '✕ Connection lost',
  'Fehler HTTP': 'HTTP error', 'Fehler bei': 'Error at', 'Datei zu groß': 'File too big', 'Firmware für': 'Firmware for',
  'aus dem Release oder aus der Arduino IDE': 'from the release or from the Arduino IDE', 'aus dem Release oder': 'from the release or',
  'Sketch → Kompilierte Binärdatei exportieren →': 'Sketch → Export compiled binary →', 'ersetzt nur die Seite, ohne Neustart': 'replaces only the page, no restart',
  'ersetzt die Web-Oberfläche, danach Neustart': 'replaces the web interface, then restart', 'danach Neustart.': 'then restart.',
  'Web-Oberfläche': 'Web interface', 'Firmware: die': 'Firmware: the', 'Web-Oberfläche: die': 'Web interface: the', 'Englisch: die': 'English: the', 'Dateisystem-Abbild': 'File system image',
  'passende Datei': 'matching file', 'dieses Gerät ist ein': 'this device is a', 'Quelle unbekannt': 'Source unknown',
  'Einstellungen sichern': 'Back up settings', 'Sichern': 'Back up', 'Einspielen': 'Restore', 'Sicherung zum Einspielen wählen …': 'Choose a backup to restore …',
  'Erst eine Sicherungsdatei wählen': 'Choose a backup file first', 'Keine VanNode-Sicherung': 'Not a VanNode backup',
  'auch Netzwerk übernehmen': 'also restore network', 'Auch WLAN, IP und Gerätename': 'Also WiFi, IP and device name', 'sowie MQTT-Server': 'and MQTT server',
  'Alle Einstellungen und Geräte': 'All settings and devices', 'Alle Einstellungen': 'All settings',
  'Alle Einstellungen, Seiten, Kacheln, Automationen und Sensoren': 'All settings, pages, tiles, automations and sensors',
  'als Datei. Passwörter und die Anmeldung sind nicht enthalten, beim Einspielen bleiben die vorhandenen erhalten.': 'as a file. Passwords and the login are not included; the existing ones are kept when restoring.',
  'Einstellungen aus der Sicherung vom': 'Settings from the backup of', 'übernehmen?': 'restore?', 'übernehmen': 'restore',
  'WLAN, IP und Gerätename werden mit übernommen.': 'WiFi, IP and device name are restored too.', 'Die Sicherung gehört zu „': 'The backup belongs to "',
  'Einstellungen übernommen': 'Settings restored', 'Seiten und Kacheln übernommen': 'Pages and tiles restored', 'Automationen übernommen': 'Automations restored',
  'Sensoren übernommen': 'Sensors restored', 'Übernommen:': 'Restored:', 'Nicht angelegt:': 'Not created:', 'Nicht gesetzt:': 'Not set:',
  'Übersprungen (Typ fehlt in dieser Firmware):': 'Skipped (type missing in this firmware):',
  'Fertig. Geänderte Geräte gelten nach einem Neustart (Karte Gerät → Neustart).': 'Done. Changed devices apply after a restart (card Device → Restart).',
  'Fertig – Seite lädt gleich neu.': 'Done – page reloads in a moment.', 'Sichern fehlgeschlagen:': 'Backup failed:', 'Einspielen fehlgeschlagen:': 'Restore failed:',
  'Ereignisse': 'Events', 'Noch keine Einträge.': 'No entries yet.', 'Bleibt bei Neustart, Absturz und Update erhalten, nicht bei Stromausfall.': 'Kept across restarts, crashes and updates, not across power loss.',
  'vorheriger Start': 'previous start', 'Starts zuvor': 'starts before',
  'Gerät': 'Device', 'Neustart': 'Restart', 'Werkseinstellungen': 'Factory reset', 'Gerät neu starten?': 'Restart the device?',
  'Alle Einstellungen löschen?\nDas Gerät startet danach mit den Werkseinstellungen und öffnet sein Setup-WLAN.': 'Delete all settings?\nThe device then starts with factory settings and opens its setup WiFi.',
  'Startet neu – die Seite lädt gleich neu …': 'Restarting – the page reloads in a moment …', 'Zurückgesetzt – das Gerät startet neu und öffnet sein Setup-WLAN.': 'Reset – the device restarts and opens its setup WiFi.',
  "Einmal anmelden": "Single sign-on",
  "Schlüssel gesetzt": "Key set",
  "Schlüssel, 16 bis 64 Zeichen": "Key, 16 to 64 characters",
  "Erzeugen": "Generate",
  "Schlüssel entfernen": "Remove key",
  "Schlüssel entfernen?": "Remove the key?",
  "Schlüssel entfernt.": "Key removed.",
  "Der Schlüssel braucht 16 bis 64 Zeichen": "The key needs 16 to 64 characters",
  "Nur Buchstaben, Ziffern und Satzzeichen, keine Leerzeichen oder Umlaute": "Only letters, digits and punctuation, no spaces or umlauts",
  "Jetzt kopieren und danach speichern.": "Copy it now, then save.",
  "Gespeichert. Jetzt denselben Schlüssel in jedem Node eintragen.": "Saved. Now enter the same key in every node.",
  "Gespeichert. Das Display kennt die Änderung nach spätestens einer Minute.": "Saved. The display knows about the change within a minute.",
  "Öffnet die Webseiten der Nodes von hier aus ohne zweite Anmeldung. Denselben Schlüssel im Display und in jedem Node eintragen. Er wird später nicht mehr angezeigt. Ist der Login am Display aus, fragen die Nodes wie gewohnt.": "Opens the web pages of the nodes from here without a second login. Enter the same key in the display and in every node. It is not shown again later. If the login of the display is off, the nodes ask as usual.",
  "Mit demselben Schlüssel wie im Display öffnet es diese Seite ohne zweite Anmeldung. Direkt aufgerufen fragt sie weiter nach Benutzer und Passwort.": "With the same key as in the display, the display opens this page without a second login. Opened directly, it still asks for user and password.",
  "Das WLAN-Passwort steht nicht in der Sicherung. Gehört die Sicherung zu einem anderen WLAN oder passt die feste IP nicht zum Netz, ist das Gerät danach nur noch über sein Setup-WLAN erreichbar.": "The WiFi password is not in the backup. If the backup belongs to another WiFi or the fixed IP does not fit the network, the device can only be reached through its setup WiFi afterwards.",
  'Uhrzeit': 'Clock', 'Keine Uhrzeit gesetzt': 'No time set', 'Uhrzeit vom Browser übernehmen': 'Take time from the browser', 'Von Hand setzen': 'Set manually',
  'Erst Datum und Uhrzeit eintragen': 'Enter date and time first', 'Uhrzeit gesetzt.': 'Time set.', 'Uhrzeit vom Browser übernommen.': 'Time taken from the browser.',
  'Uhrzeit automatisch vom Browser übernommen (das Gerät hatte keine).': 'Time taken from the browser automatically (the device had none).',
  'Ohne Internet übernimmt diese Seite die Uhrzeit automatisch vom Browser (Handy, Tablet oder Rechner), sobald das Gerät keine hat.': 'Without internet this page takes the time from the browser (phone, tablet or computer) as soon as the device has none.',
  'über das Internet (NTP)': 'from the internet (NTP)', 'vom Browser übernommen': 'taken from the browser', 'von Hand gesetzt': 'set manually', 'min vom Browser ab': 'min off the browser',
  'Ohne Gewähr': 'No warranty', 'ohne Gewähr': 'no warranty', 'Lizenz: GNU GPL Version 3': 'License: GNU GPL version 3', '‹ Zurück': '‹ Back',
  'Telegram-Gruppe': 'Telegram group', 'Fragen und Hilfe': 'Questions and help', 'Schnell': 'Quick', 'Schnellaktionen': 'Quick actions',
  'Firmware-Update': 'Firmware update', 'Neu starten': 'Restart', 'Die Seite lädt nach etwa 10 Sekunden neu.': 'The page reloads after about 10 seconds.',
  'Abbrechen': 'Cancel', 'Startet neu …': 'Restarting …', 'Die Seite lädt gleich neu.': 'The page reloads in a moment.',
  'Über VanNode': 'About VanNode', 'Über': 'About', 'Teil von VanNode – Camper-Elektronik über MQTT': 'Part of VanNode – camper electronics over MQTT',
  'Lizenz:': 'License:', 'Lizenztext (GPL-3.0)': 'License text (GPL-3.0)', 'Hinweise und fremde Teile': 'Notices and third-party parts', 'Ohne Gewähr.': 'No warranty.',
  'Sprachdatei auf dem Gerät:': 'Language file on the device:', 'Sprachdatei:': 'Language file:', 'Sprachdatei entfernen': 'Remove language file',
  'Sprachdatei vom Gerät löschen? Die Seite ist danach wieder Deutsch.': 'Delete the language file from the device? The page is German again afterwards.',
  'Sprachdatei * (*), ohne Neustart': 'Language file * (*), no restart', 'Sprachdatei (*), ohne Neustart': 'Language file (*), no restart',
  'Sprachdatei für „*“, dieses Gerät ist „*“': 'Language file for "*", this device is "*"',
  'Die Web-Oberfläche steckt bei diesem Gerät in der Firmware – keine Sprachdatei nötig': 'On this device the web interface is part of the firmware – no language file needed',
  '✓ Sprachdatei gespeichert – Seite lädt neu …': '✓ Language file saved – page reloads …',
  'Sprachdatei gespeichert (* kB)': 'Language file saved (* kB)', 'Sprachdatei nicht gespeichert': 'Language file not saved',
  'Sprachdatei nicht gespeichert: *': 'Language file not saved: *', 'Andere Sprache: die': 'Other language: upload the', 'dazu hochladen (z. B.': 'as well (e.g.',
  'Platz': 'Space', 'Vorlage': 'Template', 'Lade …': 'Loading …', 'Gespeichert:': 'Saved:',
  // node page basics shared by all nodes
  'Speichern': 'Save', 'Gespeichert': 'Saved', 'Fehler': 'Error', 'Fehler:': 'Error:', 'Einstellungen': 'Settings', 'System': 'System', 'Live': 'Live',
  'Benutzer': 'User', 'Passwort': 'Password', 'Web-Login': 'Web login', 'Gerätename': 'Device name', 'Laufzeit': 'Uptime', 'Freier Speicher': 'Free memory',
  'WLAN-Name (SSID)': 'WiFi name (SSID)', 'WLAN-Passwort': 'WiFi password', 'WLAN-Signal': 'WiFi signal', 'WLAN-Abbrüche': 'WiFi drops',
  'Eigener Access Point': 'Own access point', 'Access Point immer an': 'Access point always on', 'AP-Passwort': 'AP password', 'Sendeleistung': 'Transmit power',
  'MQTT verbunden': 'MQTT connected', 'MQTT getrennt': 'MQTT disconnected', 'Topic-Präfix': 'Topic prefix', 'Letzter Neustart': 'Last restart',
  'Gesetzt – leer lassen zum Beibehalten': 'Set – leave empty to keep', 'Jetzt neu starten': 'Restart now', 'Neustart…': 'Restarting…', 'Seite neu laden': 'Reload page',
  'Start v*, Grund: *': 'Start v*, reason: *', 'WLAN verbunden (*)': 'WiFi connected (*)', 'WLAN getrennt': 'WiFi disconnected',
  'Neustart über die Web-Oberfläche': 'Restart from the web interface', 'Werkseinstellungen über die Web-Oberfläche': 'Factory reset from the web interface',
  'Neustart (Software)': 'Restart (software)', 'Absturz': 'Crash', 'Brownout (Spannung zu niedrig)': 'Brownout (voltage too low)', 'Deep Sleep': 'Deep sleep',
  'Watchdog (Hardware)': 'Watchdog (hardware)', 'Watchdog (Interrupt)': 'Watchdog (interrupt)', 'Watchdog (Software)': 'Watchdog (software)', 'Watchdog (Task)': 'Watchdog (task)',
  'Einstellungen gespeichert': 'Settings saved', 'Web-Login über USB auf Werks-Login zurückgesetzt': 'Web login reset to the factory login over USB',
  'Update über den IDE-Netzwerkport ok, Neustart': 'Update over the IDE network port ok, restart', 'Update abgelehnt:': 'Update refused:',
  'Wenig Speicher: frei *, größter Block *, Minimum * Bytes': 'Low memory: free *, largest block *, minimum * bytes',
  "Die Zeit bleibt bei einem Neustart erhalten, nicht bei Stromausfall; ein späterer Abgleich über das Internet ersetzt sie.": "The time is kept across a restart, not across power loss; a later sync over the internet replaces it.",
  "Auch WLAN, IP und Gerätename sowie MQTT-Server übernehmen": "Also restore WiFi, IP, device name and MQTT server",
  "ohne Neustart. Die Datei wird vor dem Hochladen geprüft; die Einstellungen bleiben erhalten.": "no restart. The file is checked before uploading; the settings are kept.",
  "komplettes Flash-Abbild für USB (-full.bin / .merged.bin) – bitte die .bin ohne „full“ / „merged“ nehmen": "complete flash image for USB (-full.bin / .merged.bin) – please take the .bin without \"full\" / \"merged\"",
  "Update auf v* ok (* kB), Neustart": "Update to v* ok (* kB), restart",
  "Firmware-Upload gestartet (* kB)": "Firmware upload started (* kB)",
  "Einschalten": "Power on",
  "Mindestens 8 Zeichen, leer = unverändert": "At least 8 characters, empty = unchanged",
  "Die Anmeldung ist immer an (ab Werk admin / admin). Leer lassen = bleibt. Login vergessen: über USB den Befehl noauth senden, dann gilt wieder der Werks-Login.": "The login is always on (factory admin / admin). Leave empty = kept. Forgot the login: send the command noauth over USB, then the factory login applies again.",
  "Aus = AP nur als Rückfall, wenn das WLAN fehlt": "Off = AP only as a fallback when WiFi is missing",
  "aus": "off",
  "an": "on",
  "zu": "closed",
  "offen": "open",
  "ja": "yes",
  "nein": "no",
  "keine": "none",
  "nichts": "nothing",
  "nicht": "not",
  "läuft": "running"
});
// Network, MQTT and login cards of the node pages (temp, tanklevel, level, maxxfan, heater, alde, template).
vnI18nAdd('en', {
  'MQTT Settings (Home Assistant)': 'MQTT settings (Home Assistant)', 'MQTT-Broker': 'MQTT broker', 'Topic-Prefix': 'Topic prefix', 'Basis-Topic': 'Base topic',
  'Werte unter': 'Values under', ', Status unter': ', status under', '…, Status unter': '…, status under', 'Status unter': 'Status under', 'Befehle unter': 'Commands under',
  'Home-Assistant-Discovery': 'Home Assistant discovery', 'Auto-Discovery': 'Auto discovery', 'Discovery-Prefix': 'Discovery prefix', 'MQTT-Passwort löschen': 'Delete MQTT password',
  'Web-Oberfläche Login': 'Web interface login', 'Die Anmeldung ist immer an (ab Werk': 'The login is always on (factory default',
  '). Leere Felder behalten den gespeicherten Wert.': '). Empty fields keep the saved value.',
  '). Leere Felder behalten den gespeicherten Wert. Login vergessen: über USB den Befehl': '). Empty fields keep the saved value. Forgot the login: send the command',
  'im seriellen Monitor senden, dann gilt wieder der Werks-Login.': 'over USB in the serial monitor, then the factory login applies again.',
  'Web-Benutzer (leer = bleibt)': 'Web user (empty = kept)', 'Web-Passwort': 'Web password', 'Web-Login auf Werks-Login zurücksetzen': 'Reset web login to the factory login',
  'Speichern': 'Save', 'Speichern & Verbinden': 'Save & connect', 'Speichern & Neustart': 'Save & restart', 'Neustart': 'Restart',
  'Verbindungsstatus': 'Connection status', 'Letzter Abbruchgrund': 'Last disconnect reason', 'Absicherung': 'Security', 'WLAN-Verbindung': 'WiFi connection',
  'Gerätename (Hostname)': 'Device name (hostname)', 'Feste IP-Adresse': 'Static IP address', 'Feste IP (optional, leer = DHCP)': 'Static IP (optional, empty = DHCP)',
  'Subnetz': 'Subnet', 'DNS (leer = Gateway)': 'DNS (empty = gateway)',
  '8,5 dBm': '8.5 dBm', '17,5 dBm (Standard)': '17.5 dBm (default)', '19,5 dBm (Maximum)': '19.5 dBm (maximum)',
  'Bricht die Verbindung oft ab, zuerst eine niedrigere Stufe probieren.': 'If the connection drops often, try a lower level first.',
  'Bricht die Verbindung oft ab, zuerst 8,5 dBm probieren. Manche Boards (z. B. ESP32-C3 Super Mini) laufen mit weniger Leistung stabiler.':
    'If the connection drops often, try 8.5 dBm first. Some boards (e.g. ESP32-C3 Super Mini) run more stably with less power.',
  'Bricht die Verbindung oft ab, zuerst 8,5 dBm probieren. Der ESP32-C3 Super Mini läuft mit weniger Leistung stabiler. Nur 2,4-GHz-WLAN.':
    'If the connection drops often, try 8.5 dBm first. The ESP32-C3 Super Mini runs more stably with less power. 2.4 GHz WiFi only.',
  'Passwort (min. 8 Zeichen)': 'Password (min. 8 characters)', '(unverändert)': '(unchanged)', '(unverändert) AP:': '(unchanged) AP:', 'unverändert': 'unchanged',
  'Aus = AP nur als Notfall, wenn das WLAN 60 s nicht erreichbar ist. Das Gerät ist dann über seine IP im WLAN oder':
    'Off = AP only as an emergency fallback when the WiFi cannot be reached for 60 s. The device can then be reached via its IP in the WiFi or',
  'Aus = AP nur als Notfall, wenn das WLAN 60 s nicht erreichbar ist. Stabilere WLAN-Verbindung; das Gerät ist dann über seine IP im WLAN oder':
    'Off = AP only as an emergency fallback when the WiFi cannot be reached for 60 s. More stable WiFi connection; the device can then be reached via its IP in the WiFi or',
  'erreichbar.': '.', 'Zeit & Zugriff': 'Time & access', 'NTP-Server': 'NTP server', 'Zeitzone (POSIX)': 'Time zone (POSIX)',
  'Fehler beim Laden der Einstellungen': 'Error loading the settings', 'Fehler beim Laden': 'Error loading', 'Fehler beim Speichern': 'Error saving',
  'Neustart... Seite lädt in 10 s neu': 'Restarting... page reloads in 10 s', 'Gespeichert – Neustart...': 'Saved – restarting...', 'Gespeichert – Neustart …': 'Saved – restarting …',
  'Gespeichert – Neustart': 'Saved – restarting', '✓ Gespeichert – Gerät startet neu': '✓ Saved – device restarts', 'Gerät startet neu...': 'Device restarts...', 'Neustart …': 'Restarting …',
  'Wirklich neu starten? Nochmal tippen': 'Really restart? Tap again', '? Das Gerät startet neu.': '? The device restarts.',
  'Keine Verbindung': 'No connection', 'Befehl abgelehnt': 'Command refused', 'Befehl fehlgeschlagen': 'Command failed', 'Befehl gesendet': 'Command sent',
  'noch kein Wert': 'no value yet', 'nicht gefunden': 'not found', 'nicht verbunden': 'not connected', 'nicht vorhanden': 'not present', 'Übernehmen': 'Apply',
  'Setzen': 'Set', 'Starten': 'Start', 'Leeren': 'Clear', 'Herunterladen': 'Download', 'Zurücksetzen': 'Reset', 'Zurückgesetzt': 'Reset done', 'Suchen': 'Search',
  'Aktualisieren': 'Refresh', 'Aus': 'Off', 'An': 'On', 'Ja': 'Yes', 'Nein': 'No', 'Verbunden': 'Connected', 'Getrennt': 'Disconnected', 'Sensor': 'Sensor',
  'Temperatur': 'Temperature', 'Spannung': 'Voltage', 'Messung': 'Measurement', 'Intervall (Sekunden)': 'Interval (seconds)', 'Intervall 1-600 s': 'Interval 1-600 s',
  'Rohwert': 'Raw value', 'Rohdaten': 'Raw data', 'Glättungsfilter': 'Smoothing filter', 'Anzeige': 'Display', 'Modus': 'Mode', 'Modell': 'Model', 'Dauer': 'Duration',
  'Debug an': 'Debug on', 'Debug aus': 'Debug off', 'Log geleert': 'Log cleared', 'Download fehlgeschlagen': 'Download failed', 'Warnung': 'Warning',
  'Automatisch aktualisieren (alle 3 s)': 'Refresh automatically (every 3 s)',
  // texts the classic nodes send (event log, errors)
  'Web-Oberfläche nicht gespeichert (LittleFS voll oder nicht bereit)': 'Web interface not saved (LittleFS full or not ready)',
  'Web-Oberfläche nicht gespeichert': 'Web interface not saved', 'Web-Oberfläche nicht gespeichert: *': 'Web interface not saved: *',
  'Web-Oberfläche ersetzt (* kB)': 'Web interface replaced (* kB)', 'Dateisystem-Abbild geschrieben (* kB), Neustart': 'File system image written (* kB), restart',
  'LittleFS nicht beschreibbar': 'LittleFS not writable', 'Schreibfehler (Speicher voll?)': 'Write error (memory full?)',
  'Update über den IDE-Netzwerkport fehlgeschlagen (Fehler *)': 'Update over the IDE network port failed (error *)',
  'Einstellungen gespeichert, Neustart': 'Settings saved, restart',
  'vor *': '* ago',
  'MQTT über Ersatz-Broker *': 'MQTT via fallback broker *', '· seit *': '· for *', 'MQTT: Broker * weg, Ersatz-Broker *': 'MQTT: broker * gone, fallback broker *',
  'MQTT: Ersatz-Broker * weg, zurück zu *': 'MQTT: fallback broker * gone, back to *', 'MQTT: Broker * wieder da': 'MQTT: broker * back',
  'Ersatz-Broker (optional)': 'Fallback broker (optional)', 'Ersatz-Broker': 'Fallback broker', 'IP des Displays, z. B. 192.168.1.50': 'IP of the display, e.g. 192.168.1.50',
  'Ist der Broker 2 Minuten nicht erreichbar, verbindet sich das Gerät mit dem Ersatz-Broker (z. B. dem Display mit eingeschaltetem Broker) und wechselt zurück, sobald er wieder da ist. Leer = aus.':
    'If the broker cannot be reached for 2 minutes, the device connects to the fallback broker (e.g. the display with its broker switched on) and returns as soon as the broker is back. Empty = off.', 'die': 'the', 'und': 'and', 'vorheriger Start, nach *': 'previous start, after *', '* Starts zuvor, nach *': '* starts before, after *'
});
