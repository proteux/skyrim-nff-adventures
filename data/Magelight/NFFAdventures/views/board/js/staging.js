// Right column: staged mission, team wells, chance, and the actions behind them.

// Load a planned mission back into the staging panel so its team can be changed.
function beginEditPending(m) {
  if (!m || !m.pending) return;
  state.editMissionId = m.id;
  state.offerId = null;
  state.members = (m.members || []).slice();
  state.activeId = m.id;
  state.preview = null;
  state.chancePct = null;
  preview();
  setTab('roster');
  render();
}

// Packed supplies live in three places: the live preview, a pending mission, or the unsent draft.
function consumableForMember(memberId) {
  const mid = Number(memberId);
  const fromPreview = (state.preview?.consumables || []).find(c => Number(c.memberFormId) === mid);
  if (fromPreview) return fromPreview;
  if (state.editMissionId) {
    const m = editingPending();
    return (m?.consumables || []).find(c => Number(c.memberFormId) === mid) || null;
  }
  const draft = state.data?.draftConsumables;
  if (draft && draft.offerId === state.offerId) {
    return (draft.items || []).find(c => Number(c.memberFormId) === mid) || null;
  }
  return null;
}

function supplyChipLabel() {
  return selectedOffer()?.restId ? '+ cure' : '+ supply';
}

// What setting out tired adds, or '' when they are fit to go.
function tiredRisk(f) {
  const adjust = f ? powerAdjustOf(f) : null;
  const hurt = Math.round(Number(adjust?.tiredInjury) || 0);
  const change = Math.round(Number(adjust?.tiredChange) || 0);
  const parts = [];
  if (hurt > 0) parts.push(`+${hurt}% risk of injury, even if it goes well`);
  if (change > 0) parts.push(`+${change}% risk of coming back worse off`);
  return parts.length ? `Tired: ${parts.join(', ')}` : '';
}

// What the staged contract does to their energy: "64% -> 30%".
function patchWellEnergy(col, f) {
  let line = col.querySelector('.well-energy');
  if (!line) {
    line = document.createElement('div');
    line.className = 'well-energy';
    col.insertBefore(line, col.querySelector('.supply-chip'));
  }
  const offer = selectedOffer();
  const now = f ? Math.round(f.energy ?? 100) : 0;
  let after = null;
  if (f && offer?.restId) after = 100;
  else if (f) {
    const drain = powerAdjustOf(f)?.drain;
    // The same comparison as the engine: exactly used up counts as empty.
    if (drain != null) after = Math.max(0, (f.energy ?? 100) - drain);
  }
  const leave = !offer?.restId && after != null && after <= 0;
  const risk = tiredRisk(f);
  line.textContent = !f ? '' : after == null ? `Energy ${now}%`
    : leave ? 'Will need leave' : `${now}% \u2192 ${Math.max(1, Math.round(after))}%`;
  line.classList.toggle('out', leave);
  line.classList.toggle('tired', !leave && !!risk);
  const days = Math.max(1, Math.round(Number(powerAdjustOf(f)?.leaveDays) || 0));
  line.title = !f ? '' : leave
    ? `This uses up their energy. They finish the mission, then take about ${days} ${days === 1 ? 'day' : 'days'} off.${risk ? ` ${risk}` : ''}`
    : risk ? risk : offer?.restId ? 'They come back fully rested' : 'Energy now, and after this mission. They recover at home';
}

