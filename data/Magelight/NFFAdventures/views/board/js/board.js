// Board tab: mission offers.

// What a card shows. If this is unchanged the card is patched, not rebuilt.
function offerSig(o) {
  return JSON.stringify({
    title: o.title, zone: o.zone, family: o.family, tier: o.tier,
    durationHours: Math.round(o.durationHours || 0),
    baseGold: o.baseGold, estGold: o.estGold,
    estHaulGold: o.estHaulGold,
    hasGearReward: o.hasGearReward, relicChance: o.relicChance,
    difficulty: o.difficulty, rarity: o.rarity, rewardTypes: o.rewardTypes,
    demands: o.demands, firstMission: !!o.firstMission, restId: o.restId,
  });
}

function bindOfferCard(el, o) {
  const pick = () => {
    state.editMissionId = null;
    state.offerId = o.id;
    preview();
    render();
  };
  el.onclick = pick;
  el.onkeydown = (e) => { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); pick(); } };
}

function fillOfferCard(el, o) {
  const selected = state.offerId === o.id;
  const demPreview = demPreviewForOffer(o);
  const kind = missionKind(o);
  const parts = offerTitleParts(o);
  el.className = 'offer ' + kindClass(o) + ' ' + rarityClass(o.rarity)
    + (selected ? ' selected' : '');
  el.tabIndex = 0;
  el.innerHTML = `
    <div class="hero">
      ${missionArtHtml(o)}
      <span class="family-stamp" title="Mission type: ${esc(kind)}">
        ${kindIconHtml(o)}
      </span>
      <div class="hero-pills">
        <div class="family-badge" title="${o.restId ? 'A paid break. It always goes well' : 'Mission type'}">${esc(kind)}</div>
        <div class="rarity-badge" title="${esc(o.restId ? 'Rarer trips cost more and take less time' : rarityHint(o.rarity))}">${esc(rarityLabel(o.rarity))}</div>
        ${o.firstMission ? `<div class="first-badge" title="${esc(FIRST_MISSION_HINT)}">First mission</div>` : ''}
      </div>
      ${o.restId ? '' : `<div class="tier-badge">
        <div class="n">${o.tier}</div>
        <div class="l">Tier</div>
      </div>`}
      <div class="zone-name">${esc(o.place || parts.zone || o.zone || '')}</div>
    </div>
    <div class="body">
      <h3><span class="stem">${esc(parts.stem || o.title)}</span></h3>
      ${o.restId ? `<p class="joke">${esc(o.joke || '')}</p>
      ${costEffortHtml(o)}
      ${restPerksHtml(o)}` : `<div class="diff-row">
        <span class="shape-l">Difficulty</span>
        ${starCell(o.difficulty, 'Raises requirement, duration, and Adventure XP')}
      </div>
      ${rewardsHtml(o)}
      ${costEffortHtml(o)}
      ${threatsHtml(o.demands, demPreview)}`}
    </div>`;
  el.dataset.sig = offerSig(o);
  bindOfferCard(el, o);
}

// Patch what selection and staging change; rebuild only if the offer itself changed.
function updateOfferCard(el, o) {
  const selected = state.offerId === o.id;
  el.classList.toggle('selected', selected);
  for (const name of RARITY_NAMES) {
    if (name) el.classList.toggle('rarity-' + name, rarityClass(o.rarity) === 'rarity-' + name);
  }
  applyThreatClasses(el, demPreviewForOffer(o));
  const costEl = el.querySelector('.reward.cost');
  if (costEl) {
    const broke = !canAffordOffer(o);
    costEl.classList.toggle('unaffordable', broke);
    costEl.title = broke ? 'Not enough gold' : 'Dispatch cost';
  }
  const effortName = el.querySelector('.reward.effort .name');
  if (effortName) effortName.textContent = offerEffortLabel(o);
  const sig = offerSig(o);
  if (el.dataset.sig !== sig) fillOfferCard(el, o);
  else bindOfferCard(el, o);
}

// Everything but the loot pill, so the pills can count what each would show.
function offersBeforeLoot() {
  const ui = state.board;
  const q = (ui.q || '').trim().toLowerCase();
  let list = (state.data?.offers || []).slice();
  if (q) {
    list = list.filter(o => {
      const parts = offerTitleParts(o);
      const hay = [o.title, o.zone, parts.stem, parts.zone, missionKind(o), o.place, o.joke].join(' ').toLowerCase();
      return hay.includes(q);
    });
  }
  if (ui.family) list = list.filter(o => missionKind(o) === ui.family);
  if (ui.zone) {
    const z = ui.zone.toLowerCase();
    list = list.filter(o => (o.zone || '').toLowerCase().includes(z));
  }
  if (ui.tier) {
    const t = Number(ui.tier);
    list = list.filter(o => !o.restId && Number(o.tier) === t);
  }
  return list;
}

