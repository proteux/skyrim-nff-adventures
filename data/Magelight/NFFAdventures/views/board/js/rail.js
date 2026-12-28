// Left rail and tutorial coach.

// Tick-time update for the header and rail, without a full render.
function patchChromeLive() {
  const d = state.data;
  if (!d) return;
  const running = activeRunning().length;
  document.getElementById('statSlots').textContent = running + '/3';
  document.getElementById('railConc').textContent = running + ' / 3';
  document.querySelectorAll('#slotMeter i').forEach((i, idx) => i.classList.toggle('on', idx < running));
  renderAttention();
}

// Open the right tab once per tutorial step; after that the player is free to move.
function nudgeTutorialTab() {
  const step = state.data?.tutorialStep;
  if (step === 20 && state.coachedTab !== 20) {
    state.coachedTab = 20;
    setTab('board');
  } else if (step === 30 && state.coachedTab !== 30 &&
             (state.data?.active || []).some(m => m.completed)) {
    // Step 30 starts when the first mission is staged; wait until it's back.
    state.coachedTab = 30;
    setTab('reports');
  }
}

function renderCoach() {
  const el = document.getElementById('coach');
  const text = document.getElementById('coachText');
  const step = state.data?.tutorialStep;
  const msg = COACH[step];
  if (!msg) {
    el.hidden = true;
    el.classList.remove('show');
    text.textContent = '';
    return;
  }
  text.textContent = msg;
  el.hidden = false;
  el.classList.add('show');
}

function renderAttention() {
  const box = document.getElementById('attention');
  const claims = pendingClaims();
  const hurt = injured();
  const away = onLeave();
  box.onclick = null;
  box.classList.remove('pulse');
  if (!claims.length && !hurt.length && !away.length) {
    box.className = 'attn empty';
    box.innerHTML = `<div class="tag">ALL CLEAR</div><p>No claims pending.</p><div class="tiny">Trade with ${esc(gmName())} when a haul is ready.</div>`;
    return;
  }
  const urgent = claims.length || hurt.length;
  box.className = urgent ? 'attn pulse' : 'attn calm';
  let html = '';
  if (claims.length) {
    html += `<div class="tag">UNCLAIMED</div><p>${claims.length} mission${claims.length>1?'s':''} await turn-in.</p>`;
    html += `<div class="tiny">${claims.map(c => esc(c.title)).join(' · ')} — trade with ${esc(gmName())}</div>`;
  }
  if (hurt.length) {
    html += `<div class="tag" style="margin-top:8px;color:var(--warn)">INJURED</div><p>${hurt.map(f => esc(f.name)).join(', ')} resting.</p>`;
  }
  if (away.length) {
    html += `<div class="tag leave"${urgent ? ' style="margin-top:8px"' : ''}>ON LEAVE</div>`;
    html += away.map(f => `<p>${esc(f.name)} <span class="tiny">${esc(leaveText(f))}</span></p>`).join('');
  }
  box.innerHTML = html;
  box.onclick = () => setTab(claims.length ? 'reports' : 'roster');
}
