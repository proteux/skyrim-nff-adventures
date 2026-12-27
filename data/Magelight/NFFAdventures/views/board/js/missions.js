// Active Missions tab: bays and live timers.

function patchActiveTimers() {
  const list = state.data?.active || [];
  document.querySelectorAll('#active .bay[data-mid]').forEach(el => {
    const id = el.getAttribute('data-mid');
    const m = list.find(x => String(x.id) === id);
    if (!m || m.completed || m.pending) return;
    patchBayLive(el, m);
  });
}

// What a bay shows apart from live timers. If this is unchanged the bay is patched, not rebuilt.
function activeSig(m) {
  return JSON.stringify({
    title: m.title, tier: m.tier, members: m.members, zone: m.zone, family: m.family,
    chance: Math.round(m.chance || 0),
    pending: !!m.pending,
    completed: m.completed, success: m.success, claimed: m.claimed,
    delayOutbound: m.delayOutbound, delayWork: m.delayWork, delayReturn: m.delayReturn,
    rarity: m.rarity, difficulty: m.difficulty, rewardTypes: m.rewardTypes,
    goldSpent: m.goldSpent, baseGold: m.baseGold, demands: m.demands, restId: m.restId,
  });
}

// True only for delays the player should know about by now.
function missionRevealedDelay(m) {
  if (!m || m.pending) return false;
  const w = phaseSegWeights(m);
  return !!(w.outDelayed || w.workDelayed || w.retDelayed);
}

function phaseLabel(phase) {
  if (phase === 'working') return 'Working';
  if (phase === 'returning') return 'Returning';
  if (phase === 'done') return 'Returned';
  if (phase === 'pending') return 'Ready to dispatch';
  return 'Arriving';
}

// Track widths. A delay stays hidden until its leg begins, so the player is not warned early.
// The *Actual values include hidden delays and are for elapsed-time math only.
function phaseSegWeights(m) {
  const one = Math.max(0, Number(m.oneWayHours || 0));
  const work = Math.max(0, Number(m.workHours || 0));
  const phase = m.phase || (m.pending ? 'pending' : (m.completed ? 'done' : 'outbound'));
  const running = !m.pending;
  const workRevealed = phase === 'working' || phase === 'returning' || phase === 'done';
  const retRevealed = phase === 'returning' || phase === 'done';
  return {
    out: one + (running ? Number(m.delayOutbound || 0) : 0),
    work: work + (workRevealed ? Number(m.delayWork || 0) : 0),
    ret: one + (retRevealed ? Number(m.delayReturn || 0) : 0),
    outActual: one + Number(m.delayOutbound || 0),
    workActual: work + Number(m.delayWork || 0),
    retActual: one + Number(m.delayReturn || 0),
    outDelayed: running && Number(m.delayOutbound || 0) > 0,
    workDelayed: workRevealed && Number(m.delayWork || 0) > 0,
    retDelayed: retRevealed && Number(m.delayReturn || 0) > 0,
    phase,
  };
}

function segFillPct(phase, seg, phaseProgress) {
  const order = ['outbound', 'working', 'returning'];
  const cur = order.indexOf(phase === 'done' ? 'returning' : phase);
  const idx = order.indexOf(seg);
  if (phase === 'pending') return 0;
  if (phase === 'done') return 100;
  if (idx < cur) return 100;
  if (idx > cur) return 0;
  return Math.round(Math.max(0, Math.min(1, Number(phaseProgress || 0))) * 100);
}

function phaseElapsedHours(m, w) {
  if (m.pending) return 0;
  const actual = [w.outActual, w.workActual, w.retActual];
  if (m.completed || w.phase === 'done') return actual[0] + actual[1] + actual[2];
  const pp = Math.max(0, Math.min(1, Number(m.phaseProgress || 0)));
  if (w.phase === 'outbound') return pp * actual[0];
  if (w.phase === 'working') return actual[0] + pp * actual[1];
  if (w.phase === 'returning') return actual[0] + actual[1] + pp * actual[2];
  return 0;
}

function phaseTimeLabel(elapsed, expected, future) {
  const exp = Math.max(0, expected);
  if (future) return `— / ${exp.toFixed(1)}h`;
  const elap = Math.max(0, Math.min(elapsed, exp));
  return `${elap.toFixed(1)} / ${exp.toFixed(1)}h`;
}