function renderWells() {
  const roster = state.data?.roster || [];
  document.querySelectorAll('.well-col').forEach((col, i) => {
    const well = col.querySelector('.well');
    const chip = col.querySelector('.supply-chip');
    const id = state.members[i];
    const f = roster.find(x => x.formId === id);
    if (!well) return;
    patchWellEnergy(col, f);
    if (!f) {
      well.className = 'well';
      well.innerHTML = '<span class="empty-hint">+</span>';
      well.onclick = () => setTab('roster');
      if (chip) {
        chip.disabled = true;
        chip.className = 'supply-chip';
        chip.innerHTML = supplyChipLabel();
        chip.onclick = null;
      }
      return;
    }
    well.className = 'well filled';
    well.innerHTML = `<img src="${portrait(f.formIdHex, f.portraitRev)}" onerror="this.outerHTML='<div class=ph>NPC</div>'"/><div class="label">${esc(f.name)}</div>`;
    well.onclick = () => toggleMember(f.formId);
    if (chip) {
      const packed = consumableForMember(f.formId);
      chip.disabled = false;
      if (packed) {
        chip.className = 'supply-chip filled';
        chip.innerHTML = `${esc(packed.name || 'Supply')}<span class="match">${esc(packed.treatMut ? 'cures ' + traitName(packed.treatMut).toLowerCase() : packed.match || '')}</span>`;
      } else {
        chip.className = 'supply-chip';
        chip.innerHTML = supplyChipLabel();
      }
      chip.onclick = (ev) => { ev.stopPropagation(); openSupplyModal(f); };
    }
  });
}

// Team Power against what the contract needs; their ratio is the success chance.
function powerLineHtml(offer, p) {
  const base = Number(p?.requirement ?? offer?.requirement ?? 0);
  if (!base) return '';
  // Without a preview nobody is picked, so every requirement is unmet.
  const need = Math.round(p?.requiredPower ?? base + unmetPowerCost(base) * (offer?.demands || []).length);
  const extra = need - Math.round(base);
  const tip = extra > 0
    ? `This mission needs ${Math.round(base)} Power, plus ${extra} for unmet requirements`
    : `This mission needs ${need} Power`;
  if (!p || !state.members.length) {
    return factRowHtml('Power needed', `<strong>${need}</strong>`, tip);
  }
  const team = Math.round(p.teamPower);
  return factRowHtml('Team Power', `<strong>${team}</strong> / ${need}`, tip, team >= need ? 'enough' : 'short');
}

function factRowHtml(label, valueHtml, tip = '', cls = '') {
  return `<div class="fact-row"${tip ? ` title="${esc(tip)}"` : ''}><span>${esc(label)}</span><span class="num ${cls}">${valueHtml}</span></div>`;
}

