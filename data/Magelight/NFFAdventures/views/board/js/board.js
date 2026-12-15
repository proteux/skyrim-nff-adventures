// Board tab: mission offers.

// What a card shows. If this is unchanged the card is patched, not rebuilt.
function offerSig(o) {
  return JSON.stringify({
    title: o.title, zone: o.zone, family: o.family, tier: o.tier,
    durationHours: Math.round(o.durationHours || 0),
    baseGold: o.baseGold, estGold: o.estGold,
    estHaulGoldMin: o.estHaulGoldMin, estHaulGoldMax: o.estHaulGoldMax,
    hasGearReward: o.hasGearReward, relicChance: o.relicChance,
    difficulty: o.difficulty, rarity: o.rarity, rewardTypes: o.rewardTypes,
    demands: o.demands,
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
  const family = o.family || 'Combat';
  const parts = offerTitleParts(o);
  el.className = 'offer family-' + family + ' ' + rarityClass(o.rarity)
    + (selected ? ' selected' : '');
  el.tabIndex = 0;
  el.innerHTML = `
    <div class="hero">
      <img src="${zoneAsset(o.zone)}" alt=""/>
      <span class="family-stamp" title="Mission type: ${esc(family)}">
        <img src="${familyIcon(family)}" alt=""/>
      </span>
      <div class="hero-pills">
        <div class="family-badge" title="Mission type">${esc(family)}</div>
        <div class="rarity-badge" title="Loot ceiling (mild dispatch cost premium)">${esc(rarityLabel(o.rarity))}</div>
      </div>
      <div class="tier-badge">
        <div class="n">${o.tier}</div>
        <div class="l">Tier</div>
      </div>
      <div class="zone-name">${esc(parts.zone || o.zone || '')}</div>
    </div>
    <div class="body">
      <h3><span class="stem">${esc(parts.stem || o.title)}</span></h3>
      <div class="diff-row">
        <span class="shape-l">Difficulty</span>
        ${starCell(o.difficulty, 'Raises requirement, duration, and Adventure XP')}
      </div>
      ${rewardsHtml(o)}
      ${costEffortHtml(o)}
      ${threatsHtml(o.demands, demPreview)}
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

function filteredOffers() {
  const ui = state.board;
  const q = (ui.q || '').trim().toLowerCase();
  let list = (state.data?.offers || []).slice();
  if (q) {
    list = list.filter(o => {
      const parts = offerTitleParts(o);
      const hay = [o.title, o.zone, parts.stem, parts.zone, o.family].join(' ').toLowerCase();
      return hay.includes(q);
    });
  }
  if (ui.family) list = list.filter(o => o.family === ui.family);
  if (ui.zone) {
    const z = ui.zone.toLowerCase();
    list = list.filter(o => (o.zone || '').toLowerCase().includes(z));
  }
  if (ui.tier) {
    const t = Number(ui.tier);
    list = list.filter(o => Number(o.tier) === t);
  }
  if (ui.reward) {
    list = list.filter(o => (o.rewardTypes || []).includes(ui.reward));
  }
  const sort = ui.sort || 'name';
  list.sort((a, b) => {
    if (sort === 'tier') return (b.tier || 0) - (a.tier || 0) || (a.title || '').localeCompare(b.title || '');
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
  const offers = filteredOffers();
  syncFilterClears('boardToolbar');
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
