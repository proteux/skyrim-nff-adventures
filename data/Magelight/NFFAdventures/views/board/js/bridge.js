// window.__nffa: what src/ui/Board.cpp calls to push data in.

window.__nffa = {
  // The player opened the board; a snapshot follows.
  onOpen() {
    releaseOrder();
  },
  // Full board snapshot — open + UI actions. C++ also escalates Tick→State on structure changes.
  setState(s) {
    state.data = s;
    nudgeTutorialTab();
    render();
    // Gear or settings may have changed under a staged team.
    if (state.offerId || state.editMissionId) preview();
  },
  // Slim while-open channel: timers, canCapture, injury hours, status mirrors.
  setTick(t) {
    if (!state.data || !t) return;
    const activeBy = new Map((t.active || []).map(m => [String(m.id), m]));
    (state.data.active || []).forEach(m => {
      const u = activeBy.get(String(m.id));
      if (!u) return;
      m.remainingHours = u.remainingHours;
      m.progress = u.progress;
      m.pending = u.pending;
      m.completed = u.completed;
      m.success = u.success;
      m.claimed = u.claimed;
      if ('phase' in u) m.phase = u.phase;
      if ('phaseProgress' in u) m.phaseProgress = u.phaseProgress;
      if ('revealedDurationHours' in u) m.revealedDurationHours = u.revealedDurationHours;
      if ('revealedRemainingHours' in u) m.revealedRemainingHours = u.revealedRemainingHours;
      if ('baselineDurationHours' in u) m.baselineDurationHours = u.baselineDurationHours;
      if ('setback' in u) m.setback = u.setback;
      if ('delayOutbound' in u) m.delayOutbound = u.delayOutbound;
      if ('delayWork' in u) m.delayWork = u.delayWork;
      if ('delayReturn' in u) m.delayReturn = u.delayReturn;
      if ('oneWayHours' in u) m.oneWayHours = u.oneWayHours;
      if ('workHours' in u) m.workHours = u.workHours;
    });
    const liveBy = new Map((t.roster || []).map(f => [f.formId, f]));
    (state.data.roster || []).forEach(f => {
      const u = liveBy.get(f.formId);
      if (!u) return;
      f.status = u.status;
      f.injuryHours = u.injuryHours;
      f.injuryDone = u.injuryDone;
      f.canCapture = u.canCapture;
      f.nearby = u.nearby;
      if ('location' in u) f.location = u.location;
      f.energy = u.energy;
      f.tired = u.tired;
      f.leaveHours = u.leaveHours;
      f.leaveDone = u.leaveDone;
      f.leaveAt = u.leaveAt;
      f.boon = u.boon;
      f.boonMissions = u.boonMissions;
    });
    patchActiveTimers();
    // Soft patch only — full renderRoster on every tick restarts vital bar DOM (and used to
    // re-run barFill). Nearby filter is applied by hiding cards in place.
    patchRosterLive();
    applyRosterVisibility();
    patchChromeLive();
  },
  setPreview(p) {
    state.preview = p;
    renderChance();
    renderWells();
    updateStagedMeta();
    renderRoster();
    const offer = selectedOffer();
    if (offer && state.offerId) {
      const el = document.querySelector(`.offer.selected`);
      if (el) updateOfferCard(el, offer);
    }
  },
  setPortraits(list) {
    onPortraitList(Array.isArray(list) ? list : []);
  },
  setBoothPoses(payload) {
    onBoothPoses(payload);
  },
  setStuckCopies(list) {
    onStuckCopies(list);
  },
  setPoseScan(mods) {
    onPoseScan(mods);
  },
  setPlayerGear(payload) {
    // Values are for one follower; ignore a late answer meant for another.
    if (!payload || Number(payload.formId || 0) !== Number(state.kitModal.formId || 0)) return;
    state.kitModal.gear = (Array.isArray(payload.items) ? payload.items : [])
      .sort((a, b) => Math.round(b.change || 0) - Math.round(a.change || 0) || (b.value || 0) - (a.value || 0));
    renderKitModalList();
  },
  setPlayerConsumables(list) {
    state.supplyModal.items = Array.isArray(list) ? list : [];
    renderSupplyModalList();
  },
  setOutfitKit(payload) {
    if (!payload || !state.data || !Array.isArray(state.data.roster)) return;
    const fid = Number(payload.formId || 0);
    const row = state.data.roster.find(f => Number(f.formId) === fid);
    if (!row) return;
    if ('hasKit' in payload) row.hasAdventureKit = !!payload.hasKit;
    if ('hasNormalChest' in payload) row.hasNormalChest = !!payload.hasNormalChest;
    if (Array.isArray(payload.items)) row.equipment = payload.items;
    const card = document.querySelector(`.card[data-fid="${fid}"]`);
    if (card && cardTabOf(fid) === 'equipment') fillRosterCard(card, row);
  }
};
