// History tab (debug builds only): help, event log, traits, relationships, stats, debug.

function histQuery(s) {
  return String(s || '').trim().toLowerCase();
}

// Everything but the help panel is a debug view.
function setHistSub(sub) {
  const debugOn = !!(state.data && state.data.debugCommands);
  const allowed = debugOn
    ? ['prefs', 'events', 'traits', 'relationships', 'stats', 'debug']
    : ['prefs'];
  if (!allowed.includes(sub)) sub = 'prefs';
  state.hist.sub = sub;

  document.querySelectorAll('.hist-sub').forEach(btn => {
    const on = btn.dataset.hist === sub;
    btn.classList.toggle('on', on);
    btn.setAttribute('aria-selected', on ? 'true' : 'false');
  });
  document.querySelectorAll('[data-hist-panel]').forEach(panel => {
    const on = panel.dataset.histPanel === sub;
    panel.classList.toggle('on', on);
    panel.hidden = !on;
  });
  const label = document.getElementById('histSubLabel');
  if (label) label.textContent = HIST_SUB_LABEL[sub] || sub;
}

const ROMAN = ['I', 'II', 'III', 'IV', 'V', 'VI', 'VII', 'VIII'];

// The History tab is a debug tool: release builds hide it and number the other tabs without a gap.
function syncHistTabVisibility(debugOn) {
  const tab = document.querySelector('.tab[data-tab="settings"]');
  if (tab) tab.hidden = !debugOn;
  if (!debugOn && state.tab === 'settings') setTab('board');
  let n = 0;
  document.querySelectorAll('#tabs .tab').forEach(t => {
    if (t.hidden) return;
    const num = t.querySelector('.num');
    if (num) num.textContent = ROMAN[n] || String(n + 1);
    n++;
  });
}

function syncHistDebugVisibility() {
  const debugOn = !!(state.data && state.data.debugCommands);
  syncHistTabVisibility(debugOn);
  document.querySelectorAll('.hist-sub').forEach(btn => {
    if (btn.dataset.hist === 'prefs') {
      btn.hidden = false;
      return;
    }
    btn.hidden = !debugOn;
  });
  if (!debugOn && state.hist.sub !== 'prefs') setHistSub('prefs');
  else setHistSub(state.hist.sub);
}

// The mission the debug force-complete buttons act on.
function activeMissionLabel() {
  const list = state.data?.active || [];
  if (!state.activeId) return null;
  return list.find(x => x.id === state.activeId) || null;
}

function renderHistEvents() {
  const body = document.getElementById('mutationHistory');
  const meta = document.getElementById('histEventMeta');
  if (!body) return;
  const events = state.data?.mutationsDebug?.history || [];
  const q = histQuery(state.hist.eventQ);
  const filter = state.hist.eventFilter || 'all';
  const filtered = events.filter(e => {
    const kind = e.kind === 'bond' ? 'bond' : 'mut';
    if (filter === 'mut' && kind !== 'mut') return false;
    if (filter === 'bond' && kind !== 'bond') return false;
    if (filter === 'ok' && !e.success) return false;
    if (filter === 'fail' && e.success) return false;
    if (!q) return true;
    const hay = [e.who, e.mission, e.detail, e.kind, e.whenLabel].join(' ').toLowerCase();
    return hay.includes(q);
  });

  document.querySelectorAll('#histEventFilters .hist-filter').forEach(btn => {
    btn.classList.toggle('on', btn.dataset.filter === filter);
  });
  if (meta) {
    meta.textContent = filtered.length === events.length
      ? `${events.length} event${events.length === 1 ? '' : 's'} · newest first`
      : `Showing ${filtered.length} of ${events.length}`;
  }

  if (!events.length) {
    body.innerHTML = `<tr><td class="empty-cell" colspan="6">No mutation events yet — force-complete a mission to populate.</td></tr>`;
    return;
  }
  if (!filtered.length) {
    body.innerHTML = `<tr><td class="empty-cell" colspan="6">No events match this filter.</td></tr>`;
    return;
  }
  body.innerHTML = filtered.map(e => {
    const kind = e.kind === 'bond' ? 'bond' : 'mut';
    const when = e.whenLabel || (e.when != null ? ('day ' + Number(e.when).toFixed(2)) : '—');
    return `<tr>
      <td class="muted">${esc(when)}</td>
      <td class="who">${esc(e.who || '?')}</td>
      <td><span class="pill-tag ${kind === 'bond' ? 'rel' : 'trait'}">${kind === 'bond' ? 'Relationship' : 'Trait'}</span></td>
      <td><span class="pill-tag ${e.success ? 'ok' : 'bad'}">${e.success ? 'Success' : 'Fail'}</span></td>
      <td class="muted">${esc(e.mission || '—')}</td>
      <td class="detail">${esc(e.detail || '—')}</td>
    </tr>`;
  }).join('');
}

