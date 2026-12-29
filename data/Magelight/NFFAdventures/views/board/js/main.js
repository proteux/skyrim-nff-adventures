// Loads last: full render, tab switching, event wiring, startup.

// Full redraw from state. Ticks use the patch functions instead.
function render() {
  const d = state.data;
  if (!d) return;

  // The board refreshed and took the contract being staged with it. The team stays picked.
  if (state.offerId && !state.editMissionId && !selectedOffer()) {
    call('releaseDraftConsumables');
    state.offerId = null;
    state.preview = null;
    state.chancePct = null;
  }

  const maxTier = maxTierUnlocked();
  document.getElementById('statRank').textContent = `${d.orderRank} · T${maxTier}`;
  const running = activeRunning().length;
  document.getElementById('statSlots').textContent = running + '/3';
  document.getElementById('railRank').textContent = d.orderRank;
  document.getElementById('railSub').textContent = 'v' + d.version + ' · Tier ' + maxTier;
  {
    const into = d.xpIntoLevel ?? 0;
    const need = Math.max(1, d.xpToNext ?? 40);
    const pct = Math.max(0, Math.min(100, (into / need) * 100));
    document.getElementById('xpFill').style.width = pct + '%';
    const unlockAt = nextTierUnlockLevel();
    const unlockHint = unlockAt == null
      ? 'Max tier unlocked'
      : `Tier ${maxTier + 1} at adventure ${unlockAt}`;
    document.getElementById('xpCaption').textContent =
      `${into} / ${need} XP · ${unlockHint}`;
    document.getElementById('xpMeter').title =
      `Adventure XP (${d.adventureXp ?? 0} total) · contracts up to Tier ${maxTier}`;
  }
  document.getElementById('railConc').textContent = running + ' / 3';
  document.getElementById('railWins').textContent = d.successes ?? 0;
  document.querySelectorAll('#slotMeter i').forEach((i, idx) => i.classList.toggle('on', idx < running));
  document.getElementById('gmHint').textContent = 'Settle hauls with ' + gmName();

  const togTrack = document.getElementById('togTrackSera');
  if (togTrack) {
    togTrack.classList.toggle('on', !!d.trackSera);
    togTrack.setAttribute('aria-checked', d.trackSera ? 'true' : 'false');
  }
  renderMutationDebug();
  renderConfig();
  renderDisplay();

  renderCoach();
  renderAttention();
  renderOffers();
  renderRoster();
  renderActive();
  renderReports();
  renderWells();
  renderChance();

  const n = (d.offers || []).length;
  const free = Math.max(0, 3 - running);
  const slotHint = free === 0 ? 'slots full' : ('pick up to ' + free);
  document.getElementById('offersSub').textContent =
    (n ? n + ' offer' + (n === 1 ? '' : 's') + ' · ' + slotHint + ' · ' : '')
    + 'refresh every 4h · Tier ≤ ' + maxTier;

  // Drop edit mode if that pending outing vanished (cancel / activate).
  if (state.editMissionId && !editingPending()) {
    state.editMissionId = null;
  }

  const offer = selectedOffer();
  const editing = !!editingPending();
  const staged = document.getElementById('stagedMission');
  const stagingSub = document.getElementById('stagingSub');
  if (offer) {
    staged.hidden = false;
    updateStagedMeta();
    stagingSub.textContent = editing
      ? `Editing pending · ${state.members.length}/3`
      : `${state.members.length}/3 companions`;
  } else {
    staged.hidden = true;
    stagingSub.textContent = '1–3 companions';
  }
  syncStagingActions();
  syncStagingVisibility();
}

function setTab(tab) {
  // Coming back to a list sorts it again; while it is open the order holds.
  if (tab !== state.tab && state.data) {
    releaseOrder(tab);
    if (tab === 'roster') renderRoster();
    else if (tab === 'board') renderOffers();
  }
  state.tab = tab;
  document.querySelectorAll('.tab').forEach(t => t.classList.toggle('active', t.dataset.tab === tab));
  document.querySelectorAll('.center-pane').forEach(p => {
    p.classList.toggle('active', p.id === 'pane-' + tab);
  });
  if (tab === 'config') openPoses();
  syncStagingVisibility();
}

document.querySelectorAll('.tab').forEach(b => b.onclick = () => setTab(b.dataset.tab));
document.getElementById('btnClose').onclick = () => call('close', '');
document.getElementById('btnDispatch').onclick = () => {
  const pending = pendingMissions();
  if (pending.length < 1) return;
  if (!canAffordCost(pendingUnpaidCost(pending))) return;
  call('dispatch', '');
};