function offerPays(o, type) {
  return !type || (o.rewardTypes || []).includes(type);
}

// Built once, then patched, so a pill is never replaced under the cursor.
function renderLootPills() {
  const root = document.getElementById('lootPills');
  if (!root) return;
  if (!root.children.length) {
    root.innerHTML = ['', ...LOOT_TYPES].map(type => `
      <button type="button" class="loot-pill loot-${type || 'Any'}" data-loot="${type}" role="radio" title="${esc(type ? rewardHint(type) : 'Every contract')}">
        <span class="ico">${iconSvg(type || 'Any')}</span>
        <span class="name">${type || 'Any'}</span>
        <span class="count"></span>
      </button>`).join('');
    root.querySelectorAll('.loot-pill').forEach(el => {
      el.onclick = () => {
        // Clicking the active pill goes back to Any.
        state.board.reward = state.board.reward === el.dataset.loot ? '' : el.dataset.loot;
        renderOffers();
      };
    });
  }
  const offers = offersBeforeLoot();
  root.querySelectorAll('.loot-pill').forEach(el => {
    const on = (state.board.reward || '') === el.dataset.loot;
    const n = offers.filter(o => offerPays(o, el.dataset.loot)).length;
    el.classList.toggle('on', on);
    el.classList.toggle('none', !n);
    el.setAttribute('aria-checked', on ? 'true' : 'false');
    el.querySelector('.count').textContent = n;
  });
}

function filteredOffers() {
  const ui = state.board;
  const list = offersBeforeLoot().filter(o => offerPays(o, ui.reward));
  const sort = ui.sort || 'tier';
  list.sort((a, b) => {
    // The R&R trip is rare and doesn't stay long: always first.
    if (!!a.restId !== !!b.restId) return a.restId ? -1 : 1;
    if (sort === 'tier') return (b.tier || 0) - (a.tier || 0) || (b.rarity || 0) - (a.rarity || 0) || (a.title || '').localeCompare(b.title || '');
    if (sort === 'gold') {
      const ga = a.estGold ?? a.baseGold ?? 0;
      const gb = b.estGold ?? b.baseGold ?? 0;
      return gb - ga || (a.title || '').localeCompare(b.title || '');
    }
    if (sort === 'duration') {
      const da = a.workHours != null ? a.workHours : a.durationHours || 0;
      const db = b.workHours != null ? b.workHours : b.durationHours || 0;
      return db - da || (a.title || '').localeCompare(b.title || '');
    }
    if (sort === 'family') {
      return (a.family || '').localeCompare(b.family || '') || (a.title || '').localeCompare(b.title || '');
    }
    return (a.title || '').localeCompare(b.title || '');
  });
  return list;
}

function renderOffers() {
  const root = document.getElementById('offers');
  const count = document.getElementById('boardCount');
  const all = state.data?.offers || [];
  const ui = state.board;
  const orderKey = JSON.stringify([ui.q, ui.family, ui.zone, ui.tier, ui.reward, ui.sort]);
  const offers = holdOrder('board', orderKey, filteredOffers(), o => o.id);
  syncFilterClears('boardToolbar');
  renderLootPills();
  if (count) {
    count.textContent = offers.length === all.length
      ? `${all.length} contract${all.length === 1 ? '' : 's'}`
      : `Showing ${offers.length} of ${all.length}`;
  }
  if (!all.length) {
    root.innerHTML = `<div class="empty-illust"><img src="${ASSET}empty-board.jpg" alt=""/><p>No open contracts — wait for the next refresh.</p></div>`;
    return;
  }
  if (!offers.length) {
    root.innerHTML = '<div class="loading">No contracts match these filters</div>';
    return;
  }
  let grid = root.querySelector('.offers-grid');
  if (!grid) {
    root.innerHTML = '';
    grid = document.createElement('div');
    grid.className = 'offers-grid';
    root.appendChild(grid);
  }
  reconcileKeyed(grid, offers, o => o.id,
    o => { const el = document.createElement('article'); fillOfferCard(el, o); return el; },
    updateOfferCard);
}
