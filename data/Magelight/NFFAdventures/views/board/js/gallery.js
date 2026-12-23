// Portrait images and the gallery lightbox.

// Portraits live in a per-save folder, so the engine sends the base path.
function portraitBase() {
  return (state.data && state.data.portraitBase) || '../../';
}

// ?v= changes when a portrait is retaken, so the cached image is not shown.
function portrait(hex, rev) {
  const q = rev ? ('?v=' + rev) : '';
  return portraitBase() + 'portraits/' + hex + '.png' + q;
}
function dossier(hex, rev) {
  const q = rev ? ('?v=' + rev) : '';
  return portraitBase() + 'dossiers/' + hex + '.png' + q;
}

// Roster card: a small copy of the latest dossier the engine makes (cards/, named by dossier rev).
function card(name) {
  return portraitBase() + 'cards/' + name;
}

// A photo that loads when it comes into view (js/lazy.js) and, if a file is missing, tries the
// next URL in turn, then shows a placeholder.
function photoImg(urls) {
  const list = urls.filter(Boolean);
  if (!list.length) return '<div class="ph">NPC</div>';
  return `<img alt="" data-src="${esc(list[0])}" data-next="${esc(list.slice(1).join('|'))}" onerror="fallbackShot(this)"/>`;
}
function fallbackShot(img) {
  const next = (img.dataset.next || '').split('|').filter(Boolean);
  if (next.length) {
    img.dataset.next = next.slice(1).join('|');
    img.src = next[0];
    return;
  }
  img.outerHTML = '<div class="ph">NPC</div>';
}
// A follower's portrait at card size: the card when made, else the dossier, else the mugshot.
function shotImgHtml(f) {
  return photoImg([f.card ? card(f.card) : '', dossier(f.formIdHex, f.portraitRev), portrait(f.formIdHex, f.portraitRev)]);
}

// Lightbox state. pendingList tells "still loading" apart from "no portraits".
const gallery = {
  open: false,
  formId: 0,
  name: '',
  list: [],
  index: 0,
  fading: false,
  confirm: false,
  pendingList: false,
  // Portrait file to open on once the list arrives; empty opens on the latest.
  pick: '',
};

function dossierLightboxOpen() {
  return !!gallery.open;
}

// Portrait ids are save times in milliseconds. The current portrait has none.
function formatPortraitWhen(id) {
  if (!id) return 'Latest accepted';
  const ms = Number(id);
  if (!Number.isFinite(ms) || ms <= 0) return 'Earlier portrait';
  try {
    const d = new Date(ms);
    if (Number.isNaN(d.getTime())) return 'Earlier portrait';
    return d.toLocaleString(undefined, { dateStyle: 'medium', timeStyle: 'short' });
  } catch (_) {
    return 'Earlier portrait';
  }
}

// Compare portraits by file name: the URLs differ in their ?v= and may in their base.
function portraitFileName(url) {
  return String(url || '').split('?')[0].split('/').pop();
}

// pick: a portrait URL to open on, such as the one a report shows.
function openDossierLightbox(formId, name, pick) {
  const lb = document.getElementById('dossierLightbox');
  if (!lb || !formId) return;
  gallery.open = true;
  gallery.pick = portraitFileName(pick);
  gallery.formId = formId;
  gallery.name = name || '';
  gallery.list = [];
  gallery.index = 0;
  gallery.confirm = false;
  gallery.pendingList = true;
  const nameEl = document.getElementById('dossierLbName');
  if (nameEl) nameEl.textContent = gallery.name || 'Portrait';
  hideGalleryConfirm();
  renderGalleryChrome();
  lb.hidden = false;
  call('listPortraits', String(formId));
}

// Clear the images too, so the next follower does not open on the last one's face.
function closeDossierLightbox() {
  const lb = document.getElementById('dossierLightbox');
  if (!lb || lb.hidden) return;
  gallery.open = false;
  gallery.pendingList = false;
  gallery.confirm = false;
  hideGalleryConfirm();
  lb.hidden = true;
  const img = document.getElementById('dossierLbImg');
  if (img) {
    img.classList.remove('fade');
    img.removeAttribute('src');
    img.alt = '';
    img.hidden = true;
  }
  const strip = document.getElementById('dossierLbStrip');
  if (strip) strip.innerHTML = '';
}

// The answer can arrive after the player has closed the lightbox.
function onPortraitList(list) {
  if (!gallery.open) return;
  gallery.pendingList = false;
  gallery.list = list || [];
  if (gallery.pick) {
    const i = gallery.list.findIndex(e =>
      portraitFileName(e.mug) === gallery.pick || portraitFileName(e.dossier) === gallery.pick);
    if (i >= 0) gallery.index = i;
    // Later lists (after a delete) keep the player's own place.
    gallery.pick = '';
  }
  if (gallery.index >= gallery.list.length) gallery.index = Math.max(0, gallery.list.length - 1);
  if (!gallery.list.length) {
    renderGalleryChrome();
    return;
  }
  showGalleryIndex(gallery.index, false);
}

