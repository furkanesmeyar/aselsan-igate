/* ASELSAN iGate: panel, ekran ve ayar sayfalarının ortak kodu */
'use strict';

// Leaflet internetten (unpkg) gelir. Kurulum ağında internet yok: L tanımsız kalınca
// sayfanın geri kalanı (kaydet düğmeleri vb.) çalışsın diye her çağrıyı yutan sahte L.
// Haritalar gizlenir (style.css: .harita-yok).
if (typeof window.L === 'undefined') {
  const sahte = new Proxy(function () {}, { get: () => sahte, apply: () => sahte });
  window.L = sahte;
  document.documentElement.classList.add('harita-yok');
}

const A = (() => {
  const SYM = 'https://cdn.jsdelivr.net/gh/hessu/aprs-symbols@master/png/aprs-symbols-24-';
  // Koyu tema: aynı OSM katmanı CSS süzgeciyle koyulaştırılır (.harita-koyu, style.css)
  const OSM = ['https://{s}.tile.openstreetmap.org/{z}/{x}/{y}.png',
    '&copy; <a href="https://www.openstreetmap.org/copyright">OpenStreetMap</a>'];
  // store.h Result
  const SONUC = [
    ['aktarıldı', 'ok'], ['tekrar', 'muted'], ['süzüldü', 'warn'], ['sorgu', 'warn'], ['3. taraf', 'warn'],
    ['bozuk', 'bad'], ['aktarma kapalı', 'muted'], ['APRS-IS yok', 'bad'], ['gönderildi', 'ok'], ['bilgi', 'info'], ['uyarı', 'warn'],
    ['gönderildi', 'ok'], ['telsiz HATA', 'bad'], ['telsiz meşgul', 'warn'], ['cevap yok', 'bad'], ['uygun değil', 'warn'], ['sınır', 'warn'],
  ];
  const TUR = ['RF', 'BEACON', 'SİSTEM', 'RF TX'];

  async function get(u) {
    const r = await fetch(u, { cache: 'no-store' });
    if (!r.ok) throw new Error('HTTP ' + r.status);
    return r.json();
  }
  async function post(u, data) {
    const r = await fetch(u, { method: 'POST', body: data instanceof FormData ? data : new URLSearchParams(data || {}) });
    const j = await r.json().catch(() => ({ ok: false, hata: 'HTTP ' + r.status }));
    if (!j.ok) throw new Error(j.hata || 'Hata');
    return j;
  }
  const esc = s => String(s == null ? '' : s).replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
  function yas(s) {
    if (s == null || s < 0) return '—';
    if (s < 60) return s + ' sn';
    if (s < 3600) return Math.floor(s / 60) + ' dk';
    if (s < 86400) return Math.floor(s / 3600) + ' sa ' + Math.floor(s % 3600 / 60) + ' dk';
    return Math.floor(s / 86400) + ' gün ' + Math.floor(s % 86400 / 3600) + ' sa';
  }
  function km(a, b, c, d) {
    const R = 6371, r = x => x * Math.PI / 180;
    const h = Math.sin(r(c - a) / 2) ** 2 + Math.cos(r(a)) * Math.cos(r(c)) * Math.sin(r(d - b) / 2) ** 2;
    return 2 * R * Math.asin(Math.sqrt(h));
  }
  const kmYaz = k => k == null ? '—' : (k < 10 ? k.toFixed(1) : Math.round(k)) + ' km';

  // APRS sembolü (hessu/aprs-symbols sprite: 16 sütun, kod - 33)
  function sym(s, cls) {
    if (!s || s.length < 2) return '<span class="sym sym-yok ' + (cls || '') + '"></span>';
    const t = s[0], c = s.charCodeAt(1) - 33;
    if (c < 0 || c > 93) return '<span class="sym sym-yok ' + (cls || '') + '"></span>';
    const pos = i => '-' + (i % 16) * 24 + 'px -' + Math.floor(i / 16) * 24 + 'px';
    const sheet = t === '/' ? 0 : 1;
    let h = '<span class="sym ' + (cls || '') + '" style="background-image:url(' + SYM + sheet + '.png);background-position:' + pos(c) + '">';
    if (t !== '/' && t !== '\\') {
      const o = t.charCodeAt(0) - 33;
      if (o >= 0 && o <= 93) h += '<span class="sym-ust" style="background-image:url(' + SYM + '2.png);background-position:' + pos(o) + '"></span>';
    }
    return h + '</span>';
  }

  // Harita: istasyonlar çağrıya göre tutulur, her yenilemede yalnız değişen güncellenir
  function harita(el, opt) {
    opt = opt || {};
    if (opt.koyu) el.classList.add('harita-koyu');
    const m = L.map(el, { zoomControl: !opt.kiosk, attributionControl: true });
    L.tileLayer(OSM[0], { maxZoom: 18, attribution: OSM[1], subdomains: 'abc' }).addTo(m);
    m.setView([39.0, 35.0], 6);
    const markers = new Map(), lines = new Map();
    let ig = null, igMarker = null, fitted = false;

    function ikon(s, self) {
      const eski = (s.rf ? s.yr : s.y) > 1800;
      return L.divIcon({
        className: 'ist' + (self ? ' ist-ben' : '') + (s.n ? ' ist-nesne' : '') + (eski ? ' ist-eski' : '') + (s.rf ? ' ist-rf' : ' ist-is'),
        html: sym(s.s) + '<span class="ist-ad">' + esc(s.c) + '</span>',
        iconSize: [24, 24], iconAnchor: [12, 12], popupAnchor: [0, -12],
      });
    }
    function popup(s) {
      let h = '<b>' + esc(s.c) + '</b>' + (s.n ? ' <i>(bu cihazın nesnesi)</i>' : s.o ? ' <i>(nesne)</i>' : '') + '<br>';
      h += 'Son: ' + yas(s.y) + ' önce';
      if (s.rf) h += '<br>RF: ' + s.rf + ' paket' + (s.d ? ' · <b>doğrudan</b>' : ' · digi') + (s.p ? '<br><code>' + esc(s.p) + '</code>' : '');
      if (s.is) h += '<br>APRS-IS: ' + s.is + ' paket';
      if (ig) h += '<br>Uzaklık: ' + kmYaz(km(ig.lat, ig.lon, s.lat, s.lon));
      if (s.m) h += '<br><small>' + esc(s.m) + '</small>';
      h += '<br><a href="https://aprs.fi/#!call=a%2F' + encodeURIComponent(s.c) + '" target="_blank" rel="noopener">aprs.fi</a>';
      return h;
    }
    function guncelle(st, igate, ayar) {
      ayar = ayar || {};
      if (igate && igate.konumAyarli) {
        ig = { lat: igate.lat, lon: igate.lon };
        const s = { c: igate.cagri, s: igate.sembol, lat: ig.lat, lon: ig.lon, y: 0, yr: 0, rf: 1 };
        if (!igMarker) igMarker = L.marker([ig.lat, ig.lon], { icon: ikon(s, true), zIndexOffset: 1000 }).addTo(m).bindPopup('<b>' + esc(igate.cagri) + '</b><br>Bu iGate');
        else igMarker.setLatLng([ig.lat, ig.lon]);
      }
      const gor = new Set(), pts = [];
      if (ig) pts.push([ig.lat, ig.lon]);
      for (const s of st) {
        if (s.lat == null || (igate && s.c === igate.cagri)) continue;
        if (!s.rf && !ayar.is && !s.n) continue;
        if (ayar.maxYas && (s.rf ? s.yr : s.y) > ayar.maxYas) continue;
        gor.add(s.c);
        let mk = markers.get(s.c);
        const imza = s.s + '|' + ((s.rf ? s.yr : s.y) > 1800) + '|' + !!s.rf + '|' + !!s.n;
        if (!mk) {
          mk = L.marker([s.lat, s.lon], { icon: ikon(s) }).addTo(m).bindPopup('');
          mk._imza = imza;
          markers.set(s.c, mk);
        } else {
          mk.setLatLng([s.lat, s.lon]);
          if (mk._imza !== imza) { mk.setIcon(ikon(s)); mk._imza = imza; }
        }
        mk.getPopup().setContent(popup(s));
        if (s.rf || ayar.is) pts.push([s.lat, s.lon]);
        // iGate'e doğrudan duyulan RF istasyonları: çizgi
        let ln = lines.get(s.c);
        if (ig && s.rf && s.d && s.yr < 3600) {
          const ll = [[ig.lat, ig.lon], [s.lat, s.lon]];
          if (!ln) lines.set(s.c, L.polyline(ll, { color: '#2fbf71', weight: 2, opacity: .6, dashArray: '4 6' }).addTo(m));
          else ln.setLatLngs(ll);
        } else if (ln) { m.removeLayer(ln); lines.delete(s.c); }
      }
      for (const [c, mk] of markers) if (!gor.has(c)) { m.removeLayer(mk); markers.delete(c); }
      for (const [c, ln] of lines) if (!gor.has(c)) { m.removeLayer(ln); lines.delete(c); }
      if (!fitted && pts.length) {
        if (pts.length === 1) m.setView(pts[0], 10);
        else m.fitBounds(pts, { padding: [40, 40], maxZoom: 12 });
        fitted = true;
      }
    }
    function sigdir() { fitted = false; }
    return { m, guncelle, sigdir };
  }

  return { get, post, esc, yas, km, kmYaz, sym, harita, SONUC, TUR };
})();
