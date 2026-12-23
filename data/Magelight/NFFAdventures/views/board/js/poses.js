// Config tab: which poses the photo booth offers. Every change is saved at once. The page holds the
// current list, so the engine only pushes it when asked for, or when a save fails.

const POSE_ROWS_SHOWN = 150; // per mod; a big pack lists hundreds
const POSE_CHIPS = [
  ['missing', 'missing', 'fail', 'Its mod is no longer installed'],
  ['once', 'once', '', 'Plays through once. Hold Space in the booth to replay it, release to freeze'],
  ['object', 'prop', '', 'Comes with an object in hand'],
  ['moves', 'moves', '', 'Has movement, so they may shift out of place'],
];

function openPoses() {
  if (!state.poses.asked) {
    state.poses.asked = true;
    call('listBoothPoses', '');
  }
}

function savePoses() {
  const p = state.poses;
  call('saveBoothPoses', {
    builtins: Object.fromEntries(p.builtins.map(b => [b.id, b.enabled])),
    poses: p.list.map(({ missing, ...row }) => row),
  });
}

function onBoothPoses(payload) {
  const p = state.poses;
  p.builtins = Array.isArray(payload?.builtins) ? payload.builtins : [];
  p.list = Array.isArray(payload?.poses) ? payload.poses : [];
  p.loaded = true;
  renderPoses();
  renderPoseScan();
}

function onPoseScan(mods) {
  const p = state.poses;
  p.mods = Array.isArray(mods) ? mods : [];
  p.open.clear();
  renderPoseScan();
}

// Same as PoseId in src/portrait/PoseConfig.cpp.
function poseId(source, event) {
  return source ? `fnis:${source}:${event}` : `custom:${event}`;
}

function poseChips(row) {
  return POSE_CHIPS.filter(([key]) => row[key])
    .map(([, text, cls, title]) => `<span class="config-chip ${cls}" title="${esc(title)}">${text}</span>`)
    .join('');
}

function addPoses(source, rows) {
  const have = new Set(state.poses.list.map(r => r.id));
  rows.forEach(r => {
    const id = poseId(source, r.event);
    if (have.has(id)) return;
    have.add(id);
    state.poses.list.push({
      id, label: r.event, event: r.event, source,
      once: !!r.once, object: !!r.object, moves: !!r.moves, enabled: true,
    });
  });
}

function removePoses(ids) {
  const gone = new Set(ids);
  state.poses.list = state.poses.list.filter(r => !gone.has(r.id));
}

function posesChanged() {
  savePoses();
  renderPoses();
  renderPoseScan();
}

function renderPoses() {
  const p = state.poses;
  const builtins = document.getElementById('poseBuiltins');
  const list = document.getElementById('poseList');
  const count = document.getElementById('poseCount');
  if (!builtins || !list || !p.loaded) return;

  const on = p.builtins.filter(b => b.enabled).length + p.list.filter(r => r.enabled).length;
  if (count) count.textContent = on ? `${on} in the booth` : 'all off: the booth uses Stand';

  builtins.innerHTML = p.builtins.map((b, i) => `<label class="pose-check">
    <input type="checkbox" data-i="${i}" ${b.enabled ? 'checked' : ''}/> ${esc(b.label)}</label>`).join('');

  if (!p.list.length) {
    list.innerHTML = '<div class="hint">Nothing imported yet.</div>';
    return;
  }
  list.innerHTML = p.list.map((r, i) => `<div class="pose-row${r.enabled ? '' : ' off'}" data-i="${i}">
    <input type="checkbox" data-act="toggle" ${r.enabled ? 'checked' : ''} title="Show in the booth"/>
    <input type="text" data-act="label" value="${esc(r.label)}" maxlength="60" title="Name shown in the booth"/>
    <div class="from" title="${esc(r.event)}">${esc(r.source || 'Added by name')} · ${esc(r.event)}</div>
    <div class="chips">${poseChips(r)}</div>
    <div class="config-seg">
      <button type="button" data-act="up" title="Move up" ${i === 0 ? 'disabled' : ''}>▲</button>
      <button type="button" data-act="down" title="Move down" ${i === p.list.length - 1 ? 'disabled' : ''}>▼</button>
      <button type="button" data-act="remove" title="Remove">✕</button>
    </div>
  </div>`).join('');
}

// Everything in the mod when its name matches the filter, else the events that match.
function poseScanMatches(mod) {
  const q = state.poses.scanQ.trim().toLowerCase();
  return !q || mod.mod.toLowerCase().includes(q)
    ? mod.poses : mod.poses.filter(r => r.event.toLowerCase().includes(q));
}

