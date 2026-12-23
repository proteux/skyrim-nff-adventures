// Config tab > Display: interface size (a Magelight device scale the DLL applies and keeps in
// NFFAdventures.ini) and colour theme (css/themes.css, kept in this page's localStorage).

const THEMES = [
  { id: 'nightfall', name: 'Nightfall' },
  { id: 'dusk', name: 'Dusk' },
  { id: 'ember', name: 'Ember' },
  { id: 'contrast', name: 'High contrast' },
  { id: 'parchment', name: 'Parchment' },
];
const SCALE_STEPS = [100, 125, 150, 175, 200, 250, 300];
// A size change reloads the page; this brings the player back to where they were.
const RETURN_KEY = 'nffaReturn';
const RETURN_MAX_AGE_MS = 60000;

function currentTheme() {
  const t = document.documentElement.dataset.theme;
  return THEMES.some(x => x.id === t) ? t : 'nightfall';
}

function setTheme(id) {
  if (!THEMES.some(x => x.id === id)) id = 'nightfall';
  if (id === 'nightfall') delete document.documentElement.dataset.theme;
  else document.documentElement.dataset.theme = id;
  try { localStorage.setItem('nffaTheme', id); } catch (e) { /* storage off: this visit only */ }
  renderDisplay();
}

function pct(scale) {
  return Math.round((Number(scale) || 1) * 100);
}

function setUiScale(value) {
  try {
    const pane = document.getElementById('pane-config');
    localStorage.setItem(RETURN_KEY, JSON.stringify({ tab: state.tab, scroll: pane ? pane.scrollTop : 0, at: Date.now() }));
  } catch (e) { /* the page still rescales; it just opens on the Board tab */ }
  call('setUiScale', String(value));
}

// After a rescale reload, go back to the tab the player changed it from.
function restoreAfterRescale() {
  let saved = null;
  try {
    saved = JSON.parse(localStorage.getItem(RETURN_KEY) || 'null');
    localStorage.removeItem(RETURN_KEY);
  } catch (e) { saved = null; }
  if (!saved || !saved.tab || Date.now() - Number(saved.at || 0) > RETURN_MAX_AGE_MS) return;
  if (!document.querySelector(`.tab[data-tab="${saved.tab}"]:not([hidden])`)) return;
  setTab(saved.tab);
  const pane = document.getElementById('pane-' + saved.tab);
  if (pane && saved.scroll) pane.scrollTop = saved.scroll;
}

let displayRestored = false;

function renderDisplay() {
  const ui = state.data?.ui || {};
  const scaleBox = document.getElementById('displayScale');
  const now = document.getElementById('displayScaleNow');
  const hint = document.getElementById('displayScaleHint');
  if (scaleBox) {
    const supported = !!ui.scaleSupported;
    const setting = Number(ui.setting) || 0;
    const maxPct = pct(ui.maxFit || 1);
    const steps = SCALE_STEPS.filter(p => p <= maxPct);
    if (setting > 0 && !steps.includes(setting)) steps.push(setting);
    steps.sort((a, b) => a - b);
    const btn = (value, label, on, title) =>
      `<button type="button" data-scale="${value}" class="${on ? 'on' : ''}"${supported ? '' : ' disabled'}` +
      `${title ? ` title="${esc(title)}"` : ''}>${esc(label)}</button>`;
    scaleBox.innerHTML =
      btn('auto', `Auto · ${pct(ui.auto || 1)}%`, setting === 0, 'Same size as the board at 1080p') +
      steps.map(p => btn(p, p + '%', setting === p, p > maxPct ? 'Capped to fit this screen' : '')).join('');
    scaleBox.querySelectorAll('button[data-scale]').forEach(b => {
      b.onclick = () => {
        if (b.classList.contains('on')) return;
        setUiScale(b.dataset.scale);
      };
    });
    if (now) {
      now.textContent = supported ? `Now ${pct(ui.effective || 1)}%` : '';
      now.title = ui.width ? `${ui.width}×${ui.height} screen` : '';
    }
    if (hint) {
      hint.textContent = supported
        ? 'Auto matches 1080p on any screen. Larger sizes stop where the board would no longer fit.'
        : 'Interface size needs Magelight UI 0.31.7 or newer.';
    }
  }

  const themeBox = document.getElementById('displayTheme');
  if (themeBox) {
    const cur = currentTheme();
    themeBox.innerHTML = THEMES.map(t =>
      `<button type="button" class="theme-pick${t.id === cur ? ' on' : ''}" data-theme-pick="${t.id}"` +
      ` role="radio" aria-checked="${t.id === cur}"><span class="sw" aria-hidden="true"><i></i></span>${esc(t.name)}</button>`
    ).join('');
    themeBox.querySelectorAll('button[data-theme-pick]').forEach(b => {
      b.onclick = () => setTheme(b.dataset.themePick);
    });
  }

  if (!displayRestored && state.data) {
    displayRestored = true;
    restoreAfterRescale();
  }
}
