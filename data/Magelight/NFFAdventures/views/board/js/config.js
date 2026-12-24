// Config tab: status tables and mutation controls.

function configStatusClass(ok, warn) {
  if (warn) return 'warn';
  return ok ? 'ok' : 'miss';
}

function configStatusLabel(ok, warn) {
  if (warn) return 'Warn';
  return ok ? 'Ready' : 'Missing';
}

function configRowsHtml(rows) {
  return rows.map(row => {
    const st = configStatusClass(!!row.ok, !!row.warn);
    const role = String(row.role || '').trim();
    const roleClass = role.toLowerCase() === 'required' ? ' required' : '';
    const roleHtml = role
      ? `<span class="role-chip${roleClass}">${esc(role)}</span>`
      : '<span class="muted">—</span>';
    return `<tr>
      <td class="status"><span class="pill-tag ${st === 'ok' ? 'ok' : st === 'warn' ? 'trait' : 'bad'}">${esc(configStatusLabel(!!row.ok, !!row.warn))}</span></td>
      <td class="who">${esc(row.label || row.id || '—')}</td>
      <td>${roleHtml}</td>
      <td class="detail">${esc(row.note || '')}</td>
    </tr>`;
  }).join('');
}

function renderConfigRows(tbodyId, rows) {
  const body = document.getElementById(tbodyId);
  if (!body) return;
  const list = rows || [];
  body.innerHTML = list.length ? configRowsHtml(list)
    : '<tr><td class="empty-cell" colspan="4">No data</td></tr>';
}

const plural = (n, one, many) => `${n} ${n === 1 ? one : many}`;

function addonHtml(a) {
  const by = [a.version && `v${a.version}`, a.author && `by ${a.author}`,
    !a.error && plural(a.mutations, 'mutation', 'mutations'), a.name !== a.file && a.file].filter(Boolean).join(' · ');
  const notes = a.error
    ? `<p class="addon-note bad">Not loaded. ${esc(a.error)}</p>`
    : (a.warnings || []).length
      ? `<ul class="addon-note">${a.warnings.map(w => `<li>${esc(w)}</li>`).join('')}</ul>` : '';
  const rows = (a.rows || []).length
    ? `<div class="hist-scroll"><table class="data-table config-table">
        <thead><tr><th>Status</th><th>Needs</th><th>Role</th><th>Notes</th></tr></thead>
        <tbody>${configRowsHtml(a.rows)}</tbody></table></div>`
    : a.error ? '' : '<p class="hint">Needs nothing else.</p>';
  return `<div class="addon"><div class="addon-head"><span class="name">${esc(a.name)}</span><span class="by">${esc(by)}</span></div>${notes}${rows}</div>`;
}

function renderAddons(cfg) {
  const list = cfg.addons || [];
  const host = document.getElementById('addonList');
  if (host) host.innerHTML = list.length ? list.map(addonHtml).join('') : '<p class="hint">No add-ons installed.</p>';
  const count = document.getElementById('addonCount');
  if (count) count.textContent = list.length ? `${list.length} installed` : '';
  const author = document.getElementById('addonAuthor');
  if (author) author.hidden = !cfg.authorControls;
  if (cfg.authorControls) renderAddonAuthor(cfg);
}

// Keeps the choice when the options are rebuilt.
function fillSelect(select, options) {
  const html = options.map(o => `<option value="${esc(String(o.value))}">${esc(o.label)}</option>`).join('');
  if (select.dataset.html === html) return;
  const was = select.value;
  select.innerHTML = html;
  select.dataset.html = html;
  if (options.some(o => String(o.value) === was)) select.value = was;
  rebuildSelectCombo(select);
}

function renderAddonAuthor() {
  const who = document.getElementById('addonFollower');
  const what = document.getElementById('addonMutation');
  if (!who || !what) return;
  fillSelect(who, (state.data?.roster || []).map(f => ({ value: f.formId, label: f.name })));
  // Packs come after the built-ins; authors want theirs first.
  const rows = (state.data?.mutationWeights || []).slice()
    .sort((a, b) => Number(b.id.includes(':')) - Number(a.id.includes(':')));
  fillSelect(what, rows.map(r => ({ value: r.id, label: `${r.label} (${r.group || 'other'})` })));
  renderAddonHeld();
}