// Elapsed time runs on actual hours but is capped at the hours shown, so a hidden delay does not leak.
function phaseTimeTexts(m) {
  const w = phaseSegWeights(m);
  const order = ['outbound', 'working', 'returning'];
  const expected = [w.out, w.work, w.ret];
  const actual = [w.outActual, w.workActual, w.retActual];
  const totalElapsed = phaseElapsedHours(m, w);
  const cur = order.indexOf(w.phase === 'done' ? 'returning' : w.phase);
  return order.map((key, i) => {
    const start = i === 0 ? 0 : actual[0] + (i > 1 ? actual[1] : 0);
    const end = start + actual[i];
    const future = w.phase === 'pending' || (cur >= 0 && i > cur && w.phase !== 'done');
    let into = 0;
    if (w.phase === 'done' || m.completed || totalElapsed >= end) into = expected[i];
    else if (totalElapsed <= start) into = 0;
    else into = Math.min(expected[i], totalElapsed - start);
    return { key, text: phaseTimeLabel(into, expected[i], future) };
  });
}

function bayCrewHtml(m) {
  const roster = state.data?.roster || [];
  const ids = (m.members || []).slice(0, 3);
  // Always three equal tiles so 1–2 member parties keep portrait framing (no stretch/crop).
  const parts = [];
  for (let i = 0; i < 3; i++) {
    const id = ids[i];
    if (!id) {
      parts.push('<div class="mate empty"><div class="ph">Empty</div><div class="nm">Empty</div></div>');
      continue;
    }
    const f = roster.find(x => x.formId === id);
    const name = f?.name || 'Companion';
    const shot = f?.formIdHex ? shotImgHtml(f) : `<div class="ph">NPC</div>`;
    parts.push(`<div class="mate">${shot}<div class="nm" title="${esc(name)}">${esc(name)}</div></div>`);
  }
  return `<div class="bay-crew">${parts.join('')}</div>`;
}

function bayRemText(m) {
  if (m.completed) return '';
  if (m.pending) {
    const h = Number(m.baselineDurationHours || m.durationHours || m.remainingHours || 0);
    return `${h.toFixed(1)}h when sent`;
  }
  const h = Number(m.revealedRemainingHours != null ? m.revealedRemainingHours : m.remainingHours || 0);
  return `${h.toFixed(1)}h left`;
}

function bayStatusText(m) {
  if (m.completed) {
    return m.success ? (m.claimed ? 'Claimed' : 'Complete — trade with guild master') : 'Failed';
  }
  if (m.pending) return state.editMissionId === m.id ? 'Editing' : 'Pending — click to edit';
  if (m.restId) return 'Relaxing';
  return phaseLabel(m.phase || 'outbound');
}

// Runs on every tick. Moves the track and timers without rebuilding the bay.
function patchBayLive(el, m) {
  const w = phaseSegWeights(m);
  const times = phaseTimeTexts(m);
  const timeBy = Object.fromEntries(times.map(t => [t.key, t.text]));
  const segs = [
    ['outbound', w.out, w.outDelayed],
    ['working', w.work, w.workDelayed],
    ['returning', w.ret, w.retDelayed],
  ];
  segs.forEach(([key, flex, delayed]) => {
    const seg = el.querySelector(`[data-seg="${key}"]`);
    if (!seg) return;
    seg.style.flex = `${Math.max(0.01, flex)} 1 0`;
    seg.classList.toggle('delayed', !!delayed);
    const cur = w.phase === 'done' ? 'returning' : w.phase;
    const order = ['outbound', 'working', 'returning'];
    const idx = order.indexOf(key);
    const curIdx = order.indexOf(cur);
    seg.classList.toggle('done', w.phase === 'done' || (curIdx >= 0 && idx < curIdx));
    seg.classList.toggle('future', w.phase === 'pending' || (curIdx >= 0 && idx > curIdx));
    seg.classList.toggle('on', key === cur && w.phase !== 'done' && w.phase !== 'pending');
    const fill = seg.querySelector('.fill');
    if (fill) fill.style.width = segFillPct(w.phase, key, m.phaseProgress) + '%';
    const time = seg.querySelector('[data-seg-time]');
    if (time) time.textContent = timeBy[key] || '';
  });
  const rem = el.querySelector('[data-rem]');
  if (rem) rem.textContent = bayRemText(m);
  const phaseName = el.querySelector('[data-phase-name]');
  if (phaseName) phaseName.textContent = bayStatusText(m);
  const delayedChip = el.querySelector('[data-delayed-chip]');
  if (delayedChip) delayedChip.hidden = !missionRevealedDelay(m);
  const setback = el.querySelector('[data-setback]');
  if (setback) {
    const text = (m.setback || '').trim();
    setback.hidden = !text;
    setback.textContent = text ? `Setback — ${text}` : '';
  }
}