function renderChance() {
  const p = state.preview;
  const pctEl = document.getElementById('chancePct');
  const bar = document.getElementById('chanceBar');
  const facts = document.getElementById('chanceFacts');
  const offer = selectedOffer();
  const thumb = document.getElementById('zoneThumb');
  const label = document.getElementById('chanceLabel');

  // The first mission's easier terms ride on the odds as a footnote.
  const first = !!offer?.firstMission;
  const rest = !!offer?.restId;
  pctEl.classList.toggle('sure', rest);
  bar.parentElement.hidden = rest;
  label.innerHTML = rest ? '' : `estimated<br/>success${first ? '<sup class="first-star">*</sup>' : ''}`;
  if (first) label.title = FIRST_MISSION_HINT;
  else label.removeAttribute('title');

  if (offer) {
    const art = missionArt(offer);
    if (thumb.dataset.art !== art) {
      thumb.dataset.art = art;
      thumb.onerror = () => { thumb.onerror = null; thumb.src = zoneAsset(offer.zone); };
      thumb.src = art;
    }
    thumb.classList.toggle('trip-art', rest);
    thumb.classList.add('show');
  } else {
    thumb.classList.remove('show');
  }

  if (rest && !p?.error) {
    pctEl.textContent = 'Guaranteed';
    facts.innerHTML = 'Everyone comes back at full energy. Pack the right food or drink to cure one trait each.';
    return;
  }

  if (!p || p.error) {
    pctEl.textContent = '—';
    bar.style.width = '0%';
    if (p && p.error) {
      facts.textContent = p.error;
      return;
    }
    // Offer selected but preview not back yet — still show clickable gates from the contract.
    const pending = offer && (offer.demands || []).length
      ? demandChipsHtml(offer.demands, offer.requirement)
      : (offer ? 'No skill gates on this contract.' : 'Select a contract and fill the wells.');
    facts.innerHTML = pending + powerLineHtml(offer, null);
    bindStagingDemandClicks(facts);
    return;
  }
  const pct = Math.round(p.successChance);
  pctEl.textContent = pct + '%';
  bar.style.width = pct + '%';
  if (state.chancePct !== pct) {
    state.chancePct = pct;
    bar.style.animation = 'none';
    void bar.offsetWidth;
    bar.style.animation = 'barFill 0.55s ease-out';
  }
  const dem = demandChipsHtml(p.demands || [], p.requirement);
  const consPower = Number(p.consumablePower || 0);
  const supplies = consPower > 0 ? factRowHtml('Supplies', `+${Math.round(consPower)}`) : '';
  const boon = Number(p.energyBoon) > 0
    ? factRowHtml('Refreshed', `\u2212${Math.round(p.energyBoon)}% energy`,
      'Someone on this team is back from an R&R trip, so the mission costs everyone less energy. Only the best boon counts, and only that one uses up a mission', 'enough') : '';
  const tired = stagedRosterMembers().map(f => {
    const risk = tiredRisk(f);
    return risk ? factRowHtml(`${f.name} is tired`, `+${Math.round(Number(powerAdjustOf(f).tiredInjury) || 0)}% injury`, risk, 'short') : '';
  }).join('');
  facts.innerHTML = `${dem || 'No skill gates on this contract.'}${powerLineHtml(offer, p)}${supplies}${boon}${tired}`;
  bindStagingDemandClicks(facts);
}

// Travel depends on the team, so the total waits for a preview.
function stagedDurationParts(offer) {
  const p = state.preview;
  if (p && !p.error && state.members.length > 0 && p.durationHours != null) {
    const total = Math.round(p.durationHours);
    const travel = Math.round(p.travelHours || 0);
    const work = Math.round(p.workHours != null ? p.workHours : offer.durationHours || 0);
    if (offer.firstMission || offer.restId) {
      return { chip: `${formatHours(total)} total`, note: '' };
    }
    return {
      chip: `${formatHours(total)} total`,
      note: travel > 0
        ? `${formatHours(work)} on site · ${formatHours(travel)} travel round-trip`
        : `${formatHours(work)} on site`,
    };
  }
  const work = Math.round(offer.workHours != null ? offer.workHours : offer.durationHours || 0);
  return {
    chip: `${formatHours(work)} ${offer.restId ? 'total' : 'work'}`,
    note: offer.firstMission || offer.restId ? '' : 'Travel added once a team is staged',
  };
}

function updateStagedMeta() {
  const offer = selectedOffer();
  const root = document.getElementById('stagedMission');
  if (!offer || !root || root.hidden) return;

  const parts = offerTitleParts(offer);
  const kicker = document.getElementById('stagedKicker');
  const title = document.getElementById('stagedTitle');
  const shape = document.getElementById('stagedShape');
  const chips = document.getElementById('stagedChips');

  kicker.textContent = offer.restId ? 'R&R' : `${offer.family || 'Contract'} · Tier ${offer.tier}`;
  title.textContent = parts.stem || offer.title;

  shape.innerHTML = contractShapeHtml(offer);

  const dur = stagedDurationParts(offer);
  const p = state.preview;
  const xp = offerXpEstimate(offer);
  const longCls = offerDurationLong(offer) || (p && p.durationHours >= longMissionHours()) ? ' long' : '';

  const cost = offerCost(offer);
  const pending = editingPending();
  const alreadyCharged = !!(pending && (pending.goldSpent > 0));
  const costBroke = !alreadyCharged && !canAffordCost(cost);
  // Time and cost on the first row; what it pays on the second.
  chips.innerHTML = `
    <span class="chip${longCls}" title="${esc(dur.note)}"><img src="${ASSET}icon-clock.jpg" alt=""/>${esc(dur.chip)}</span>
    <span class="chip${costBroke ? ' bad' : ''}" title="${alreadyCharged ? 'Already paid on dispatch' : costBroke ? 'Not enough gold' : 'Dispatch cost'}"><img src="${ASSET}icon-gold.jpg" alt=""/>${cost}g ${alreadyCharged ? 'paid' : 'cost'}</span>
    <span class="chip-break"></span>
    ${offer.restId ? '' : `<span class="chip" title="Adventure XP on success">${esc(xp.label)}</span>
    ${estHaulChip(offer)}`}
    <span class="chip">${esc(offer.place || parts.zone || offer.zone || '')}</span>`;
}