function renderAddonHeld() {
  const host = document.getElementById('addonHeld');
  const fid = document.getElementById('addonFollower')?.value;
  if (!host) return;
  const held = state.data?.config?.held?.[fid] || [];
  host.innerHTML = held.length
    ? 'Has: ' + held.map(m => `<button type="button" data-mut="${esc(m.id)}" title="Click to remove">${esc(m.label)} ×</button>`).join('')
    : 'No mutations';
}

function bindAddonControls() {
  const who = document.getElementById('addonFollower');
  const what = document.getElementById('addonMutation');
  who?.addEventListener('change', renderAddonHeld);
  document.getElementById('addonGive')?.addEventListener('click', () => {
    if (who.value && what.value) call('giveMutation', { formId: Number(who.value), id: what.value });
  });
  document.getElementById('addonReload')?.addEventListener('click', () => call('reloadPacks', ''));
  document.getElementById('addonHeld')?.addEventListener('click', e => {
    const mut = e.target.closest('[data-mut]');
    if (mut) call('removeMutation', { formId: Number(who.value), id: mut.dataset.mut });
  });
}

function renderConfig() {
  const cfg = state.data?.config || {};
  const overlays = cfg.overlays || {};
  const oddsOn = !!cfg.authorControls;
  const banner = document.getElementById('configOverlayBanner');
  const hint = document.getElementById('configOverlayHint');
  const mark = document.getElementById('configOverlayMark');
  const sub = document.getElementById('configSub');
  const ver = document.getElementById('configVersion');
  if (ver) ver.textContent = state.data?.version || '—';

  const overrideOk = !!overlays.overrideReady;
  let bannerClass = '';
  let showBanner = false;
  if (!overrideOk) {
    showBanner = true;
    bannerClass = 'warn';
    if (mark) mark.textContent = 'Override';
  } else if (!overlays.anyPack) {
    showBanner = true;
    bannerClass = 'warn';
    if (mark) mark.textContent = 'Packs';
  }
  if (banner) {
    banner.classList.toggle('show', showBanner);
    banner.classList.toggle('warn', bannerClass === 'warn');
    banner.classList.toggle('bad', false);
  }
  if (hint) {
    hint.textContent = overlays.hint || (overrideOk
      ? 'Override ready — scars paint via AddOverlays.'
      : 'Check RaceMenu Override.');
  }
  if (sub) {
    const missing = (cfg.plugins || []).filter(p => p.role === 'required' && !p.ok).length;
    const mutPct = state.data?.mutationChancePercent;
    const attention = (cfg.addons || []).filter(a => a.attention).length;
    const mutLabel = attention ? plural(attention, 'add-on needs', 'add-ons need') + ' attention'
      : !oddsOn ? 'soft deps'
      : (mutPct == null || mutPct < 0) ? 'auto odds' : (mutPct + '% odds');
    sub.textContent = missing ? (missing + ' required missing') : mutLabel;
  }

  // Change odds and weights are testing tools: debug builds and [Packs] AuthorMode only.
  const mutSection = document.getElementById('configMutSection');
  if (mutSection) mutSection.hidden = !oddsOn;
  if (oddsOn) {
    syncMutChanceControls(state.data?.mutationChancePercent);
    renderMutationWeightControls(state.data?.mutationWeights || cfg.mutationWeights || []);
  }
  renderConfigRows('configPlugins', cfg.plugins || []);
  renderAddons(cfg);
  renderConfigRows('configPacks', cfg.packs || []);
}

function mutChanceLabel(pct) {
  if (pct == null || pct < 0) return 'Auto';
  return pct + '%';
}

