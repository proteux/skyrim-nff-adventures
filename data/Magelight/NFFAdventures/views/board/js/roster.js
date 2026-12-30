// Roster tab: follower cards.

// Hide the element when the place is unknown, so the line shows no gap.
function patchLocation(el, location) {
  const node = el.querySelector('[data-location]');
  if (!node) return;
  const text = (location || '').trim();
  if (text) {
    node.hidden = false;
    node.textContent = text;
  } else {
    node.hidden = true;
    node.textContent = '';
  }
}

// "Windpeak Inn, 4d 3h left"
function leaveText(f) {
  const place = f.leaveAt && f.leaveAt !== 'home' ? f.leaveAt : 'At home';
  return `${place}, ${formatHours(Math.max(1, f.leaveHours))} left`;
}

const ENERGY_TITLE = 'Energy is used to go on missions, and recovers automatically while they stay at home. More Stamina makes it last longer. If it runs out, they finish the mission and take leave. Sent out tired, they get hurt more easily and may come back worse off';

// "Missions cost 50% less energy for the whole team. 3 missions left"
function boonText(f) {
  const n = f.boonMissions;
  return `Refreshed by R&R: missions cost ${Math.round(f.boon)}% less energy for the whole team. ${n} mission${n === 1 ? '' : 's'} left`;
}

function energyHtml() {
  return `<div class="vital energy" data-energy>
    <span class="k"></span><span class="v"></span><div class="bar"><span></span></div>
  </div>`;
}

// On leave or injured, the row counts down to their return instead and the bar fills as they rest.
function patchEnergy(card, f) {
  const node = card.querySelector('[data-energy]');
  if (!node) return;
  const away = Number(f.leaveHours) > 0;
  const hurt = !away && f.status === 'Injured';
  const resting = away || hurt;
  const hoursLeft = Math.max(1, Number(away ? f.leaveHours : f.injuryHours) || 0);
  const energy = Math.round(f.energy ?? 100);
  const pct = Math.max(0, Math.min(100, away ? Math.round((f.leaveDone || 0) * 100)
    : hurt ? Math.round((f.injuryDone || 0) * 100) : energy));
  node.classList.toggle('low', !resting && !!f.tired);
  node.classList.toggle('away', resting);
  const boon = Number(f.boon) > 0;
  node.title = (away ? `Worn out and on leave. ${leaveText(f)}, then back at full energy.\n` : '')
    + (hurt ? `Injured, ${formatHours(hoursLeft)} left. Energy ${energy}%.\n` : '')
    + (boon ? `${boonText(f)}.\n` : '') + ENERGY_TITLE;
  node.classList.toggle('boon', boon);
  node.querySelector('.k').textContent = away ? 'On leave'
    : hurt ? 'Injured'
    : f.tired ? 'Tired'
    : boon ? `Refreshed \u00b7 ${f.boonMissions} left` : 'Energy';
  node.querySelector('.v').textContent = resting ? `${formatHours(hoursLeft)} left` : pct + '%';
  node.querySelector('.bar span').style.width = pct + '%';
}

// Runs on every tick. Touches only live fields, so cards are not rebuilt while being read.
function patchRosterLive() {
  const roster = state.data?.roster || [];
  document.querySelectorAll('#roster .card[data-fid]').forEach(card => {
    const id = Number(card.getAttribute('data-fid'));
    const f = roster.find(x => x.formId === id);
    if (!f) return;
    const disabled = !canStageFollower(f);
    card.classList.toggle('disabled', disabled);
    card.classList.toggle('selected', state.members.includes(f.formId));
    card.tabIndex = disabled ? -1 : 0;
    card.title = stageTitle(f);
    card.onclick = disabled ? null : () => toggleMember(f.formId);
    const btn = card.querySelector('.capture');
    if (btn) {
      btn.disabled = !f.canCapture;
      if (f.canCapture) btn.removeAttribute('title');
      else btn.title = 'Must be in the same cell or worldspace (and loaded)';
    }
    patchKitLock(card, f);
    const trackBtn = card.querySelector('.track');
    if (trackBtn) {
      trackBtn.classList.toggle('on', !!f.tracked);
      trackBtn.textContent = f.tracked ? 'Tracking' : 'Track';
      trackBtn.title = f.tracked ? 'Stop showing on the map' : 'Show on the map';
    }
    const badge = card.querySelector('.badge');
    if (badge) {
      const key = (f.status || '').toLowerCase().replace(/\s/g, '');
      badge.className = 'badge ' + key;
      badge.textContent = f.status || '';
    }
    patchEnergy(card, f);
    patchLocation(card, f.location);
  });
}