function resetFollowerMutations(formId, key, name) {
  const id = Number(formId) || 0;
  const k = String(key || '');
  if (!id && !k) return;
  // No window.confirm — Magelight CEF often swallows it and the click never reaches native.
  call('resetMutations', { formId: id, key: k });
}

function renderHistTraits() {
  const body = document.getElementById('mutationTraits');
  const meta = document.getElementById('histTraitMeta');
  if (!body) return;
  const followers = state.data?.mutationsDebug?.followers || [];
  const q = histQuery(state.hist.traitQ);
  const filtered = followers.filter(f => {
    if (!q) return true;
    const hay = [f.name, f.key, ...(f.muts || [])].join(' ').toLowerCase();
    return hay.includes(q);
  });
  if (meta) {
    meta.textContent = filtered.length === followers.length
      ? `${followers.length} follower${followers.length === 1 ? '' : 's'} with lasting traits`
      : `Showing ${filtered.length} of ${followers.length}`;
  }
  if (!followers.length) {
    body.innerHTML = `<tr><td class="empty-cell" colspan="5">No lasting traits on the roster yet.</td></tr>`;
    return;
  }
  if (!filtered.length) {
    body.innerHTML = `<tr><td class="empty-cell" colspan="5">No traits match this filter.</td></tr>`;
    return;
  }
  body.innerHTML = filtered.map(f => {
    const muts = f.muts || [];
    const mutHtml = muts.length
      ? `<div class="mut-list">${muts.map(m => `<span class="pill-tag trait">${esc(m)}</span>`).join('')}</div>`
      : `<span class="muted">—</span>`;
    const talks = f.pendingTalks != null ? String(f.pendingTalks) : '0';
    const gear = f.gear != null ? String(f.gear) : '0';
    const formId = Number(f.formId) || 0;
    const key = f.key || '';
    const resetBtn = (formId || key)
      ? `<button type="button" class="btn ghost btn-reset-mut" data-formid="${formId}" data-key="${esc(key)}" data-name="${esc(f.name || key || '')}">Reset</button>`
      : `<span class="muted">—</span>`;
    return `<tr>
      <td class="who">${esc(f.name || f.key || '?')}</td>
      <td>${mutHtml}</td>
      <td class="muted">${esc(gear)}</td>
      <td class="muted">${esc(talks)}</td>
      <td class="actions-cell">${resetBtn}</td>
    </tr>`;
  }).join('');
  body.querySelectorAll('.btn-reset-mut').forEach(btn => {
    btn.onclick = () => resetFollowerMutations(btn.dataset.formid, btn.dataset.key, btn.dataset.name);
  });
}

function renderHistRels() {
  const body = document.getElementById('mutationRels');
  const meta = document.getElementById('histRelMeta');
  if (!body) return;
  const bonds = state.data?.mutationsDebug?.bonds || [];
  const q = histQuery(state.hist.relQ);
  const filtered = bonds.filter(b => {
    if (!q) return true;
    const hay = [b.a, b.b, b.kind].join(' ').toLowerCase();
    return hay.includes(q);
  });
  if (meta) {
    meta.textContent = filtered.length === bonds.length
      ? `${bonds.length} relationship${bonds.length === 1 ? '' : 's'}`
      : `Showing ${filtered.length} of ${bonds.length}`;
  }
  if (!bonds.length) {
    body.innerHTML = `<tr><td class="empty-cell" colspan="5">No relationships recorded yet.</td></tr>`;
    return;
  }
  if (!filtered.length) {
    body.innerHTML = `<tr><td class="empty-cell" colspan="5">No relationships match this filter.</td></tr>`;
    return;
  }
  body.innerHTML = filtered.map(b => {
    const aff = Number(b.affinity);
    return `<tr>
      <td class="who">${esc(b.a)} <span class="muted">↔</span> ${esc(b.b)}</td>
      <td><span class="pill-tag rel">${esc(b.kind || '—')}</span></td>
      <td class="muted">Lv ${esc(String(b.level ?? '—'))}</td>
      <td class="muted">${Number.isFinite(aff) ? aff.toFixed(1) : '—'}</td>
      <td>${b.locked ? '<span class="pill-tag ok">Locked</span>' : '<span class="muted">—</span>'}</td>
    </tr>`;
  }).join('');
}