function renderGalleryChrome() {
  const n = gallery.list.length;
  const latest = document.getElementById('dossierLbLatest');
  const count = document.getElementById('dossierLbCount');
  const prev = document.getElementById('dossierLbPrev');
  const next = document.getElementById('dossierLbNext');
  const del = document.getElementById('dossierLbDelete');
  const empty = document.getElementById('dossierLbEmpty');
  const img = document.getElementById('dossierLbImg');
  const cap = document.getElementById('dossierLbCap');
  const entry = gallery.list[gallery.index];
  if (latest) latest.hidden = !(entry && !entry.id);
  if (count) {
    count.textContent = n ? `${gallery.index + 1} / ${n}` : (gallery.pendingList ? '…' : '0 / 0');
  }
  if (prev) prev.disabled = n <= 1;
  if (next) next.disabled = n <= 1;
  if (del) del.disabled = !entry;
  if (empty) empty.hidden = n > 0 || gallery.pendingList;
  if (img && !n) img.hidden = true;
  if (cap) {
    if (gallery.pendingList) cap.textContent = 'Loading portraits…';
    else if (!entry) cap.textContent = '';
    else cap.textContent = formatPortraitWhen(entry.id);
  }
  renderGalleryStrip();
}

function renderGalleryStrip() {
  const strip = document.getElementById('dossierLbStrip');
  if (!strip) return;
  strip.innerHTML = gallery.list.map((e, i) => {
    const src = e.mug || e.dossier || '';
    return `<button type="button" class="dossier-lb-thumb${i === gallery.index ? ' on' : ''}" data-gi="${i}" title="${esc(formatPortraitWhen(e.id))}">${photoImg([src])}</button>`;
  }).join('');
  const on = strip.querySelector('.dossier-lb-thumb.on');
  if (on && typeof on.scrollIntoView === 'function') {
    on.scrollIntoView({ inline: 'center', block: 'nearest', behavior: 'smooth' });
  }
}

function showGalleryIndex(i, animate) {
  if (!gallery.list.length) {
    gallery.index = 0;
    renderGalleryChrome();
    return;
  }
  const next = Math.max(0, Math.min(gallery.list.length - 1, i));
  const entry = gallery.list[next];
  const img = document.getElementById('dossierLbImg');
  if (!img || !entry) return;
  const apply = () => {
    gallery.index = next;
    img.hidden = false;
    img.src = entry.dossier || entry.mug || '';
    img.alt = gallery.name ? (`Dossier — ${gallery.name}`) : 'Dossier';
    img.classList.remove('fade');
    renderGalleryChrome();
  };
  if (!animate || gallery.fading) {
    apply();
    return;
  }
  gallery.fading = true;
  img.classList.add('fade');
  setTimeout(() => {
    apply();
    gallery.fading = false;
  }, 180);
}

function galleryStep(delta) {
  if (gallery.list.length <= 1) return;
  const n = gallery.list.length;
  showGalleryIndex((gallery.index + delta + n) % n, true);
}

function hideGalleryConfirm() {
  const el = document.getElementById('dossierLbConfirm');
  if (el) el.hidden = true;
  gallery.confirm = false;
}

function showGalleryConfirm() {
  if (!gallery.list[gallery.index]) return;
  const el = document.getElementById('dossierLbConfirm');
  if (el) el.hidden = false;
  gallery.confirm = true;
}

function confirmGalleryDelete() {
  const entry = gallery.list[gallery.index];
  if (!entry || !gallery.formId) return;
  hideGalleryConfirm();
  call('deletePortrait', { formId: gallery.formId, id: entry.id || '' });
}
(function wireDossierLightbox() {
  const lb = document.getElementById('dossierLightbox');
  if (!lb) return;
  const closeBtn = document.getElementById('dossierLbClose');
  const prev = document.getElementById('dossierLbPrev');
  const next = document.getElementById('dossierLbNext');
  const del = document.getElementById('dossierLbDelete');
  const cancel = document.getElementById('dossierLbConfirmCancel');
  const ok = document.getElementById('dossierLbConfirmOk');
  const strip = document.getElementById('dossierLbStrip');
  const confirm = document.getElementById('dossierLbConfirm');

  lb.addEventListener('click', (e) => {
    if (e.target === lb) closeDossierLightbox();
  });
  if (closeBtn) closeBtn.onclick = (e) => { e.stopPropagation(); closeDossierLightbox(); };
  if (prev) prev.onclick = (e) => { e.stopPropagation(); galleryStep(-1); };
  if (next) next.onclick = (e) => { e.stopPropagation(); galleryStep(1); };
  if (del) del.onclick = (e) => { e.stopPropagation(); showGalleryConfirm(); };
  if (cancel) cancel.onclick = (e) => { e.stopPropagation(); hideGalleryConfirm(); };
  if (ok) ok.onclick = (e) => { e.stopPropagation(); confirmGalleryDelete(); };
  if (confirm) {
    confirm.addEventListener('click', (e) => {
      if (e.target === confirm) hideGalleryConfirm();
    });
  }
  if (strip) {
    strip.addEventListener('click', (e) => {
      const btn = e.target.closest('.dossier-lb-thumb');
      if (!btn) return;
      e.stopPropagation();
      const i = Number(btn.dataset.gi);
      if (Number.isFinite(i)) showGalleryIndex(i, true);
    });
  }
  document.addEventListener('keydown', (e) => {
    if (!dossierLightboxOpen()) return;
    if (e.key === 'Escape') {
      e.preventDefault();
      e.stopPropagation();
      if (gallery.confirm) hideGalleryConfirm();
      else closeDossierLightbox();
      return;
    }
    if (gallery.confirm) return;
    if (e.key === 'ArrowLeft') { e.preventDefault(); galleryStep(-1); }
    else if (e.key === 'ArrowRight') { e.preventDefault(); galleryStep(1); }
  }, true);
})();
