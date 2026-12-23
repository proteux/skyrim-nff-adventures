// Config tab: which poses the photo booth offers. One table holds the built-in poses, the saved ones and
// everything the scan found. Every change is saved at once. The page holds the current list, so the engine
// only pushes it when asked for, or when a save fails.

const POSE_ROWS_SHOWN = 200; // a big load order lists thousands
const POSE_CHIPS = [
  ['missing', 'missing', 'fail', 'Its mod is no longer installed'],
  ['once', 'once', '', 'Plays through once. Hold Space in the booth to play it, release to freeze'],
  ['object', 'prop', '', 'Comes with an object in hand'],
  ['moves', 'moves', '', 'Has movement, so they may shift out of place'],
];

function openPoses() {
  if (!state.poses.asked) {
    state.poses.asked = true;
    call('listBoothPoses', '');
    call('scanBoothPoses', '');
  }
  renderPoses();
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
}

function onPoseScan(mods) {
  state.poses.mods = Array.isArray(mods) ? mods : [];
  renderPoses();
}

// Same as PoseId in src/portrait/PoseConfig.cpp.
function poseId(source, event) {
  return source ? `fnis:${source}:${event}` : `custom:${event}`;
}

function addPose(source, r) {
  const row = {
    id: poseId(source, r.event), label: r.event, event: r.event, source,
    once: !!r.once, object: !!r.object, moves: !!r.moves, enabled: true,
  };
  state.poses.list.push(row);
  return row;
}

// Table rows: kind says where data lives. Ticked ones first, in booth order (built-ins, then as added).
function poseRows() {
  const p = state.poses;
  const have = new Set(p.list.map(r => r.id));
  const rows = [
    ...p.builtins.map(data => ({ kind: 'builtin', source: 'Built in', data })),
    ...p.list.map(data => ({ kind: 'saved', source: data.source || 'Added by name', data })),
  ];
  (p.mods || []).forEach(mod => mod.poses.forEach(data => {
    if (!have.has(poseId(mod.mod, data.event))) rows.push({ kind: 'found', source: mod.mod, data });
  }));
  return [...rows.filter(r => r.data.enabled), ...rows.filter(r => !r.data.enabled)];
}

function poseRowMatches(row, q) {
  return !q || [row.source, row.data.label, row.data.event].some(s => s && s.toLowerCase().includes(q));
}

function poseRowHtml(row, i) {
  const { kind, source, data } = row;
  const name = data.label || data.event;
  const label = kind === 'saved' && data.enabled
    ? `<input type="text" data-act="label" value="${esc(name)}" maxlength="60" title="Name shown in the booth (${esc(data.event)})"/>`
    : `<span title="${esc(data.event || name)}">${esc(name)}</span>`;
  const chips = POSE_CHIPS.filter(([key]) => data[key])
    .map(([, text, cls, title]) => `<span class="config-chip ${cls}" title="${esc(title)}">${text}</span>`).join('');
  // Anything else can just be unticked: the scan finds it again.
  const remove = kind === 'saved' && (data.missing || !data.source)
    ? '<button type="button" class="pose-link" data-act="remove" title="Remove from the list">✕</button>' : '';
  return `<tr data-i="${i}" class="${data.enabled ? 'on' : ''}">
    <td><input type="checkbox" data-act="toggle" ${data.enabled ? 'checked' : ''} title="Show in the booth"/></td>
    <td>${label}</td>
    <td><button type="button" class="pose-link" data-act="source" title="Show only ${esc(source)}">${esc(source)}</button></td>
    <td><div class="pose-notes">${chips}${remove}</div></td>
  </tr>`;
}

function renderPoseCount() {
  const p = state.poses;
  const on = [...p.builtins, ...p.list].filter(r => r.enabled).length;
  document.getElementById('poseCount').textContent = on ? `${on} in the booth` : 'all off: the booth uses Stand';
}

// Sorts again, so only call it when the player isn't in the middle of ticking rows.
function renderPoses() {
  const p = state.poses;
  if (!p.loaded) return;
  renderPoseCount();

  const typed = p.q.trim();
  const q = typed.toLowerCase();
  const all = poseRows();
  const rows = all.filter(r => poseRowMatches(r, q));
  p.rows = rows.slice(0, POSE_ROWS_SHOWN);

  document.getElementById('poseList').innerHTML = p.rows.map(poseRowHtml).join('')
    || `<tr><td colspan="4" class="empty-cell">Nothing matches “${esc(typed)}”</td></tr>`;
  const more = rows.length - p.rows.length;
  document.getElementById('poseMore').textContent = more > 0 ? `${more} more. Search to find them.` : '';

  const add = document.getElementById('poseAddBtn');
  add.hidden = !typed || all.some(r => [r.data.label, r.data.event].some(s => s && s.toLowerCase() === q));
  add.textContent = `Add “${typed}” by name`;
}

function searchPoses(text) {
  state.poses.q = text;
  document.getElementById('poseSearch').value = text;
  renderPoses();
  document.getElementById('poseScroll').scrollTop = 0;
}

function togglePose(tr, row, on) {
  if (row.kind === 'found') {
    row.data = addPose(row.source, row.data);
    row.kind = 'saved';
  }
  row.data.enabled = on;
  savePoses();
  renderPoseCount();
  // The row stays where it is until the next search or visit: a jumping list is hard to tick through.
  const i = tr.dataset.i;
  tr.outerHTML = poseRowHtml(row, i);
  document.querySelector(`#poseList tr[data-i="${i}"] input[type="checkbox"]`)?.focus({ preventScroll: true });
}

function bindPoses() {
  const p = state.poses;
  const list = document.getElementById('poseList');
  const rowOf = (el) => p.rows[Number(el.closest('tr')?.dataset.i ?? -1)];

  list.addEventListener('change', (e) => {
    const row = rowOf(e.target);
    if (!row) return;
    if (e.target.dataset.act === 'toggle') {
      togglePose(e.target.closest('tr'), row, e.target.checked);
    } else if (e.target.dataset.act === 'label') {
      row.data.label = e.target.value.trim() || row.data.event;
      e.target.value = row.data.label;
      savePoses();
    }
  });
  list.addEventListener('click', (e) => {
    const act = e.target.closest('button')?.dataset.act;
    const row = rowOf(e.target);
    if (!act || !row) return;
    if (act === 'source') {
      searchPoses(p.q === row.source ? '' : row.source);
    } else if (act === 'remove') {
      p.list = p.list.filter(r => r !== row.data);
      savePoses();
      renderPoses();
    }
  });

  document.getElementById('poseSearch').addEventListener('input', (e) => searchPoses(e.target.value || ''));
  document.getElementById('poseAddBtn').addEventListener('click', () => {
    const event = p.q.trim();
    if (!event || !p.loaded) return;
    addPose('', { event });
    savePoses();
    searchPoses(''); // back to the full list, with the new pose among the ticked ones
  });
}