// Numbers saved for future achievements; see doc/STATS.md for what each one means.
function statNum(v) {
  const n = Number(v);
  return Number.isFinite(n) ? n.toLocaleString('en-US', { maximumFractionDigits: 2 }) : '—';
}
function statDay(v) {
  return Number(v) >= 0 ? Number(v).toFixed(2) : '—';
}

// counters: name -> [amount, first day, last day]
function statCounterRows(who, counters) {
  return Object.entries(counters || {}).map(([name, c]) => ({
    hay: `${who} ${name}`,
    html: `<tr>
      ${who ? `<td class="who">${esc(who)}</td>` : ''}
      <td>${esc(name)}</td>
      <td class="num">${statNum(c[0])}</td>
      <td class="num muted">${statDay(c[1])}</td>
      <td class="num muted">${statDay(c[2])}</td>
    </tr>`,
  }));
}

function statMissionRow(m) {
  const team = (m.members || []).map(x => x.name || x.key || '?').join(', ');
  const flags = ['forced', 'customTraitOdds', 'backfilled'].filter(f => m[f]);
  const values = Object.entries(m.lootValue || {});
  const loot = values.reduce((sum, [, v]) => sum + Number(v || 0), 0);
  const skills = (m.members || []).reduce(
    (sum, x) => sum + Object.values(x.skills || {}).reduce((a, b) => a + Number(b || 0), 0), 0);
  const xp = (m.members || []).filter(x => x.xp >= 0);
  const traits = (m.members || []).flatMap(x => (x.traits || []).map(t => `${x.name || x.key || '?'}: ${t}`));
  const cls = m.outcome === 'success' ? 'ok' : (m.outcome === 'failure' ? 'bad' : '');
  const detail = [...traits, ...(m.relics || []), ...flags].join(' · ');
  return {
    hay: [m.id, m.title, m.zone, m.family, m.outcome, team, detail].join(' '),
    html: `<tr>
      <td class="num muted">${statDay(m.ended)}</td>
      <td class="who">${esc(m.title || m.id)}</td>
      <td class="num">${m.tier > 0 ? esc(m.tier) : '—'}</td>
      <td><span class="pill-tag ${cls}">${esc(m.outcome || '?')}</span></td>
      <td class="muted">${esc(team || '—')}</td>
      <td class="num" title="${esc(values.map(([k, v]) => `${k} ${v}`).join(', '))}">${values.length ? statNum(loot) : '—'}</td>
      <td class="num">${statNum(skills)}</td>
      <td class="num">${xp.length ? statNum(xp.reduce((sum, x) => sum + x.xp, 0)) : '—'}</td>
      <td class="detail">${esc(detail || '—')}</td>
    </tr>`,
  };
}