function syncMutChanceControls(pct) {
  const slider = document.getElementById('configMutChance');
  const val = document.getElementById('configMutChanceVal');
  const autoBtn = document.getElementById('configMutChanceAuto');
  const isAuto = pct == null || pct < 0;
  if (val) val.textContent = mutChanceLabel(pct);
  if (autoBtn) autoBtn.classList.toggle('on', isAuto);
  if (!slider) return;
  if (isAuto) {
    // Visual mid-ish for "auto" without claiming a fixed percent.
    if (document.activeElement !== slider) slider.value = '15';
  } else if (document.activeElement !== slider) {
    slider.value = String(pct);
  }
}

// These controls are never rebuilt, so bind them once.
let mutChanceBound = false;
function bindMutChanceControls() {
  if (mutChanceBound) return;
  mutChanceBound = true;
  const slider = document.getElementById('configMutChance');
  const autoBtn = document.getElementById('configMutChanceAuto');
  const resetW = document.getElementById('configMutWeightsReset');
  const mutSearch = document.getElementById('configMutSearch');
  if (mutSearch) {
    mutSearch.addEventListener('input', () => {
      state.config.mutQ = mutSearch.value || '';
      const rows = state.data?.mutationWeights
        || state.data?.config?.mutationWeights
        || [];
      renderMutationWeightControls(rows);
    });
  }
  if (slider) {
    slider.addEventListener('input', () => {
      const pct = Number(slider.value);
      const val = document.getElementById('configMutChanceVal');
      if (val) val.textContent = mutChanceLabel(pct);
      if (autoBtn) autoBtn.classList.remove('on');
    });
    slider.addEventListener('change', () => {
      call('setMutationChance', String(slider.value));
    });
  }
  if (autoBtn) {
    autoBtn.addEventListener('click', () => {
      call('setMutationChance', '-1');
    });
  }
  if (resetW) {
    resetW.addEventListener('click', () => {
      call('clearMutationWeights', '');
    });
  }
}

function mutWeightLabel(w, ownRoll) {
  if (w == null || w < 0) return 'Auto';
  if (w === 0) return 'Off';
  return String(Math.round(w * 10) / 10) + (ownRoll ? '%' : '');
}

// Weights below 0 mean "use the catalog default"; 100 and up means "only this one".
function mutWeightMode(w) {
  if (w == null || w < 0) return 'auto';
  if (Number(w) === 0) return 'off';
  if (Number(w) >= 100) return 'solo';
  return 'custom';
}

function mutWeightChips(row) {
  const chips = [];
  if (row.onSuccess) chips.push('<span class="config-chip ok">ok</span>');
  if (row.onFail) chips.push('<span class="config-chip fail">fail</span>');
  if (row.minTier) chips.push(`<span class="config-chip tier">T${esc(String(row.minTier))}+</span>`);
  return chips.length ? `<div class="chips">${chips.join('')}</div>` : '';
}