function renderPoseScan() {
  const p = state.poses;
  const box = document.getElementById('poseScan');
  const host = document.getElementById('poseScanMods');
  if (!box || !host) return;
  box.hidden = !p.mods;
  if (!p.mods) return;
  if (!p.mods.length) {
    host.innerHTML = '<div class="hint">No animation mods found.</div>';
    return;
  }

  const have = new Set(p.list.map(r => r.id));
  const html = [];
  p.mods.forEach((mod, m) => {
    const rows = poseScanMatches(mod);
    if (!rows.length) return;
    const added = mod.poses.filter(r => have.has(poseId(mod.mod, r.event))).length;
    const open = p.open.has(mod.mod);
    html.push(`<div class="pose-mod" data-m="${m}">
      <button type="button" class="pose-mod-head" data-act="open" aria-expanded="${open}">
        <span>${open ? '▾' : '▸'} ${esc(mod.mod)}</span>
        <span class="num">${added ? added + ' added · ' : ''}${rows.length}</span>
      </button>`);
    if (open) {
      html.push(`<div class="pose-mod-tools">
        <button type="button" class="btn ghost" data-act="all">Add ${rows.length === mod.poses.length ? 'all' : 'matching'}</button>
        <button type="button" class="btn ghost" data-act="none" ${added ? '' : 'disabled'}>Remove all</button>
      </div>`);
      rows.slice(0, POSE_ROWS_SHOWN).forEach(r => {
        html.push(`<label class="pose-check"><input type="checkbox" data-event="${esc(r.event)}"
          ${have.has(poseId(mod.mod, r.event)) ? 'checked' : ''}/> <span>${esc(r.event)}</span> ${poseChips(r)}</label>`);
      });
      if (rows.length > POSE_ROWS_SHOWN) {
        html.push(`<div class="hint">${rows.length - POSE_ROWS_SHOWN} more. Use the filter to find them.</div>`);
      }
    }
    html.push('</div>');
  });
  const top = host.scrollTop;
  host.innerHTML = html.join('') || '<div class="hint">Nothing matches this filter.</div>';
  host.scrollTop = top;
}

function bindPoses() {
  const p = state.poses;
  document.getElementById('poseBuiltins').addEventListener('change', (e) => {
    const b = p.builtins[Number(e.target.dataset.i)];
    if (!b) return;
    b.enabled = e.target.checked;
    posesChanged();
  });

  const list = document.getElementById('poseList');
  const rowAt = (el) => Number(el.closest('.pose-row')?.dataset.i ?? -1);
  list.addEventListener('change', (e) => {
    const row = p.list[rowAt(e.target)];
    if (!row) return;
    if (e.target.dataset.act === 'toggle') {
      row.enabled = e.target.checked;
      posesChanged();
    } else if (e.target.dataset.act === 'label') {
      row.label = e.target.value.trim() || row.event;
      e.target.value = row.label;
      savePoses(); // no redraw: it would take the focus from the next field
    }
  });
  list.addEventListener('click', (e) => {
    const act = e.target.closest('button')?.dataset.act;
    const i = rowAt(e.target);
    if (!act || !p.list[i]) return;
    if (act === 'remove') {
      p.list.splice(i, 1);
    } else {
      const to = act === 'up' ? i - 1 : i + 1;
      if (!p.list[to]) return;
      [p.list[i], p.list[to]] = [p.list[to], p.list[i]];
    }
    posesChanged();
  });

  document.getElementById('poseScanBtn').addEventListener('click', () => call('scanBoothPoses', ''));
  document.getElementById('poseScanClose').addEventListener('click', () => {
    p.mods = null;
    renderPoseScan();
  });
  document.getElementById('poseScanSearch').addEventListener('input', (e) => {
    p.scanQ = e.target.value || '';
    renderPoseScan();
  });

  const mods = document.getElementById('poseScanMods');
  const modAt = (el) => p.mods?.[Number(el.closest('.pose-mod')?.dataset.m ?? -1)];
  mods.addEventListener('click', (e) => {
    const btn = e.target.closest('button');
    const mod = modAt(e.target);
    if (!btn || !mod) return;
    if (btn.dataset.act === 'open') {
      if (!p.open.delete(mod.mod)) p.open.add(mod.mod);
      renderPoseScan();
    } else if (p.loaded && btn.dataset.act === 'all') {
      addPoses(mod.mod, poseScanMatches(mod));
      posesChanged();
    } else if (p.loaded && btn.dataset.act === 'none' && confirmClick(btn, 'Click again to remove')) {
      removePoses(p.list.filter(r => r.source === mod.mod).map(r => r.id));
      posesChanged();
    }
  });
  mods.addEventListener('change', (e) => {
    const mod = modAt(e.target);
    const row = mod?.poses.find(r => r.event === e.target.dataset.event);
    if (!row || !p.loaded) return;
    if (e.target.checked) addPoses(mod.mod, [row]);
    else removePoses([poseId(mod.mod, row.event)]);
    posesChanged();
  });

  const name = document.getElementById('poseAddName');
  const add = () => {
    const event = name.value.trim();
    if (!event || !p.loaded) return;
    addPoses('', [{ event }]);
    name.value = '';
    posesChanged();
  };
  document.getElementById('poseAddBtn').addEventListener('click', add);
  name.addEventListener('keydown', (e) => { if (e.key === 'Enter') add(); });
}