// Nearby / Active Party: hide without rebuilding cards (avoids vital bar refill flash).
function applyRosterVisibility() {
  const nearbyOn = !!state.roster.nearby;
  const partyOn = !!state.roster.party;
  const statusFilter = state.roster.status || '';
  const roster = state.data?.roster || [];
  let shown = 0;
  document.querySelectorAll('#roster .card[data-fid]').forEach(card => {
    const id = Number(card.getAttribute('data-fid'));
    const f = roster.find(x => x.formId === id);
    const hideNearby = nearbyOn && !(f && f.canCapture);
    // Busy = in party (or LotD dig). Hidden unless the toggle is on, or Status is Busy.
    const hideParty = !partyOn && f && f.status === 'Busy' && statusFilter !== 'Busy';
    const hide = hideNearby || hideParty;
    card.hidden = hide;
    if (!hide) shown += 1;
  });
  syncRosterPartyHint(shown === 0 && roster.length > 0 && roster.every(f => f.status === 'Busy'));
  const count = document.getElementById('rosterCount');
  const all = roster.length;
  if (count && all) {
    count.textContent = nearbyOn
      ? `${shown} of ${all} nearby · click to stage · right-click sets guild master`
      : `${shown} of ${all} shown · click to stage · right-click sets guild master`;
  }
}

// Every follower is in the party, so the grid is empty: tell the player how to free them up.
function syncRosterPartyHint(on) {
  const root = document.getElementById('roster');
  if (!root) return;
  let hint = root.querySelector('.roster-empty');
  if (!on) {
    if (hint) hint.remove();
    return;
  }
  if (!hint) {
    hint = document.createElement('div');
    hint.className = 'roster-empty';
    hint.innerHTML = `<p class="title">All your followers are in your active party</p>
      <p>Dismiss them to your player home with the Nether's Follower Framework MCM, and they'll show up here ready for missions.</p>
      <p class="sub">Turn on Active Party above to see them anyway.</p>`;
    root.insertBefore(hint, root.firstChild);
  }
}

function statusBadge(status) {
  const key = (status || '').toLowerCase().replace(/\s/g, '');
  return `<span class="badge ${key}">${esc(status)}</span>`;
}

function stageTitle(f) {
  if (!f) return 'Click to stage';
  if (canStageFollower(f)) {
    return state.members.includes(f.formId) ? 'Click to unstage' : 'Click to stage';
  }
  switch (f.status) {
    case 'OnMission':
      return 'Already on a mission';
    case 'Pending':
      return 'Staged on another outing — open it under Active Missions to edit';
    case 'Busy':
      return 'In your party (or on a dig)';
    case 'Injured': {
      const h = Number(f.injuryHours || 0);
      return h > 0
        ? `Injured — resting ${h.toFixed(1)}h`
        : 'Injured — resting';
    }
    case 'Vacation':
      return `Worn out and on leave. ${leaveText(f)}`;
    case 'HasLoot':
      return 'Mission haul ready — settle with the guild master';
    default:
      return f.status ? `Unavailable (${f.status})` : 'Unavailable';
  }
}

const SKILL_TRAIN_CAP = 90;
const CAP_TITLE = 'Focus skill is at the training cap (90) — pick another to keep gaining focus XP';

function focusCapped(f) {
  return !!f.focusSkill && skillOf(f, f.focusSkill) >= SKILL_TRAIN_CAP - 0.01;
}

function skillRowHtml(k, v, filterSkill, starredSkill, formId) {
  const pct = Math.max(0, Math.min(100, v));
  const hot = filterSkill && k === filterSkill ? ' hot' : '';
  const isStarred = !!(starredSkill && k === starredSkill);
  const starred = isStarred ? ' starred' : '';
  const capped = isStarred && v >= SKILL_TRAIN_CAP - 0.01 ? ' capped' : '';
  const canStar = FOCUSABLE_SKILLS.has(k);
  const capTitle = CAP_TITLE;
  const starBtn = canStar
    ? `<button type="button" class="star" data-skill="${esc(k)}" data-fid="${esc(String(formId))}" title="${capped ? capTitle : (isStarred ? 'Clear focus skill' : 'Focus training on this skill')}">${isStarred ? '★' : '☆'}</button>`
    : `<span class="star" aria-hidden="true"></span>`;
  const alert = capped
    ? `<span class="cap-alert" title="${esc(capTitle)}" aria-label="At training cap">⚠</span>`
    : '';
  return `<div class="skill-row${hot}${starred}${capped}">
    ${starBtn}
    <span class="lbl">${alert}${esc(SKILL_LABEL[k] || k)}</span>
    <span class="val">${Math.round(v)}</span>
    <div class="bar"><span style="width:${pct}%"></span></div>
  </div>`;
}

