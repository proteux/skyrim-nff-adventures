// Mission pieces shared by offers, bays, reports and staging: icons, rarity, rewards, demands, cost.

function zoneAsset(zone) {
  for (const [re, file] of ZONE_MAP) if (re.test(zone || '')) return ASSET + file;
  return ASSET + 'zone-whiterun.jpg';
}
function familyIcon(fam) { return ASSET + (FAMILY_ICON[fam] || 'icon-combat.jpg'); }

// R&R trips have their own pictures; until one exists, the zone or a stock icon stands in.
function imgHtml(src, fallback, cls = '') {
  return `<img${cls ? ` class="${cls}"` : ''} src="${src}" alt=""${src === fallback ? '' : ` onerror="this.onerror=null;this.src='${fallback}'"`}/>`;
}
function missionArt(o) { return o.restId ? `${ASSET}rest-${o.restId}.jpg` : zoneAsset(o.zone); }
function missionArtHtml(o) { return imgHtml(missionArt(o), zoneAsset(o.zone), o.restId ? 'trip-art' : ''); }
function missionKind(o) { return o.restId ? 'R&R' : (o.family || 'Combat'); }
function kindClass(o) { return 'family-' + (o.restId ? 'Rest' : (o.family || 'Combat')); }
function kindIconHtml(o) { return imgHtml(familyIcon(missionKind(o)), familyIcon(o.restId ? 'Social' : missionKind(o))); }

// Titles arrive as "name - zone" in one string; cards show the two separately.
function offerTitleParts(o) {
  const raw = o.title || '';
  // Prefer ASCII " - " (Skyrim font-safe); still accept legacy em-dash titles from older saves.
  let sep = ' - ';
  let split = raw.indexOf(sep);
  if (split < 0) {
    sep = ' — ';
    split = raw.indexOf(sep);
  }
  if (split > 0) {
    return { stem: raw.slice(0, split), zone: raw.slice(split + sep.length) || o.zone || '' };
  }
  return { stem: raw, zone: o.zone || '' };
}

// Travel is only known once a team is staged, so the selected offer can show a longer time than the rest.
function offerEffortLabel(o) {
  const selected = state.offerId === o.id;
  const p = state.preview;
  if (selected && p && !p.error && state.members.length > 0 && p.durationHours != null) {
    return formatHours(p.durationHours);
  }
  const work = o.workHours != null ? o.workHours : o.durationHours || 0;
  return formatHours(work);
}

// Long by the standard of unscaled hours: durationScale (scoring.json) stretches every mission.
function longMissionHours() {
  const scale = Number(state.data?.durationScale);
  return 18 * (scale > 0 ? scale : 1);
}
function offerDurationLong(o) {
  const work = o.workHours != null ? o.workHours : o.durationHours || 0;
  return work >= longMissionHours();
}

function stars(n) {
  const v = Math.max(0, Math.min(5, Math.round(n || 0)));
  return '★'.repeat(v) + '☆'.repeat(5 - v);
}

function starCell(n, title) {
  const v = Math.max(0, Math.min(5, Math.round(n || 0)));
  return `<span class="shape-s" title="${esc(title)}"><span class="num">${v}/5</span>${stars(v)}</span>`;
}

const RARITY_NAMES = ['', 'common', 'uncommon', 'rare', 'epic', 'legendary'];
const RARITY_LABELS = ['', 'Common', 'Uncommon', 'Rare', 'Epic', 'Legendary'];

function rarityRank(n) {
  return Math.max(1, Math.min(5, Math.round(n || 1)));
}
function rarityClass(n) { return 'rarity-' + RARITY_NAMES[rarityRank(n)]; }
function rarityLabel(n) { return RARITY_LABELS[rarityRank(n)]; }
// Loot multiplier from scoring.json, e.g. "2.5× loot".
function rarityLoot(n) {
  const x = state.data?.rarityAmount?.[rarityRank(n) - 1];
  return x == null ? 'loot' : `${Number(x.toFixed(2))}× loot`;
}
function rarityHint(n) {
  return `${rarityLabel(n)}: ${rarityLoot(n)}. Rarer contracts also drop better gear, more relics and more training, and cost more to send.`;
}

function svgGlyph(paths) {
  return `<svg viewBox="0 0 24 24" aria-hidden="true" focusable="false">${paths}</svg>`;
}