function demPreviewForMission(m, editing) {
  if (!m || !state.members.length) return null;
  if (editing && state.preview && !state.preview.error && Array.isArray(state.preview.demands)) {
    return state.preview.demands;
  }
  if (!editing) return null;
  return (m.demands || []).map(d => ({
    label: d.label,
    minimum: d.minimum,
    met: teamMeetsDemand(d),
  }));
}

function fillActiveCard(el, m) {
  const editing = state.editMissionId === m.id;
  const family = m.family || 'Combat';
  const parts = offerTitleParts(m);
  const cost = m.pending ? (m.baseGold || 0) : (m.goldSpent != null ? m.goldSpent : (m.baseGold || 0));
  const costBroke = !!(m.pending && (m.goldSpent || 0) <= 0 && !canAffordCost(pendingUnpaidCost()));
  const demPreview = demPreviewForMission(m, editing);
  el.className = 'bay ' + kindClass(m) + ' ' + rarityClass(m.rarity)
    + ((state.activeId === m.id || editing) ? ' selected' : '');
  el.dataset.mid = m.id;
  el.tabIndex = 0;
  el.removeAttribute('aria-hidden');
  const w = phaseSegWeights(m);
  const rem = bayRemText(m);
  const times = phaseTimeTexts(m);
  const timeBy = Object.fromEntries(times.map(t => [t.key, t.text]));
  const delayed = missionRevealedDelay(m);
  const setback = (m.setback || '').trim();
  const seg = (key, label, flex, delayedSeg) => {
    const fill = segFillPct(w.phase, key, m.phaseProgress);
    const cur = w.phase === 'done' ? 'returning' : w.phase;
    const order = ['outbound', 'working', 'returning'];
    const idx = order.indexOf(key);
    const curIdx = order.indexOf(cur);
    const done = w.phase === 'done' || (curIdx >= 0 && idx < curIdx);
    const future = w.phase === 'pending' || (curIdx >= 0 && idx > curIdx);
    const on = key === cur && w.phase !== 'done' && w.phase !== 'pending';
    const cls = ['seg', done ? 'done' : '', future ? 'future' : '', on ? 'on' : '', delayedSeg ? 'delayed' : '']
      .filter(Boolean).join(' ');
    return `<div class="${cls}" data-seg="${key}" style="flex:${Math.max(0.01, flex)} 1 0">
      <span class="fill" style="width:${fill}%"></span>
      <div class="seg-body"><em>${label}</em><span class="seg-time" data-seg-time>${timeBy[key] || ''}</span></div>
    </div>`;
  };
  const outcomePill = m.completed
    ? `<span class="outcome-pill ${m.success ? 'ok' : 'bad'}">${m.success ? 'Success' : 'Failure'}</span>`
    : '';
  el.innerHTML = `
    <div class="bay-head">
      <h3>${esc(parts.stem || m.title)}</h3>
      <div class="bay-head-stats">
        ${outcomePill}
        ${m.restId ? '' : `<div class="tier"><span class="n">${Math.round(m.chance)}</span><span class="l">%</span></div>`}
      </div>
    </div>
    <div class="bay-kicker">
      <div class="bay-zone">${esc(m.place || parts.zone || m.zone || 'Unknown')}</div>
      <div class="rarity-badge"${m.restId ? '' : ` title="${esc(rarityHint(m.rarity))}"`}>${esc(rarityLabel(m.rarity))}</div>
    </div>
    ${bayCrewHtml(m)}
    <div class="bay-setback" data-setback ${setback ? '' : 'hidden'}>${setback ? `Setback — ${esc(setback)}` : ''}</div>
    <div class="bay-status">
      <div class="bay-phase-name" data-phase-name>${esc(bayStatusText(m))}</div>
      ${rem ? `<div class="bay-eta"><img src="${ASSET}icon-clock.jpg" alt=""/><span data-rem>${rem}</span></div>` : '<div class="bay-eta" hidden><span data-rem></span></div>'}
    </div>
    <div class="phase-track">
      ${m.restId ? seg('working', 'Relaxing', w.work, false) : `${seg('outbound', 'Arriving', w.out, w.outDelayed)}
      ${seg('working', 'Working', w.work, w.workDelayed)}
      ${seg('returning', 'Returning', w.ret, w.retDelayed)}`}
    </div>
    ${m.restId ? `<p class="joke">${esc(m.joke || '')}</p>${restPerksHtml(m)}` : `<div class="diff-row">
      <span class="shape-l">Difficulty</span>
      ${starCell(m.difficulty, 'Raises requirement, duration, and Adventure XP')}
    </div>
    ${rewardsHtml(m)}`}
    ${(m.demands && m.demands.length) ? threatsHtml(m.demands, demPreview) : ''}
    <div class="bay-meta">
      ${m.restId ? '<span class="chip">R&amp;R</span>' : `<span class="chip ember">Tier ${m.tier}</span>
      <span class="chip">${esc(family)}</span>`}
      <span class="chip ${costBroke ? 'bad' : 'ember'}" title="${costBroke ? 'Not enough gold to dispatch' : (m.pending ? 'Charged on dispatch' : 'Dispatch cost')}">${esc(String(cost))}g</span>
      <span class="chip warn" data-delayed-chip ${delayed ? '' : 'hidden'}>Delayed</span>
    </div>`;
  if (!m.completed) {
    const row = document.createElement('div');
    row.className = 'bay-actions';
    const b = document.createElement('button');
    b.className = 'btn';
    const unpaidPending = m.pending && (m.goldSpent || 0) <= 0;
    b.textContent = unpaidPending ? 'Cancel' : (m.pending ? 'Cancel (50% refund)' : 'Recall (50% refund)');
    b.onclick = (e) => {
      e.stopPropagation();
      // Nothing is lost by cancelling before gold is charged, so that needs no second click.
      if (!unpaidPending
        && !confirmClick(b, m.pending ? 'Click again to cancel' : m.restId ? 'Click again to end the trip' : 'Click again — rewards forfeited')) return;
      if (state.editMissionId === m.id) clearStaging();
      call('recall', m.id);
    };
    row.appendChild(b);
    el.appendChild(row);
  }
  el.dataset.sig = activeSig(m);
  el.onclick = () => {
    state.activeId = m.id;
    if (m.pending) beginEditPending(m);
    else render();
  };
}