function allSkillsHtml(f, filterSkill) {
  const starredSkill = f.focusSkill || '';
  const cells = FAMILY_KEYS.map(fam => {
    const keys = FAMILY_SKILLS[fam] || [];
    const rows = keys.map(k => skillRowHtml(k, skillOf(f, k), filterSkill, starredSkill, f.formId)).join('');
    return `<div class="skill-family"><div class="fh">${esc(fam)}</div><div class="skills">${rows}</div></div>`;
  }).join('');
  const resistRows = RESIST_KEYS.map(k => skillRowHtml(k, skillOf(f, k), filterSkill, '', f.formId)).join('');
  const resists = `<div class="skill-family"><div class="fh">Resistances</div><div class="skills">${resistRows}</div></div>`;
  return `<div class="skills-grid">${cells}${resists}<div class="skill-family spell-list"></div></div>`;
}

const SPELL_LEVELS = [[100, 'Master'], [75, 'Expert'], [50, 'Adept'], [25, 'Apprentice'], [0, 'Novice']];

function spellLevel(required) {
  return SPELL_LEVELS.find(([min]) => (required || 0) >= min)?.[1] || 'Novice';
}

// Their spells with the Power each gives on the current mission type, best first. Only the first
// `slots` count, as in SpellbookPoints (src/mission/GearFormulas.h).
function rankedSpells(f) {
  const scoring = state.data?.spellScoring || {};
  const weights = scoring.weights?.[powerFamily()] || {};
  return (f.spells || [])
    .map(s => ({ ...s, value: (Number(s.power) || 0) * (weights[s.school] ?? 0) }))
    .sort((a, b) => b.value - a.value || (b.required || 0) - (a.required || 0) || (a.name || '').localeCompare(b.name || ''))
    .map((s, i) => ({ ...s, counts: i < (scoring.slots ?? 0) }));
}

function spellRowHtml(f, s) {
  const skill = skillOf(f, s.school);
  const short = skill < (s.required || 0);
  const tip = [s.counts ? 'Power from this spell' : 'Not counted: their best spells already fill the list. This is what it would be worth'];
  if (short) tip.push(`Gives less because their ${SKILL_LABEL[s.school] || s.school} is too low: needs ${s.required}, has ${Math.floor(skill)}`);
  const kind = `${SKILL_LABEL[s.school] || s.school} · ${spellLevel(s.required)}`;
  return `<div class="spell-row${s.counts ? '' : ' spare'}">
    ${schoolGlyphHtml(s.school)}
    <span class="lbl" title="${esc(`${s.name || 'Unnamed spell'}\n${kind}`)}">${esc(s.name || 'Unnamed spell')}</span>
    <span class="val${short ? ' short' : ''}" title="${esc(tip.join('\n'))}">${Math.round(s.value * 10) / 10}</span>
  </div>`;
}

function spellsHtml(f) {
  const spells = rankedSpells(f);
  const slots = state.data?.spellScoring?.slots ?? 0;
  const rows = spells.length ? spells.map(s => spellRowHtml(f, s)).join('') : '<p class="spell-none">No spells</p>';
  return `<div class="fh" title="${esc(`${powerFamily()} Power from spells. Only their best ${slots} count.`)}"><span>Spells</span><span>${powerPartsOf(f).spells}</span></div>
    <div class="spell-rows">${rows}</div>`;
}

// Mages can know a hundred spells, so the list is only built once their Skills tab is open.
function fillSpells(card, f) {
  const box = card.querySelector('.spell-list');
  if (box && !box.childElementCount && cardTabOf(f.formId) === 'skills') box.innerHTML = spellsHtml(f);
}

function gearKindHtml(g) {
  const slots = g.slots ? `<span class="slots" title="${esc(g.slots)}"> · ${esc(g.slots)}</span>` : '';
  const poor = g.suits != null && g.suits < 90
    ? `<span class="unsuited" title="Their skill with this is low next to their best, so it gives less Power"> · suits them ${g.suits}%</span>`
    : '';
  return `<span>${esc(g.type || g.kind || 'Gear')}</span>${slots}${poor}`;
}

// What the enchantment does. Plain items have no such line.
function effectsHtml(g) {
  if (!g.effects || !g.effects.length) return '';
  return `<span class="fx" title="${esc(g.effects.join('\n'))}">${esc(g.effects.join(' '))}</span>`;
}

// NFF dresses them in a plain copy of improved chest armor; missions still count the real one.
function wornPlainHtml(g, text) {
  return g.wornPlain
    ? `<span title="Your enchanting and tempering count on missions. While they travel with you, their NFF outfit dresses them in a plain copy"> · ${text}</span>`
    : '';
}

function slotLockedHtml(e) {
  return `<span class="change" title="${esc(e.lockedBy)} is locked in this slot">Slot locked</span>`;
}