// Our own drawings of the symbols on Skyrim's spell tomes: burning hand, Oblivion mark, phoenix,
// half-bare tree, three rings. Filled, unlike ICON_PATHS, so they read at text size.
const SCHOOL_GLYPHS = {
  Destruction: '<path fill-rule="evenodd" d="M4.200 4.500C6 6.500 6.600 8 6.700 10.500V5.500C6.700 4 7.600 3.300 7.600 1.800c1.700 1.700 2.200 3.200 2.100 5V11h1V4.500c0-1.500.8-2.200.9-3.700 1.800 1.700 2.200 3.200 2.100 5V11h1V6.500c0-1.300.6-2 .6-3.400 1.800 1.800 2.200 3.500 1.900 5.500l-.3 3.200c1.300-.5 1.700-1.400 1.600-2.700 1.500 2.100 1.200 4.200-.1 5.800.9-.1 1.700-.7 2.400-1.900.4 4.500-1.900 10-8.700 10-4.900 0-7.400-2.700-7.400-7.500V10C4.700 8 4.600 6.300 4.200 4.500zM11.500 13a3.700 3.700 0 1 0 0 7.400 3.700 3.700 0 1 0 0-7.400zM11.500 14.800a1.900 1.900 0 1 1 0 3.800 1.900 1.900 0 1 1 0-3.800z"/>',
  Conjuration: '<path d="M4 1.500h16l-1.800 2.300c2.900 6 1.900 13.700-4.200 19.200l-1.500-1.300c3.900-5.400 4.300-12.200 1.300-16.700l-4.600-.2c-1.700 5.300-1.200 11 1.900 15.700l-1.400 1.300C4.400 17.300 3.400 9.900 5.800 3.800z"/><circle cx="12" cy="12" r="2.700"/>',
  Restoration: '<path d="M12.200 2c1.700-.2 2.900.8 2.600 2.300l-1.100 2.200c3.300 1 6.400.2 9.500-1.700-.2 3.300-1.500 5.100-3.400 5.900 0 1.100-1.300 2.100-2.800 2.200-.2 1.100-1.500 1.800-3 1.700l-.5 1.500c1.300 2.100.6 4.200-1.700 6.900.3-2.500 0-3.700-1.100-5l-.7-3.400c-1.500.1-2.800-.6-3-1.700-1.500-.1-2.800-1.100-2.800-2.200C2.300 9.900 1 8.100.8 4.800c3.100 1.900 6.200 2.700 9.500 1.700.9-.8.4-1.500-1-1.500.4-1.800 1.500-2.800 2.900-3z"/>',
  Alteration: '<path d="M10.800 8h3.400v9l2.300 5.500h-8l2.300-5.500z"/><circle cx="14.800" cy="5.600" r="4.200"/><circle cx="19.300" cy="6.600" r="3.500"/><circle cx="17" cy="9.500" r="3"/><path fill="none" stroke="currentColor" stroke-width="1.700" stroke-linecap="round" d="M11.500 11.500C7 11.500 4 9 1.800 4M6.600 9.800C5.800 7.500 5.600 5.500 5.400 3M9.700 10.800C9.200 8 9 6 8.800 3.500"/>',
  Illusion: '<g fill="none" stroke="currentColor" stroke-width="3"><circle cx="12" cy="6.800" r="4"/><circle cx="6.800" cy="16" r="4"/><circle cx="17.200" cy="16" r="4"/></g>',
};
function schoolGlyphHtml(school) {
  return `<span class="school-ico">${svgGlyph(SCHOOL_GLYPHS[school] || '')}</span>`;
}