function syncStagingActions() {
  const editing = !!editingPending();
  const staged = !!selectedOffer();
  const canSend = staged && state.members.length >= 1;
  const btn = document.getElementById('btnStart');
  btn.disabled = !canSend;
  btn.textContent = editing ? 'Update Team' : 'Plan Mission';
  document.getElementById('btnSkip').disabled = !staged || editing;
  document.getElementById('btnClear').disabled = !staged;
}

function toggleMember(id) {
  const i = state.members.indexOf(id);
  if (i >= 0) {
    state.members.splice(i, 1);
    clearMemberConsumable(id);
  } else if (state.members.length < 3) {
    state.members.push(id);
  }
  preview();
  render();
}

// Ask the engine to score the staged team. The answer arrives through __nffa.setPreview.
function preview() {
  // Picked for an R&R trip while on leave, then another contract was chosen: they can't go on that one.
  const offer = selectedOffer();
  if (offer && !offer.restId) {
    const roster = state.data?.roster || [];
    state.members = state.members.filter(id => {
      const stays = roster.find(f => f.formId === id)?.status !== 'Vacation';
      if (!stays) clearMemberConsumable(id);
      return stays;
    });
  }
  if (state.editMissionId) {
    call('previewPending', { missionId: state.editMissionId, members: state.members });
  } else if (state.offerId) {
    call('preview', { offerId: state.offerId, members: state.members });
  }
}

function clearMemberConsumable(memberFormId) {
  const payload = {
    memberFormId,
    offerId: state.offerId || '',
    missionId: state.editMissionId || '',
  };
  call('clearConsumable', payload);
}

// Draft supplies go back to the player. A pending mission keeps its own.
function clearStaging() {
  if (!state.editMissionId) {
    call('releaseDraftConsumables');
  }
  state.editMissionId = null;
  state.offerId = null;
  state.members = [];
  state.preview = null;
  state.chancePct = null;
}

function syncStagingVisibility() {
  const shell = document.querySelector('.shell');
  if (!shell) return;
  // Keep the staged contract + wells visible while picking on Roster.
  const show = state.tab === 'board' || state.tab === 'roster';
  shell.classList.toggle('no-staging', !show);
}

// Go through the real select so the filter state and its .combo label stay in sync.
function applyRosterSkillFilter(skillKey) {
  if (!skillKey) return;
  const skillSel = document.getElementById('rosterSkill');
  if (!skillSel) return;
  if (!Array.from(skillSel.options).some(o => o.value === skillKey)) return;
  setTab('roster');
  skillSel.value = skillKey;
  skillSel.dispatchEvent(new Event('change', { bubbles: true }));
}

function bindStagingDemandClicks(root) {
  if (!root) return;
  root.querySelectorAll('.demand[data-skill]').forEach(el => {
    const go = (e) => {
      e.preventDefault();
      e.stopPropagation();
      applyRosterSkillFilter(el.dataset.skill);
    };
    el.onclick = go;
    el.onkeydown = (e) => {
      if (e.key === 'Enter' || e.key === ' ') go(e);
    };
  });
}