function renderHistStats() {
  const head = document.getElementById('statHead');
  const body = document.getElementById('statRows');
  const meta = document.getElementById('histStatMeta');
  if (!head || !body) return;
  const stats = state.data?.mutationsDebug?.stats || {};
  const view = state.hist.statView || 'order';
  document.querySelectorAll('#histStatFilters .hist-filter').forEach(btn => {
    btn.classList.toggle('on', btn.dataset.filter === view);
  });

  const num = label => `<th class="num">${label}</th>`;
  const counterHead = `<th>Counter</th>${num('Amount')}${num('First day')}${num('Last day')}`;
  let columns;
  let rows;
  if (view === 'missions') {
    columns = `${num('Day')}<th>Mission</th>${num('Tier')}<th>Outcome</th><th>Team</th>${num('Loot value')}${num('Skill levels')}${num('XP')}<th>Detail</th>`;
    rows = (stats.missions || []).map(statMissionRow);
  } else if (view === 'followers') {
    columns = `<th>Follower</th>${counterHead}`;
    rows = Object.entries(stats.followers || {})
      .map(([key, counters]) => [stats.names?.[key] || key, counters])
      .sort((a, b) => a[0].localeCompare(b[0]))
      .flatMap(([name, counters]) => statCounterRows(name, counters));
  } else {
    columns = counterHead;
    rows = statCounterRows('', stats.totals);
  }
  head.innerHTML = `<tr>${columns}</tr>`;

  const q = histQuery(state.hist.statQ);
  const shown = q ? rows.filter(r => r.hay.toLowerCase().includes(q)) : rows;
  if (meta) {
    const total = stats.missionCount || 0;
    const parts = [
      Number(stats.since) > 0 ? `Tracking since day ${statDay(stats.since)}` : 'Tracking from the start',
      `${stats.winsBefore || 0} wins before that`,
      `${total} missions on record`,
    ];
    if (view === 'missions' && total > rows.length) parts.push(`newest ${rows.length} listed`);
    if (q) parts.push(`showing ${shown.length} of ${rows.length} rows`);
    meta.textContent = parts.join(' · ');
  }
  body.innerHTML = shown.length
    ? shown.map(r => r.html).join('')
    : `<tr><td class="empty-cell" colspan="9">${rows.length ? 'Nothing matches this filter.' : 'Nothing recorded yet.'}</td></tr>`;
}

function renderHistDebug() {
  const el = document.getElementById('debugSelected');
  if (el) {
    const m = activeMissionLabel();
    if (!m) {
      el.innerHTML = 'No mission selected. Open <strong>Active Missions</strong> and click a running contract first.';
    } else {
      const status = m.completed
        ? (m.success ? 'awaiting claim' : 'failed')
        : (m.pending ? 'pending' : 'in progress');
      el.innerHTML = `Selected: <strong>${esc(m.title || m.id)}</strong> · ${esc(status)} · ${(m.members || []).length} companions`;
    }
  }
  const list = document.getElementById('debugMutFollowers');
  if (!list) return;
  const followers = state.data?.mutationsDebug?.followers || [];
  const q = histQuery(state.hist.mutQ);
  const filtered = !q ? followers : followers.filter(f => {
    const hay = [f.name, f.key, ...(f.muts || [])].join(' ').toLowerCase();
    return hay.includes(q);
  });
  if (!followers.length) {
    list.innerHTML = '<p class="hint" style="margin:0">No mutated followers on the ledger.</p>';
    return;
  }
  if (!filtered.length) {
    list.innerHTML = '<p class="hint" style="margin:0">No followers match this filter.</p>';
    return;
  }
  list.innerHTML = filtered.map(f => {
    const formId = Number(f.formId) || 0;
    const key = f.key || '';
    const name = f.name || key || '?';
    const muts = (f.muts || []).join(', ') || '—';
    const btn = (formId || key)
      ? `<button type="button" class="btn ghost btn-reset-mut" data-formid="${formId}" data-key="${esc(key)}" data-name="${esc(name)}">Reset</button>`
      : '';
    return `<div class="debug-mut-row">
      <div class="debug-mut-meta">
        <strong>${esc(name)}</strong>
        <span class="muted">${esc(muts)}</span>
      </div>
      ${btn}
    </div>`;
  }).join('');
  list.querySelectorAll('.btn-reset-mut').forEach(btn => {
    btn.onclick = () => resetFollowerMutations(btn.dataset.formid, btn.dataset.key, btn.dataset.name);
  });
}

function renderMutationDebug() {
  const d = state.data;
  const md = d?.mutationsDebug || {};
  const events = md.history || [];
  const followers = md.followers || [];
  const bonds = md.bonds || [];

  const setCount = (id, n) => {
    const el = document.getElementById(id);
    if (el) el.textContent = String(n);
  };
  setCount('histCountEvents', events.length);
  setCount('histCountTraits', followers.length);
  setCount('histCountRels', bonds.length);
  setCount('histCountStats', md.stats?.missionCount || 0);

  syncHistDebugVisibility();
  if (!d?.debugCommands) return;
  renderHistEvents();
  renderHistTraits();
  renderHistRels();
  renderHistStats();
  renderHistDebug();
}