// Gain or loss over what they wear in the same slots. Worn pieces have none.
function changeHtml(g) {
  if (g.change == null) return '<span class="change"></span>';
  const n = Math.round(g.change);
  const cls = n > 0 ? ' up' : n < 0 ? ' down' : '';
  return `<span class="change${cls}" title="Change from what they wear now">${n > 0 ? '+' : n < 0 ? '−' : '±'}${Math.abs(n)}</span>`;
}

function suitsText(f) {
  const s = f.suits;
  if (!s) return '';
  const others = [['heavy', 'heavy armor'], ['light', 'light armor']]
    .filter(([, label]) => label !== s.best).map(([k, label]) => `${label} ${s[k]}%`).join(', ');
  return `Best in ${s.best} (${others}).${s.dualWields ? ' Can dual wield one-handed weapons.' : ''}`;
}

// Why their gear can't be changed right now, or ''.
function kitLockReason(f) {
  if (f.status === 'OnMission') return 'On a mission — change their gear when they return';
  return f.nearby ? '' : 'Travel to them to change their gear';
}

function kitHint(f) {
  return kitLockReason(f) || (f.hasNormalChest
    ? 'Armor goes to their NFF Normal chest. Your enchanting and tempering count on missions, but the copy they wear is plain.'
    : 'No NFF Normal outfit. They put on anything better than what they wear.');
}

// Runs on every tick, so the buttons unlock as the player reaches them.
function patchKitLock(card, f) {
  const reason = kitLockReason(f);
  card.querySelectorAll('.send-kit, .apply-kit, .keep-best, .recall, .pin').forEach(btn => {
    const pinned = btn.dataset.pinned === '1';
    btn.disabled = !!reason || pinned || (btn.classList.contains('recall') && !(f.hasAdventureKit && btn.dataset.recall));
    btn.title = reason || (pinned ? 'Unlock it first' : btn.dataset.tip) || '';
  });
  const hint = card.querySelector('.kit-hint');
  if (hint) hint.textContent = kitHint(f);
}

function equippedTagHtml(e) {
  if (!e.equipped) return '';
  return e.inReserve
    ? '<span> · </span><span class="backup-tag">Backup</span>'
    : `<span> · </span><span class="worn-tag">Equipped${e.pair ? ' ×2' : e.offHand ? ', off hand' : ''}</span>`;
}

// The padlock shows the state; its tooltip says what a click does. The shackle opens and closes in CSS.
const LOCK_ICON = '<svg viewBox="0 0 24 24" aria-hidden="true" focusable="false"><path class="shackle" d="M8 11V7.5a4 4 0 0 1 8 0V11"/><rect x="5" y="11" width="14" height="9.5" rx="2"/></svg>';

function lockHtml(e, fid) {
  if (!e.canPin) return '';
  const tip = e.pinned ? 'Locked: always used, whatever its Power. Click to unlock'
    : 'Lock: always use this, whatever its Power, and keep other gear out of its slot';
  return `<button type="button" class="pin${e.pinned ? ' on' : ''}" data-pin="${esc(fid)}" data-copy="${esc(e.copy || '')}" aria-pressed="${!!e.pinned}" aria-label="Lock ${esc(e.name || 'item')}" data-tip="${esc(tip)}">${LOCK_ICON}</button>`;
}

function equipmentHtml(f) {
  const hasKit = !!f.hasAdventureKit;
  const hasChest = !!f.hasNormalChest;
  const items = f.equipment || [];
  const rows = items.length
    ? `<div class="equip-list">${items.map(e => {
        const count = e.count > 1 ? ` ×${e.count}` : '';
        const fid = e.formId != null ? String(e.formId) : '';
        return `<div class="equip-row${e.equipped && !e.inReserve ? ' worn' : ''}" data-item="${esc(fid)}">
      ${lockHtml(e, fid)}
      <span class="lbl">${esc(e.name || 'Unknown')}${count}</span>
      <span class="val" title="${e.inReserve ? 'Kept as a backup. They switch to it by distance in a fight, but missions don’t count it in their Power' : e.offHand ? 'Power from this piece. A weapon in the off hand counts for less' : e.equipped ? 'Power from this piece' : 'Power if equipped'}">${Math.round(e.value || 0)}${e.equipped ? '' : ' ' + (e.lockedBy ? slotLockedHtml(e) : changeHtml(e))}</span>
      <button type="button" class="recall" data-recall="${esc(fid)}" data-pinned="${e.pinned ? '1' : ''}" data-copy="${esc(e.copy || '')}" data-tip="Return to your inventory">Recall</button>
      <span class="meta">${gearKindHtml(e)}${wornPlainHtml(e, 'plain when worn')}${equippedTagHtml(e)}</span>
      ${effectsHtml(e)}
    </div>`;
      }).join('')}</div>`
    : `<p class="equip-empty">${hasKit ? 'Adventure kit is empty' : 'No gear on file'}</p>`;
  const applyBtn = hasChest
    ? `<button type="button" class="btn ghost apply-kit">Apply outfit</button>`
    : '';
  const footer = hasKit
    ? `<div class="equip-footer">
        <div class="equip-actions">
          <button type="button" class="btn send-kit">Send kit…</button>
          ${applyBtn}
          <button type="button" class="btn ghost keep-best" data-tip="Return gear they aren't using to you">Take unused</button>
        </div>
        <p class="equip-hint kit-hint">${kitHint(f)}</p>
      </div>`
    : `<div class="equip-footer"><p class="equip-hint">They need to be an NFF follower before you can kit them from the board.</p></div>`;
  return `<div class="equip-panel">
    <div class="equip-scroll">
      <div class="equip-head"><span class="title">Adventure kit</span><span class="val" title="Power from equipped gear only">Power ${powerPartsOf(f).gear}</span></div>
      ${f.outfitPending ? '<p class="equip-pending">They will change into new gear when you’re nearby.</p>' : ''}
      ${rows}
    </div>
    ${footer}
  </div>`;
}