const ICON_PATHS = {
  Any: '<rect x="4.5" y="4.5" width="6" height="6" rx="1.2"/><rect x="13.5" y="4.5" width="6" height="6" rx="1.2"/><rect x="4.5" y="13.5" width="6" height="6" rx="1.2"/><rect x="13.5" y="13.5" width="6" height="6" rx="1.2"/>',
  Clock: '<circle cx="12" cy="12" r="8"/><path d="M12 8v4l3 2"/>',
  Gold: '<circle cx="12" cy="12" r="7"/><path d="M12 8v8M9.5 10.5c.6-1 1.5-1.5 2.5-1.5s2 .6 2 1.6c0 2.4-4.5 1.2-4.5 3.6 0 1 .9 1.8 2.5 1.8s1.9-.5 2.4-1.3"/>',
  Gear: '<path d="M14.5 4.5 16 7l2.8.4-2 2.2.5 2.8L14.5 14l-2.8 1.2-.5-2.8-2-2.2L12 7z"/><circle cx="9" cy="15" r="4"/><path d="M9 13v4M7 15h4"/>',
  Collectables: '<path d="M12 3 14.5 9.5 21 10.2 16 14.8 17.5 21 12 17.8 6.5 21 8 14.8 3 10.2 9.5 9.5z"/>',
  Smithing: '<path d="M14 4 20 10M4 20l7-7"/><path d="M15.5 5.5 18.5 8.5"/><path d="M8 16l-3 5h5z"/>',
  Alchemy: '<path d="M9 3h6"/><path d="M10 3v5L6 18a3 3 0 0 0 2.7 4h6.6A3 3 0 0 0 18 18L14 8V3"/><path d="M8 14h8"/>',
  Arcane: '<circle cx="12" cy="12" r="3"/><path d="M12 3v3M12 18v3M3 12h3M18 12h3M6 6l2 2M16 16l2 2M18 6l-2 2M8 16l-2 2"/>',
  Crafting: '<path d="M14 4 20 10M4 20l7-7"/><path d="M15.5 5.5 18.5 8.5"/><path d="M8 16l-3 5h5z"/>',
  Recipe: '<path d="M6 3h10l3 3v15H6z"/><path d="M9 9h7M9 13h7M9 17h4"/>',
  Training: '<path d="M12 3v4M12 17v4M3 12h4M17 12h4"/><circle cx="12" cy="12" r="4"/><path d="m8.5 8.5 1.5 1.5M14 14l1.5 1.5M15.5 8.5 14 10M10 14 8.5 15.5"/>',
  Experience: '<path d="M12 3v4M12 17v4M3 12h4M17 12h4"/><circle cx="12" cy="12" r="4"/><path d="m8.5 8.5 1.5 1.5M14 14l1.5 1.5M15.5 8.5 14 10M10 14 8.5 15.5"/>',
  'One-handed': '<path d="M8 20 11 5h2l3 15"/><path d="M9 9h6M10 13h4"/>',
  'Two-handed': '<path d="M6 20 10 4h4l4 16"/><path d="M8 10h8M9 14h6"/>',
  Archery: '<path d="M5 12h12"/><path d="M14 7l5 5-5 5"/><path d="M5 7c3 2 3 8 0 10"/>',
  Block: '<path d="M12 3 19 6v6c0 4.5-3 7.5-7 9-4-1.5-7-4.5-7-9V6z"/>',
  'Heavy Armor': '<path d="M8 5 12 3l4 2 2 4v5l-6 5-6-5V9z"/><path d="M12 8v9"/>',
  'Light Armor': '<path d="M9 5 12 3l3 2 1.5 3.5v4.5L12 18 7.5 13V8.5z"/>',
  Sneak: '<path d="M9 11a3 3 0 1 0 0.01 0z"/><path d="M5 19c1-3 3-4.5 4-4.5s2.2 1 3.5 2.5"/><path d="M14 8h5l-1.5 3H14z"/>',
  Lockpicking: '<path d="M8 11V8a4 4 0 0 1 8 0v3"/><rect x="7" y="11" width="10" height="9" rx="1.5"/><path d="M12 14v3"/>',
  Pickpocket: '<path d="M8 10h8l-1 10H9z"/><path d="M10 10V8a2 2 0 0 1 4 0v2"/><path d="M4 12h4M16 14h4"/>',
  Speech: '<path d="M5 6h10a2 2 0 0 1 2 2v5a2 2 0 0 1-2 2H10l-4 3v-3H5a2 2 0 0 1-2-2V8a2 2 0 0 1 2-2z"/>',
  Destruction: '<path d="M12 3c2 3 5 4 5 8a5 5 0 0 1-10 0c0-4 3-5 5-8z"/><path d="M10 16c0 2 1 3 2 4 1-1 2-2 2-4"/>',
  Conjuration: '<circle cx="12" cy="12" r="3"/><path d="M12 3v3M12 18v3M3 12h3M18 12h3M6 6l2 2M16 16l2 2M18 6l-2 2M8 16l-2 2"/>',
  Alteration: '<path d="M12 4 19 12l-7 8-7-8z"/><path d="M12 8v8"/>',
  Restoration: '<path d="M12 4v16M4 12h16"/><circle cx="12" cy="12" r="8"/>',
  Enchanting: '<path d="M12 3 14 9l6 .5-4.5 4 1.5 6L12 16l-5 3.5 1.5-6L4 9.5 10 9z"/>',
  Illusion: '<path d="M3 12s3.5-6 9-6 9 6 9 6-3.5 6-9 6-9-6-9-6z"/><circle cx="12" cy="12" r="2.5"/>',
  Smithing: '<path d="M4 16h10l2-3H6z"/><path d="M14 8 20 5l1 2-5 4z"/><path d="M7 16v4h5"/>',
  Alchemy: '<path d="M9 3h6"/><path d="M10 3v5L6 18a3 3 0 0 0 2.7 4h6.6A3 3 0 0 0 18 18L14 8V3"/><path d="M8 14h8"/>',
  'Fire Resist': '<path d="M12 3c2 3 5 4 5 8a5 5 0 1 1-10 0c0-4 3-5 5-8z"/>',
  'Frost Resist': '<path d="M12 3v18M5 7l14 10M19 7 5 17M7 5l10 14M17 5 7 19"/>',
  'Magic Resist': '<path d="M12 3 15 9h6l-5 4 2 6-6-4-6 4 2-6-5-4h6z"/>',
  'Poison Resist': '<path d="M12 3c3 4 6 6 6 10a6 6 0 0 1-12 0c0-4 3-6 6-10z"/><path d="M10 14h4"/>',
  default: '<circle cx="12" cy="12" r="7"/><path d="M12 8v5M12 16.5v.5"/>',
};

