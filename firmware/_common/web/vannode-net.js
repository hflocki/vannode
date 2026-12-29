// Shared basics + cards WLAN/MQTT/AP (with vannode-net.html) and status/web login. Page sets VN_NET {prefix, host, hint},
// calls vnTabs(onSwitch), vnNetLoad(cfg) and vnNetLive(d). Function declarations only (hoisted).
function $(id) { return document.getElementById(id); }
function esc(s) {
    return String(s == null ? '' : s).replace(/[&<>"']/g, c => ({'&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;'}[c]));
}

function showToast(msg, isErr) {
    if (!String(msg == null ? '' : msg).trim()) return;
    const t = $('toast');
    if (!t) return;
    t.textContent = msg;
    t.classList.toggle('err', !!isErr);
    t.classList.add('show');
    clearTimeout(t._timer);
    t._timer = setTimeout(() => t.classList.remove('show'), 2500);
}
function vnTabs(onSwitch) {
    document.querySelectorAll('.tab').forEach(tab => {
        tab.addEventListener('click', () => {
            document.querySelectorAll('.tab').forEach(t => t.classList.remove('active'));
            document.querySelectorAll('.tab-content').forEach(c => c.classList.remove('active'));
            tab.classList.add('active');
            tab.scrollIntoView({block: 'nearest', inline: 'nearest'});   // more tabs than fit: the bar scrolls
            const box = $('tab-' + tab.dataset.tab);
            if (box) box.classList.add('active');
            if (onSwitch) onSwitch(tab.dataset.tab);
        });
    });
}
// Safari sends no page login with the WebSocket: token from /api/wstoken as ?t= (wsauth.h)
function wsOpen(cb) {
    fetch('/api/wstoken', {cache: 'no-store'}).then((r) => r.ok ? r.json() : {}).catch(() => ({})).then((j) =>
        cb(new WebSocket((location.protocol === 'https:' ? 'wss://' : 'ws://') + location.host + '/ws' + (j && j.t ? '?t=' + encodeURIComponent(j.t) : ''))));
}
async function postConfig(obj) {
    const resp = await fetch('/api/config', {
        method: 'POST',
        headers: {'Content-Type': 'application/json'},
        body: JSON.stringify(obj)
    });
    if (!resp.ok) {
        let msg = 'HTTP ' + resp.status;
        try { msg = (await resp.json()).error || msg; } catch (e) {}
        throw new Error(msg);
    }
    return resp.json().catch(() => ({}));
}

async function restartDevice() {
    try { await fetch('/api/restart', {method: 'POST'}); } catch (e) {}
    showToast('Neustart... Seite lädt in 10 s neu');
    setTimeout(() => location.reload(), 10000);
}

function vnNetSet(id, v) { const e = $(id); if (e) e.textContent = v; }
function vnNetLoad(cfg) {
    const net = (typeof VN_NET !== 'undefined' && VN_NET) || {};
    $('cfg-mqtt-server').value = cfg.mqtt_server || '';
    $('cfg-mqtt-port').value = cfg.mqtt_port || 1883;
    $('cfg-mqtt-fb').value = cfg.mqtt_fb || '';
    $('cfg-mqtt-user').value = cfg.mqtt_user || '';
    $('cfg-mqtt-prefix').value = cfg.mqtt_prefix || net.prefix || '';
    $('cfg-web-user').value = cfg.web_user || '';
    $('cfg-wifi-ssid').value = cfg.wifi_ssid || '';
    $('cfg-ap-ssid').value = cfg.ap_ssid || '';
    $('cfg-tx-power').value = String(cfg.wifi_tx_power || 70);
    $('cfg-ap-always').checked = !!cfg.ap_always;
    vnNetSet('fw-version', cfg.version || '--');
    vnNetSet('reset-reason', cfg.reset_reason || '--');
    const g = $('guard-row');
    if (g) g.style.display = cfg.guard === undefined ? 'none' : '';
    if (cfg.guard !== undefined) vnNetSet('guard', cfg.guard || 'OK');
}

function vnUptime(s) {
    const d = Math.floor(s / 86400), h = Math.floor((s % 86400) / 3600), m = Math.floor((s % 3600) / 60);
    return (d ? d + ' d ' : '') + (d || h ? h + ' h ' : '') + m + ' min';
}
function vnNetLive(d) {
    if (d.wifi !== undefined) vnNetSet('wifi-state', d.wifi || '--');
    if (d.rssi !== undefined) vnNetSet('wifi-rssi', d.rssi ? d.rssi + ' dBm' : '--');
    if (d.uptime !== undefined) vnNetSet('uptime', vnUptime(d.uptime || 0));
    const hr = $('heap-row');
    if (hr) hr.style.display = d.heap === undefined ? 'none' : '';
    if (d.heap !== undefined) vnNetSet('heap', Math.round((d.heap || 0) / 1024) + ' kB');
    if (d.wifi_drops !== undefined) vnNetSet('wifi-drops', d.wifi_drops);
    if (d.wifi_reason !== undefined) vnNetSet('wifi-reason', d.wifi_reason || '--');
}
async function saveLogin() {
    const cfg = {web_user: $('cfg-web-user').value.trim()};
    if ($('cfg-web-pass').value) cfg.web_pass = $('cfg-web-pass').value;
    try {
        await postConfig(cfg);
        showToast('Gespeichert – die Seite fragt nach dem neuen Login');
        setTimeout(() => location.reload(), 1500);   // applies at once, no restart
    } catch (e) {
        showToast('Fehler: ' + e.message, true);
    }
}
// Tab "Verbindung" (WLAN, MQTT, access point) in one request, the device restarts once.
// Empty password fields (and an empty AP name) keep the stored values
async function saveNet() {
    const cfg = {
        mqtt_server: $('cfg-mqtt-server').value.trim(),
        mqtt_port: parseInt($('cfg-mqtt-port').value) || 1883,
        mqtt_fb: $('cfg-mqtt-fb').value.trim(),
        mqtt_user: $('cfg-mqtt-user').value.trim(),
        mqtt_prefix: $('cfg-mqtt-prefix').value.trim().replace(/\/+$/, ''),
        wifi_ssid: $('cfg-wifi-ssid').value.trim(),
        wifi_tx_power: parseInt($('cfg-tx-power').value),
        ap_always: $('cfg-ap-always').checked
    };
    const apSsid = $('cfg-ap-ssid').value.trim();
    if (apSsid) cfg.ap_ssid = apSsid;
    if ($('cfg-mqtt-pass').value) cfg.mqtt_pass = $('cfg-mqtt-pass').value;
    if ($('cfg-wifi-pass').value) cfg.wifi_pass = $('cfg-wifi-pass').value;
    const apPass = $('cfg-ap-pass').value;
    if (apPass) {
        if (apPass.length < 8) { showToast('AP-Passwort: mindestens 8 Zeichen', true); return; }
        cfg.ap_pass = apPass;
    }
    try {
        await postConfig(cfg);
        showToast('Gespeichert – Neustart...');
        setTimeout(restartDevice, 800);
    } catch (e) {
        showToast('Fehler: ' + e.message, true);
    }
}
(function () {
    const net = (typeof VN_NET !== 'undefined' && VN_NET) || {};
    // Tab "Einstellungen": own cards of the page, then status and web login, then the system cards
    const sys = $('vn-system'), row = (l, id, a) => `<div class="info-row"${a || ''}><span class="info-label">${l}</span><span id="${id}">--</span></div>`;
    if (sys) sys.insertAdjacentHTML('beforebegin', '<div class="card"><div class="card-title">Status</div>' + row('Firmware', 'fw-version') + row('Laufzeit', 'uptime') +
        row('Freier Speicher', 'heap', ' id="heap-row"') + row('Letzter Neustart', 'reset-reason') + row('Absicherung', 'guard', ' id="guard-row" style="display:none"') + '</div>' +
        '<div class="card"><div class="card-title">Web-Login</div><div class="form-row">' +
        '<div class="form-group"><label>Benutzer</label><input type="text" id="cfg-web-user" autocomplete="off" autocapitalize="none"></div>' +
        '<div class="form-group"><label>Passwort</label><input type="password" id="cfg-web-pass" placeholder="(unverändert)" autocomplete="new-password"></div></div>' +
        '<div class="form-hint">Die Anmeldung ist immer an (ab Werk <code>admin</code> / <code>admin</code>). Leere Felder behalten den gespeicherten Wert. Login vergessen: über USB den Befehl <code>noauth</code> im seriellen Monitor senden, dann gilt wieder der Werks-Login.</div>' +
        '<div class="btn-row"><button class="btn btn-primary" onclick="saveLogin()">Speichern</button></div></div>');
    const p = $('cfg-mqtt-prefix');
    if (p && net.prefix) p.placeholder = net.prefix;
    const h = $('mqtt-prefix-hint');
    if (h) h.innerHTML = net.hint || 'Werte unter <code>&lt;prefix&gt;/&lt;key&gt;</code>, Status unter <code>&lt;prefix&gt;/status</code>';
    const n = $('vn-host');
    if (n && net.host) n.textContent = net.host + '.local';
})();