function cardTabOf(formId) {
  return state.cardTab[formId] || 'general';
}

// Filter value for followers whose place is unknown.
const ROSTER_AWAY = '__away__';

// Everyone has some of each skill, so low ones are left out. Most have no resistance at all, and one
// enchanted piece often gives under 25%, so any that shows on the card counts.
function skillFilterMin(key) {
  return RESIST_KEYS.includes(key) ? 0.5 : 25;
}

function filteredRoster() {
  const ui = state.roster;
  const q = (ui.q || '').trim().toLowerCase();
  let list = (state.data?.roster || []).slice();
  if (q) list = list.filter(f => (f.name || '').toLowerCase().includes(q));
  if (ui.status) list = list.filter(f => f.status === ui.status);
  if (ui.location === ROSTER_AWAY) {
    list = list.filter(f => !(f.location || '').trim());
  } else if (ui.location) {
    list = list.filter(f => (f.location || '').trim() === ui.location);
  }
  if (ui.specialty) list = list.filter(f => f.specialty === ui.specialty);
  if (ui.skill) list = list.filter(f => skillOf(f, ui.skill) >= skillFilterMin(ui.skill));
  // Nearby / Active Party are visibility-only (applyRosterVisibility) so ticks don't rebuild cards.

  const sort = ui.sort || 'name';
  list.sort((a, b) => {
    if (sort === 'level') return (b.level || 0) - (a.level || 0) || (a.name || '').localeCompare(b.name || '');
    if (sort === 'power') return finalPowerOf(b) - finalPowerOf(a) || (a.name || '').localeCompare(b.name || '');
    if (sort === 'energy') return (b.energy ?? 100) - (a.energy ?? 100) || (a.name || '').localeCompare(b.name || '');
    if (sort === 'specialty') {
      const sa = familyOf(a, a.specialty);
      const sb = familyOf(b, b.specialty);
      return sb - sa || (a.name || '').localeCompare(b.name || '');
    }
    if (sort === 'skill' && ui.skill) {
      return skillOf(b, ui.skill) - skillOf(a, ui.skill) || (a.name || '').localeCompare(b.name || '');
    }
    return (a.name || '').localeCompare(b.name || '');
  });
  return list;
}

function vitalPct(part, peak) {
  const p = Number(peak) || 0;
  if (p <= 0) return 0;
  return Math.max(0, Math.min(100, (Number(part) || 0) / p * 100));
}

function vitalsHtml(f) {
  const h = Math.round(Number(f.health) || 0);
  const s = Math.round(Number(f.stamina) || 0);
  const m = Math.round(Number(f.magicka) || 0);
  const peak = Math.max(h, s, m);
  const rows = [
    ['health', 'Health', h],
    ['magicka', 'Magicka', m],
    ['stamina', 'Stamina', s],
  ];
  return `<div class="vitals">${rows.map(([cls, label, v]) => {
    return `<div class="vital ${cls}">
      <span class="k">${label}</span>
      <span class="v">${v}</span>
      <div class="bar"><span style="width:${vitalPct(v, peak)}%"></span></div>
    </div>`;
  }).join('')}</div>`;
}