function iconSvg(key) {
  const paths = ICON_PATHS[key] || ICON_PATHS.default;
  return svgGlyph(paths);
}

function rewardDisplayName(type) {
  if (type === 'Training' || type === 'Experience') return 'Training';
  return type || '';
}

function rewardHint(type) {
  if (type === 'Training' || type === 'Experience') {
    return 'Follower skill gains on success (Order Adventure XP always grants)';
  }
  if (type === 'Gold') return 'Larger gold packet in the haul';
  if (type === 'Gear') return 'Weapons and armor budget; rare Critical Success relics';
  if (type === 'Collectables') return 'Museum finds, gems, jewelry, and rare curios';
  if (type === 'Smithing') return 'Ores, ingots, hides, and smithing materials from your load order';
  if (type === 'Alchemy') {
    return 'Alchemy ingredients from your load order'
      + (state.data?.recipesMissing ? ', plus a new recipe for an R&R cure' : '');
  }
  if (type === 'Arcane') return 'Soul gems and arcane materials from your load order';
  if (type === 'Crafting') return 'Ores, ingots, and smithing materials';
  return '';
}

function rewardSlotHtml(type, role) {
  if (!type) return '';
  const name = rewardDisplayName(type);
  const hint = rewardHint(type);
  return `<div class="reward ${role}" title="${esc(hint)}">
      <span class="ico">${iconSvg(name)}</span>
      <span class="txt">
        <span class="role">${role === 'primary' ? 'Primary' : 'Secondary'}</span>
        <span class="name">${esc(name)}</span>
      </span>
    </div>`;
}

// Rough haul value, so contracts can be compared before committing.
function estHaulChip(o) {
  const gold = o.estHaulGold;
  if (gold == null) return '';
  const gear = o.hasGearReward ? ' + gear' : '';
  const types = o.rewardTypes || [];
  const extras = [];
  if (types.includes('Collectables')) extras.push('curios');
  if (types.includes('Smithing') || types.includes('Crafting')) extras.push('smithing');
  if (types.includes('Alchemy')) extras.push('alchemy');
  if (types.includes('Arcane')) extras.push('arcane');
  const extra = extras.length ? ` + ${extras.join('/')}` : gear;
  let title = `Gold packet on success: ${gold}g${gear ? '; gear on top' : ''}`;
  if (o.hasGearReward && o.relicChance > 0) {
    title += ` · ~${Math.round(o.relicChance * 100)}% relic chance`;
  }
  return `<span class="chip" title="${esc(title)}">${gold}g${extra}</span>`;
}

function rewardsHtml(o) {
  const types = o.rewardTypes || [];
  const primary = types[0] || '';
  const secondary = types[1] || '';
  if (!primary && !secondary) return '';
  return `<div class="rewards">${rewardSlotHtml(primary, 'primary')}${rewardSlotHtml(secondary, 'secondary')}</div>`;
}

function offerCost(o) {
  return o.estGold ?? o.baseGold ?? 0;
}

function canAffordCost(cost) {
  return playerGold() >= Number(cost || 0);
}

function canAffordOffer(o) {
  return canAffordCost(offerCost(o));
}

function costEffortHtml(o) {
  const cost = offerCost(o);
  const broke = !canAffordOffer(o);
  return `<div class="rewards">
    <div class="reward cost${broke ? ' unaffordable' : ''}" title="${broke ? 'Not enough gold' : 'Dispatch cost'}">
      <span class="ico">${iconSvg('Gold')}</span>
      <span class="txt">
        <span class="role">Cost</span>
        <span class="name">${esc(String(cost))}g</span>
      </span>
    </div>
    <div class="reward effort" title="${o.restId ? 'Door to door, travel included' : 'Time on site (travel added when a team is staged)'}">
      <span class="ico">${iconSvg('Clock')}</span>
      <span class="txt">
        <span class="role">${o.restId ? 'Away for' : 'Effort'}</span>
        <span class="name">${esc(offerEffortLabel(o))}</span>
      </span>
    </div>
  </div>`;
}