function fillEmptyBay(el) {
  el.className = 'bay empty';
  el.removeAttribute('data-mid');
  el.removeAttribute('data-sig');
  el.tabIndex = 0;
  el.title = 'Open the Board';
  el.onclick = () => setTab('board');
  el.innerHTML = `<img src="${ASSET}empty-field.jpg" alt=""/><p>Open slot</p>`;
}

function updateActiveCard(el, m) {
  if (!m) {
    fillEmptyBay(el);
    return;
  }
  const wasEmpty = el.classList.contains('empty') || !el.dataset.mid;
  const editing = state.editMissionId === m.id;
  el.classList.toggle('selected', state.activeId === m.id || editing);
  const sig = activeSig(m);
  if (wasEmpty || el.dataset.sig !== sig) {
    fillActiveCard(el, m);
    return;
  }
  applyThreatClasses(el, demPreviewForMission(m, editing));
  if (!m.completed && !m.pending) patchBayLive(el, m);
  el.onclick = () => {
    state.activeId = m.id;
    if (m.pending) beginEditPending(m);
    else render();
  };
}

function pendingMissions() {
  return (state.data?.active || []).filter(m => m.pending && !m.completed);
}

// Gold is charged on dispatch, so only teams that have not paid count.
function pendingUnpaidCost(list) {
  return (list || pendingMissions()).reduce((sum, m) => {
    if ((m.goldSpent || 0) > 0) return sum;
    return sum + (m.baseGold || 0);
  }, 0);
}

function syncDispatchButton() {
  const btn = document.getElementById('btnDispatch');
  if (!btn) return;
  const pending = pendingMissions();
  const n = pending.length;
  const need = pendingUnpaidCost(pending);
  const broke = n >= 1 && !canAffordCost(need);
  btn.disabled = n < 1 || broke;
  btn.textContent = n < 1 ? 'Dispatch Teams' : (n === 1 ? 'Dispatch Team' : `Dispatch ${n} Teams`);
  btn.title = broke
    ? `Need ${need}g to dispatch (you have ${playerGold()}g)`
    : 'Send all pending teams and close the board';
}

// Always three bays, filled or empty, to match the mission limit.
function renderActive() {
  const root = document.getElementById('active');
  const list = state.data?.active || [];
  syncDispatchButton();
  root.classList.add('field-bays');
  root.classList.toggle('all-empty', !list.length);
  while (root.children.length < 3) {
    root.appendChild(document.createElement('article'));
  }
  while (root.children.length > 3) root.lastElementChild.remove();
  for (let i = 0; i < 3; i++) {
    const el = root.children[i];
    const m = list[i];
    if (!m) fillEmptyBay(el);
    else updateActiveCard(el, m);
  }
}