// What a card shows. If this is unchanged the card is patched, not rebuilt. Status and location are
// left out because updateRosterCard patches them.
function rosterCardSig(f) {
  return JSON.stringify({
    formIdHex: f.formIdHex, portraitRev: f.portraitRev || 0, name: f.name, level: f.level,
    powerFamily: powerFamily(), power: powerHtml(f), powerParts: powerPartsOf(f), outfitPending: !!f.outfitPending, suits: f.suits,
    pillar: f.pillar, specialty: f.specialty,
    families: roundMap(f.families), skills: roundMap(f.skills),
    spells: f.spells || [], spellScoring: state.data?.spellScoring || null,
    equipment: (f.equipment || []).map(e => ({
      name: e.name, copy: e.copy || '', effects: e.effects || [], kind: e.kind, count: e.count, value: Math.round(e.value || 0),
      formId: e.formId || 0, equipped: !!e.equipped, inReserve: !!e.inReserve, offHand: !!e.offHand, pair: !!e.pair, wornPlain: !!e.wornPlain, slots: e.slots || '',
      type: e.type || '', suits: e.suits ?? null, change: e.change == null ? null : Math.round(e.change),
      pinned: !!e.pinned, canPin: !!e.canPin, lockedBy: e.lockedBy || '',
    })),
    hasAdventureKit: !!f.hasAdventureKit,
    hasNormalChest: !!f.hasNormalChest,
    health: Math.round(f.health || 0),
    stamina: Math.round(f.stamina || 0),
    magicka: Math.round(f.magicka || 0),
    tracked: !!f.tracked,
    filterSkill: state.roster.skill || '',
    focusSkill: f.focusSkill || '',
    levelProgress: Math.round((f.levelProgress || 0) * 10) / 10,
    levelProgressMax: f.levelProgressMax || 15,
    levelCapped: !!f.levelCapped,
  });
}

function rosterLevelMeterHtml(f) {
  const max = Math.max(1, Number(f.levelProgressMax) || 15);
  const into = Math.max(0, Number(f.levelProgress) || 0);
  if (f.levelCapped) {
    return `<div class="vital level cap" title="At player level">
      <span class="k">Level ${esc(String(f.level))}</span>
      <span class="v cap">At cap</span>
      <div class="bar"><span style="width:100%"></span></div>
    </div>`;
  }
  const pct = Math.max(0, Math.min(100, (into / max) * 100));
  const shown = Math.round(into * 10) / 10;
  return `<div class="vital level" title="Level XP ${shown} / ${max}">
    <span class="k">Level ${esc(String(f.level))}</span>
    <span class="v">${shown} / ${max}</span>
    <div class="bar"><span style="width:${pct}%"></span></div>
  </div>`;
}

// Rebound on every update, because the handlers hold the follower row they were given.
function bindRosterCard(el, f) {
  const disabled = !canStageFollower(f);
  el.onclick = disabled ? null : () => toggleMember(f.formId);
  el.onkeydown = disabled ? null : (e) => {
    if (e.target !== el) return;  // keys on a button inside belong to that button
    if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); toggleMember(f.formId); }
  };
  const shot = el.querySelector('.shot');
  if (shot) {
    shot.onclick = (e) => {
      const img = shot.querySelector('img');
      if (!img) return;
      e.stopPropagation();
      openDossierLightbox(f.formId, f.name);
    };
  }
  const capture = el.querySelector('.capture');
  if (capture) {
    capture.onclick = (e) => {
      e.stopPropagation();
      if (!f.canCapture) return;
      call('capturePortrait', String(f.formId));
    };
  }
  const track = el.querySelector('.track');
  if (track) {
    track.onclick = (e) => {
      e.stopPropagation();
      call('toggleTrack', String(f.formId));
    };
  }
  el.querySelectorAll('.card-tab').forEach(btn => {
    btn.onclick = (e) => {
      e.stopPropagation();
      const next = btn.dataset.ctab || 'general';
      state.cardTab[f.formId] = next;
      el.querySelectorAll('.card-tab').forEach(t => t.classList.toggle('on', t.dataset.ctab === next));
      el.querySelectorAll('.card-pane').forEach(p => p.classList.toggle('on', p.dataset.cpane === next));
      fillSpells(el, f);
    };
  });
  el.querySelectorAll('.skill-row .star[data-skill]').forEach(btn => {
    btn.onclick = (e) => {
      e.stopPropagation();
      const skill = btn.dataset.skill || '';
      const fid = Number(btn.dataset.fid || f.formId);
      const next = (f.focusSkill === skill) ? '' : skill;
      call('setFocusSkill', { formId: fid, skill: next });
    };
  });
  const sendKit = el.querySelector('.send-kit');
  if (sendKit) {
    sendKit.onclick = (e) => {
      e.stopPropagation();
      openKitModal(f);
    };
  }
  const applyKit = el.querySelector('.apply-kit');
  if (applyKit) {
    applyKit.onclick = (e) => {
      e.stopPropagation();
      call('refreshOutfit', { formId: f.formId });
    };
  }
  const keepBest = el.querySelector('.keep-best');
  if (keepBest) {
    keepBest.onclick = (e) => {
      e.stopPropagation();
      call('keepBestKit', { formId: f.formId });
    };
  }
  el.querySelectorAll('.recall[data-recall]').forEach(btn => {
    btn.onclick = (e) => {
      e.stopPropagation();
      const itemFormId = Number(btn.dataset.recall || 0);
      if (!itemFormId) return;
      call('recallKit', { formId: f.formId, itemFormId, copy: btn.dataset.copy || '', count: 1 });
    };
  });
  el.querySelectorAll('.pin[data-pin]').forEach(btn => {
    btn.onclick = (e) => {
      e.stopPropagation();
      const itemFormId = Number(btn.dataset.pin || 0);
      if (!itemFormId) return;
      call('pinKit', { formId: f.formId, itemFormId, copy: btn.dataset.copy || '', pin: !btn.classList.contains('on') });
    };
  });
}