// Skills sum across the staged party; resists need one member (same as C++ DemandMet).
function teamMeetsDemand(demand) {
  const key = skillKeyFromLabel(demand.label);
  if (!key) return false;
  const min = Number(demand.minimum) || 0;
  const members = stagedRosterMembers();
  if (RESIST_KEYS.includes(key)) {
    return members.some(f => skillOf(f, key) >= min);
  }
  let sum = 0;
  for (const f of members) sum += skillOf(f, key);
  return sum >= min;
}

// Color threats from the staged team on every contract. Prefer the live preview for
// the selected offer when it is back; otherwise score from roster skills.
function demPreviewForOffer(o) {
  if (!o || !state.members.length) return null;
  if (state.offerId === o.id && state.preview && !state.preview.error && Array.isArray(state.preview.demands)) {
    return state.preview.demands;
  }
  return (o.demands || []).map(d => ({
    label: d.label,
    minimum: d.minimum,
    met: teamMeetsDemand(d),
  }));
}

// Recolor in place: the staged team changes often and a rebuild would flash the art.
function applyThreatClasses(el, demPreview) {
  if (!el) return;
  el.querySelectorAll('.threats .threat').forEach((node, i) => {
    if (!demPreview) {
      node.classList.remove('met', 'unmet');
      return;
    }
    const met = !!(demPreview[i] && demPreview[i].met);
    node.classList.toggle('met', met);
    node.classList.toggle('unmet', !met);
  });
}

function threatsHtml(demands, demPreview) {
  const list = demands || [];
  if (!list.length) {
    return `<div class="threats empty"><div class="threats-label">Threats</div><div class="threats-list"><span class="threat">No skill gates</span></div></div>`;
  }
  const items = list.map((d, i) => {
    let cls = 'threat';
    if (demPreview && demPreview[i]) cls += demPreview[i].met ? ' met' : ' unmet';
    return `<span class="${cls}">
        <span class="ico">${iconSvg(d.label)}</span>
        <span>${esc(d.label)}</span>
        <span class="val">≥ ${d.minimum}</span>
      </span>`;
  }).join('');
  return `<div class="threats"><div class="threats-label">Threats</div><div class="threats-list">${items}</div></div>`;
}

function restPerksHtml(o) {
  const n = Number(o?.boonMissions) || 0;
  const boon = Number(o?.boon) > 0
    ? `<span>Each brings their team ${n === 1 ? '1 mission' : `${n} missions`} at ${Math.round(o.boon)}% less energy</span>` : '';
  return `<div class="rest-perks"><span>Full energy for up to 3, even on leave</span>${boon}<span>Brings them closer together</span><span>Cures one trait each, with the right food or drink</span></div>`;
}

function contractShapeHtml(o) {
  if (o.restId) return `<p class="joke">${esc(o.joke || '')}</p>`;
  return `<div class="shape">
      <div class="shape-row">
        <span class="shape-l">Difficulty</span>
        ${starCell(o.difficulty, 'Raises requirement, duration, and Adventure XP')}
      </div>
      <div class="shape-row">
        <span class="shape-l">Rarity</span>
        ${starCell(o.rarity, rarityHint(o.rarity))}
      </div>
      ${rewardsHtml(o)}
    </div>`;
}

// Staging panel version of the demands: clicking one filters the roster to followers with that skill.
function demandChipsHtml(demands, requirement) {
  const extra = Math.round(unmetPowerCost(requirement));
  const chips = (demands || []).map(d => {
    const key = skillKeyFromLabel(d.label);
    const met = d.met === true ? ' met' : (d.met === false ? ' unmet' : '');
    const tips = [];
    if (d.met !== true && extra > 0) {
      tips.push(d.met === false ? `Not met: the mission needs ${extra} more Power` : `If not met, the mission needs ${extra} more Power`);
    }
    if (key) tips.push(`Click to filter roster by ${d.label}`);
    const title = tips.length ? ` title="${esc(tips.join('\n'))}"` : '';
    const attrs = key ? ` data-skill="${esc(key)}" role="button" tabindex="0"` : '';
    return `<span class="demand${met}"${attrs}${title}>${esc(d.label)} ≥ ${d.minimum}</span>`;
  }).join('');
  return chips && `<div class="demands">${chips}</div>`;
}