function renderMutationWeightControls(rows) {
  const host = document.getElementById('configMutWeights');
  if (!host) return;
  const q = (state.config.mutQ || '').trim().toLowerCase();
  const all = rows || [];
  const list = !q ? all : all.filter(row => {
    const hay = [row.id, row.label, row.group].join(' ').toLowerCase();
    return hay.includes(q);
  });
  if (!all.length) {
    host.innerHTML = '<div class="hint">Weights unavailable until native refresh.</div>';
    return;
  }
  if (!list.length) {
    host.innerHTML = '<div class="hint">No mutations match this name filter.</div>';
    return;
  }
  let html = '';
  let lastGroup = null;
  for (const row of list) {
    const id = row.id || '';
    const label = row.label || id;
    const group = row.group || '';
    if (group && group !== lastGroup) {
      lastGroup = group;
      html += `<div class="config-mut-group">${esc(group)}</div>`;
    }
    // Some packs' mutations roll by themselves: then these are percentages.
    const own = !!row.ownRoll;
    const pct = x => Math.round(Number(x || 0) * 100);
    const defW = own ? pct(Math.max(row.chanceSuccess, row.chanceFail)) : Number(row.defaultWeight || 0);
    const w = row.weight;
    const auto = (w == null || w < 0);
    const mode = mutWeightMode(w);
    const shown = auto ? Math.min(100, Math.max(0, defW)) : Math.min(100, Math.max(0, Number(w)));
    const title = own ? `Its own roll: ${pct(row.chanceSuccess)}% on success, ${pct(row.chanceFail)}% on failure`
      : `Catalog default: ${defW}`;
    html += `<div class="config-mut-weight-row" data-id="${esc(id)}" data-own="${own ? 1 : 0}" title="${esc(title)}">
      <div class="meta">
        <div class="id">${esc(label)}</div>
        ${mutWeightChips(row)}
      </div>
      <input type="range" min="0" max="100" step="1" value="${shown}" ${auto ? 'data-auto="1"' : ''} />
      <span class="config-mut-val">${esc(mutWeightLabel(w, own))}</span>
      <div class="config-seg" role="group" aria-label="${esc(label)} weight mode">
        <button type="button" class="mut-off${mode === 'off' ? ' on' : ''}" data-mode="off">Off</button>
        <button type="button" class="mut-auto${mode === 'auto' ? ' on' : ''}" data-mode="auto">Auto</button>
        <button type="button" class="mut-solo solo${mode === 'solo' ? ' on' : ''}" data-mode="solo">Solo</button>
      </div>
    </div>`;
  }
  host.innerHTML = html;

  host.querySelectorAll('.config-mut-weight-row').forEach(row => {
    const id = row.dataset.id;
    const slider = row.querySelector('input[type="range"]');
    const val = row.querySelector('.config-mut-val');
    const offBtn = row.querySelector('.mut-off');
    const autoBtn = row.querySelector('.mut-auto');
    const soloBtn = row.querySelector('.mut-solo');
    if (slider) {
      slider.addEventListener('input', () => {
        if (val) val.textContent = mutWeightLabel(Number(slider.value), row.dataset.own === '1');
        offBtn?.classList.toggle('on', Number(slider.value) === 0);
        autoBtn?.classList.remove('on');
        soloBtn?.classList.toggle('on', Number(slider.value) >= 100);
      });
      slider.addEventListener('change', () => {
        call('setMutationWeight', { id, weight: Number(slider.value) });
      });
    }
    if (offBtn) {
      offBtn.addEventListener('click', () => {
        call('setMutationWeight', { id, weight: 0 });
      });
    }
    if (autoBtn) {
      autoBtn.addEventListener('click', () => {
        call('setMutationWeight', { id });
      });
    }
    if (soloBtn) {
      soloBtn.addEventListener('click', () => {
        call('soloMutationWeight', { id, weight: 100 });
      });
    }
  });
}

// Leftover photo booth copies. Removing takes the ones that were listed, so the player sees who goes.
let stuckCopies = [];

function onStuckCopies(list) {
  stuckCopies = Array.isArray(list) ? list : [];
  const n = stuckCopies.length;
  const counts = new Map();
  stuckCopies.forEach(c => counts.set(c.name || 'Unnamed', (counts.get(c.name || 'Unnamed') || 0) + 1));
  document.getElementById('copiesFound').textContent = n
    ? [...counts].map(([name, k]) => k > 1 ? `${name} (${k})` : name).join(', ')
    : 'None found near you.';
  const remove = document.getElementById('copiesRemove');
  remove.hidden = !n;
  remove.textContent = `Remove ${plural(n, 'copy', 'copies')}`;
}

function bindStuckCopies() {
  document.getElementById('copiesFind')?.addEventListener('click', () => call('findStuckCopies', ''));
  document.getElementById('copiesRemove')?.addEventListener('click', e => {
    call('removeStuckCopies', stuckCopies.map(c => c.id));
    stuckCopies = [];
    e.currentTarget.hidden = true;
    document.getElementById('copiesFound').textContent = '';
  });
}