// Parts of a card that scroll on their own; a rebuild puts them back where they were.
const CARD_SCROLLERS = ['[data-cpane="general"]', '[data-cpane="skills"]', '.spell-rows', '.equip-scroll'];

function fillRosterCard(el, f) {
  const disabled = !canStageFollower(f);
  const specialty = f.specialty || 'Combat';
  const tab = cardTabOf(f.formId);
  const focusSkill = state.roster.skill;
  const loc = (f.location || '').trim();
  el.className = 'card' + (state.members.includes(f.formId) ? ' selected' : '') + (disabled ? ' disabled' : '');
  el.dataset.fid = String(f.formId);
  el.tabIndex = disabled ? -1 : 0;
  el.title = stageTitle(f);
  const lock = el.contains(document.activeElement) ? document.activeElement.closest('.pin') : null;
  const scrolls = CARD_SCROLLERS.map(s => el.querySelector(s)?.scrollTop || 0);
  el.innerHTML = `
    <div class="body">
      <div class="head">
        <h3 class="name">${esc(f.name)}</h3>
        <div class="head-badges">
          <span class="spec"><img src="${familyIcon(specialty)}" alt=""/>${esc(specialty)}</span>
          ${statusBadge(f.status)}
        </div>
      </div>
      <div class="meta-line">
        <span>Lv <strong>${f.level}</strong></span>
        ${powerHtml(f)}
        <span data-location${loc ? '' : ' hidden'}>${esc(loc)}</span>
      </div>
      ${energyHtml()}
      <div class="card-tabs" role="tablist">
        <button type="button" class="card-tab${tab === 'general' ? ' on' : ''}" data-ctab="general">General</button>
        <button type="button" class="card-tab${tab === 'skills' ? ' on' : ''}" data-ctab="skills">${focusCapped(f) ? `<span class="cap-alert" title="${esc(CAP_TITLE)}" aria-label="Focus skill at training cap">⚠</span>` : ''}Skills</button>
        <button type="button" class="card-tab${tab === 'equipment' ? ' on' : ''}" data-ctab="equipment">Equipment</button>
      </div>
      <div class="card-pane${tab === 'general' ? ' on' : ''}" data-cpane="general">
        <div class="shot-col">
          <div class="shot">${shotImgHtml(f)}</div>
          <button type="button" class="btn capture" ${f.canCapture ? '' : 'disabled title="Must be in the same cell or worldspace (and loaded)"'}>Photograph</button>
          <button type="button" class="btn track${f.tracked ? ' on' : ''}" title="${f.tracked ? 'Stop showing on the map' : 'Show on the map'}">${f.tracked ? 'Tracking' : 'Track'}</button>
        </div>
        <div class="general-main">
          ${rosterLevelMeterHtml(f)}
          <div class="families">
            ${FAMILY_KEYS.map(k => {
              const on = specialty === k ? ' on' : '';
              return `<div class="fam${on}"><span class="k">${esc(k)}</span><span class="v">${Math.round(familyOf(f, k))}</span></div>`;
            }).join('')}
          </div>
          ${vitalsHtml(f)}
        </div>
      </div>
      <div class="card-pane${tab === 'skills' ? ' on' : ''}" data-cpane="skills">
        ${allSkillsHtml(f, focusSkill)}
      </div>
      <div class="card-pane${tab === 'equipment' ? ' on' : ''}" data-cpane="equipment">
        ${equipmentHtml(f)}
      </div>
    </div>`;
  el.dataset.sig = rosterCardSig(f);
  fillSpells(el, f);
  patchEnergy(el, f);
  patchKitLock(el, f);
  CARD_SCROLLERS.forEach((s, i) => { const box = scrolls[i] && el.querySelector(s); if (box) box.scrollTop = scrolls[i]; });
  bindRosterCard(el, f);
  // Toggling a lock rebuilds the card; keep keyboard focus on it.
  if (lock) {
    [...el.querySelectorAll('.pin')]
      .find(b => b.dataset.pin === lock.dataset.pin && b.dataset.copy === lock.dataset.copy)?.focus({ preventScroll: true });
  }
}