enhancePaneSelects();
document.getElementById('rosterSearch').addEventListener('input', syncRosterFiltersFromDom);
['rosterStatus', 'rosterLocation', 'rosterSpecialty', 'rosterSkill', 'rosterSort'].forEach(id => {
  document.getElementById(id).addEventListener('change', syncRosterFiltersFromDom);
});
document.getElementById('boardSearch').addEventListener('input', syncBoardFiltersFromDom);
['boardFamily', 'boardZone', 'boardTier', 'boardSort'].forEach(id => {
  document.getElementById(id).addEventListener('change', syncBoardFiltersFromDom);
});
document.getElementById('reportSearch').addEventListener('input', syncReportsFiltersFromDom);
document.getElementById('reportOutcome').addEventListener('change', syncReportsFiltersFromDom);
document.querySelectorAll('.pane-toolbar .filter-clear').forEach(btn => {
  btn.addEventListener('click', (e) => {
    e.preventDefault();
    e.stopPropagation();
    clearFilter(btn.dataset.clear);
  });
});
(() => {
  const bindToggle = (id, get, set) => {
    const tog = document.getElementById(id);
    if (!tog) return;
    const flip = () => set(!get());
    tog.addEventListener('click', flip);
    tog.addEventListener('keydown', (e) => {
      if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); flip(); }
    });
    syncRosterToggle(id, get());
  };
  bindToggle('rosterNearby', () => state.roster.nearby, setRosterNearby);
  bindToggle('rosterParty', () => state.roster.party, setRosterParty);
  syncFilterClears('rosterToolbar');
  syncFilterClears('boardToolbar');
  syncFilterClears('reportsToolbar');
})();
document.getElementById('btnStart').onclick = () => {
  if (state.members.length < 1) return;
  if (state.editMissionId) {
    if (!editingPending()) return;
    call('updatePending', { missionId: state.editMissionId, members: state.members.slice() });
    setTab('active');
    return;
  }
  if (!state.offerId) return;
  call('start', { offerId: state.offerId, members: state.members.slice() });
  clearStaging();
  setTab('active');
  render();
};
document.getElementById('btnSkip').onclick = () => {
  if (state.editMissionId) return;
  if (!state.offerId) return;
  call('skip', state.offerId);
  clearStaging();
  preview();
  render();
};
document.getElementById('btnClear').onclick = () => { clearStaging(); preview(); render(); };
document.getElementById('btnReset').onclick = (e) => {
  if (confirmClick(e.currentTarget, 'Click again to reset everything')) call('resetAll', '');
};
bindMutChanceControls();
bindPoses();
bindStuckCopies();
(() => {
  const tog = document.getElementById('togTrackSera');
  if (!tog) return;
  const flip = () => call('setTrackSera', state.data && state.data.trackSera ? '0' : '1');
  tog.onclick = flip;
  tog.onkeydown = (e) => {
    if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); flip(); }
  };
})();
document.getElementById('btnForceOk').onclick = () => {
  const m = activeMissionLabel();
  if (m) call('forceComplete', { id: m.id, success: true });
};
document.getElementById('btnForceFail').onclick = () => {
  const m = activeMissionLabel();
  if (m) call('forceComplete', { id: m.id, success: false });
};
document.getElementById('btnWearOut').onclick = () => call('setEnergy', { members: state.members, energy: 0 });
document.getElementById('btnTire').onclick = () => call('setEnergy', { members: state.members, energy: 30 });
document.getElementById('btnEndLeave').onclick = () => call('endLeave', '');
document.getElementById('btnPostRest').onclick = () => call('postRest', '');
document.getElementById('btnUnstick').onclick = () => call('unstickFollowers', '');

document.querySelectorAll('.hist-sub').forEach(btn => {
  btn.onclick = () => setHistSub(btn.dataset.hist);
});
document.querySelectorAll('#histEventFilters .hist-filter').forEach(btn => {
  btn.onclick = () => {
    state.hist.eventFilter = btn.dataset.filter || 'all';
    renderHistEvents();
  };
});
const histEventSearch = document.getElementById('histEventSearch');
if (histEventSearch) {
  histEventSearch.addEventListener('input', () => {
    state.hist.eventQ = histEventSearch.value || '';
    renderHistEvents();
  });
}
const histTraitSearch = document.getElementById('histTraitSearch');
if (histTraitSearch) {
  histTraitSearch.addEventListener('input', () => {
    state.hist.traitQ = histTraitSearch.value || '';
    renderHistTraits();
  });
}
const histRelSearch = document.getElementById('histRelSearch');
if (histRelSearch) {
  histRelSearch.addEventListener('input', () => {
    state.hist.relQ = histRelSearch.value || '';
    renderHistRels();
  });
}
document.querySelectorAll('#histStatFilters .hist-filter').forEach(btn => {
  btn.onclick = () => {
    state.hist.statView = btn.dataset.filter || 'order';
    renderHistStats();
  };
});
const histStatSearch = document.getElementById('histStatSearch');
if (histStatSearch) {
  histStatSearch.addEventListener('input', () => {
    state.hist.statQ = histStatSearch.value || '';
    renderHistStats();
  });
}
const debugMutSearch = document.getElementById('debugMutSearch');
if (debugMutSearch) {
  debugMutSearch.addEventListener('input', () => {
    state.hist.mutQ = debugMutSearch.value || '';
    renderHistDebug();
  });
}

// Full snapshot on open; slim tick while open (C++ escalates to setState on structure changes).
call('refresh', '');
setInterval(() => call('tick', ''), 2000);