function updateRosterCard(el, f) {
  const disabled = !canStageFollower(f);
  el.classList.toggle('selected', state.members.includes(f.formId));
  el.classList.toggle('disabled', disabled);
  el.tabIndex = disabled ? -1 : 0;
  el.title = stageTitle(f);
  const sig = rosterCardSig(f);
  if (el.dataset.sig !== sig) {
    fillRosterCard(el, f);
    return;
  }
  // Soft live fields without rebuilding the portrait.
  patchEnergy(el, f);
  patchKitLock(el, f);
  const btn = el.querySelector('.capture');
  if (btn) {
    btn.disabled = !f.canCapture;
    if (f.canCapture) btn.removeAttribute('title');
    else btn.title = 'Must be in the same cell or worldspace (and loaded)';
  }
  const trackBtn = el.querySelector('.track');
  if (trackBtn) {
    trackBtn.classList.toggle('on', !!f.tracked);
    trackBtn.textContent = f.tracked ? 'Tracking' : 'Track';
    trackBtn.title = f.tracked ? 'Stop showing on the map' : 'Show on the map';
  }
  const badge = el.querySelector('.badge');
  if (badge) {
    const key = (f.status || '').toLowerCase().replace(/\s/g, '');
    badge.className = 'badge ' + key;
    badge.textContent = f.status || '';
  }
  patchLocation(el, f.location);
  bindRosterCard(el, f);
}

function rosterLocationChoices() {
  const places = new Set();
  let hasAway = false;
  for (const f of state.data?.roster || []) {
    const loc = (f.location || '').trim();
    if (loc) places.add(loc);
    else hasAway = true;
  }
  return {
    places: Array.from(places).sort((a, b) => a.localeCompare(b)),
    hasAway,
  };
}

// Options follow where followers are now. Rebuilt only on change, and the player's pick is kept if it still exists.
function syncRosterLocationSelect() {
  const sel = document.getElementById('rosterLocation');
  if (!sel) return;
  const prev = state.roster.location || sel.value || '';
  const { places, hasAway } = rosterLocationChoices();
  const next = [{ value: '', label: 'All' }];
  if (hasAway) next.push({ value: ROSTER_AWAY, label: 'Away' });
  places.forEach(p => next.push({ value: p, label: p }));

  const same = sel.options.length === next.length &&
    Array.from(sel.options).every((o, i) => o.value === next[i].value && o.textContent === next[i].label);
  if (!same) {
    sel.innerHTML = '';
    next.forEach(({ value, label }) => {
      const opt = document.createElement('option');
      opt.value = value;
      opt.textContent = label;
      sel.appendChild(opt);
    });
    rebuildSelectCombo(sel);
  }

  const valid = next.some(o => o.value === prev);
  const keep = valid ? prev : '';
  if (sel.value !== keep) sel.value = keep;
  state.roster.location = keep;
  const combo = sel.closest('.combo');
  if (combo) refreshComboLabel(combo, sel);
}

function renderRoster() {
  const root = document.getElementById('roster');
  const count = document.getElementById('rosterCount');
  const all = state.data?.roster || [];
  syncRosterLocationSelect();
  const ui = state.roster;
  const orderKey = JSON.stringify([ui.q, ui.status, ui.location, ui.specialty, ui.skill, ui.sort]);
  const list = holdOrder('roster', orderKey, filteredRoster(), f => f.formId);
  syncFilterClears('rosterToolbar');

  if (count) {
    count.textContent = all.length
      ? `${list.length} of ${all.length} shown · click to stage · right-click sets guild master`
      : '';
  }

  if (!all.length) {
    root.innerHTML = '<div class="loading">No followers</div>';
    return;
  }
  if (!list.length) {
    root.innerHTML = '<div class="loading">No followers match these filters</div>';
    return;
  }

  let grid = root.querySelector('.roster-grid');
  if (!grid) {
    root.innerHTML = '';
    grid = document.createElement('div');
    grid.className = 'roster-grid';
    root.appendChild(grid);
  }
  reconcileKeyed(grid, list, f => f.formId,
    f => { const el = document.createElement('article'); fillRosterCard(el, f); return el; },
    updateRosterCard);
  applyRosterVisibility();
}

function syncRosterToggle(id, on) {
  const tog = document.getElementById(id);
  if (!tog) return;
  tog.classList.toggle('on', !!on);
  tog.setAttribute('aria-checked', on ? 'true' : 'false');
}

function setRosterNearby(on) {
  state.roster.nearby = !!on;
  syncRosterToggle('rosterNearby', state.roster.nearby);
  syncFilterClears('rosterToolbar');
  applyRosterVisibility();
}

function setRosterParty(on) {
  state.roster.party = !!on;
  syncRosterToggle('rosterParty', state.roster.party);
  syncFilterClears('rosterToolbar');
  applyRosterVisibility();
}
