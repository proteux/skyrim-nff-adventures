// Board state, lookup tables, and questions asked of the state.

const ASSET = '../../assets/';

// Everything the page remembers. data is the last snapshot from the engine; the rest is UI-only.
const state = {
  data: null, offerId: null, editMissionId: null, members: [], preview: null, tab: 'board', activeId: null, coachedTab: null,
  chancePct: null,
  roster: { q: '', status: '', location: '', specialty: '', skill: '', sort: 'name', party: false, nearby: false },
  board: { q: '', family: '', zone: '', tier: '', reward: '', sort: 'tier' }, // reward '' = any loot
  reports: { q: '', outcome: '' },
  order: {}, // list name -> { key, ids }, see holdOrder
  cardTab: {}, // formId -> general|skills|equipment
  hist: { sub: 'prefs', eventFilter: 'all', eventQ: '', traitQ: '', relQ: '', mutQ: '', statView: 'order', statQ: '' },
  config: { mutQ: '' },
  // Booth poses. mods is the scan (null until it arrives); rows is what the table shows, in order.
  poses: { asked: false, loaded: false, builtins: [], list: [], mods: null, q: '', source: '', hideScenes: false, hideShield: false, rows: [] },
  kitModal: { formId: 0, name: '', gear: [], q: '', tab: 'Armor' },
  kitShowFavorites: false, // kept while the page lives, across followers
  supplyModal: { memberFormId: 0, name: '', items: [], q: '' },
};

const HIST_SUB_LABEL = {
  prefs: 'help',
  events: 'event log',
  traits: 'traits',
  relationships: 'relationships',
  stats: 'recorded stats',
  debug: 'debug tools',
};

const SKILL_LABEL = {
  OneHanded: 'One-handed', TwoHanded: 'Two-handed', Archery: 'Archery', Block: 'Block',
  HeavyArmor: 'Heavy Armor', LightArmor: 'Light Armor', Sneak: 'Sneak', Pickpocket: 'Pickpocket',
  Lockpicking: 'Lockpicking', Destruction: 'Destruction', Conjuration: 'Conjuration',
  Alteration: 'Alteration', Illusion: 'Illusion', Restoration: 'Restoration',
  Smithing: 'Smithing', Alchemy: 'Alchemy', Enchanting: 'Enchanting', Speech: 'Speech',
  DamageResist: 'Damage Resist', ResistDisease: 'Disease Resist',
  PoisonResist: 'Poison Resist', ResistFire: 'Fire Resist', ResistShock: 'Shock Resist',
  ResistFrost: 'Frost Resist', ResistMagic: 'Magic Resist',
};
const SKILL_KEY_BY_LABEL = Object.fromEntries(
  Object.entries(SKILL_LABEL).map(([k, v]) => [v, k])
);
const FAMILY_KEYS = ['Combat', 'Stealth', 'Arcane', 'Excavation'];
const FAMILY_SKILLS = {
  Combat: ['OneHanded', 'TwoHanded', 'Archery', 'Block', 'HeavyArmor', 'LightArmor'],
  Stealth: ['Sneak', 'Pickpocket', 'Lockpicking'],
  Arcane: ['Destruction', 'Conjuration', 'Restoration', 'Alteration', 'Illusion'],
  Excavation: ['Smithing', 'Alchemy', 'Enchanting', 'Speech'],
};
const FOCUSABLE_SKILLS = new Set(Object.values(FAMILY_SKILLS).flat());
// Full Skyrim resist set (Damage = armor rating; Shock = ElectricResist).
const RESIST_KEYS = [
  'DamageResist', 'ResistDisease', 'PoisonResist', 'ResistFire',
  'ResistShock', 'ResistFrost', 'ResistMagic',
];

// Engine ApplyFirstMission: the Order's first contract is cut down.
const FIRST_MISSION_HINT = 'First mission: half the Power needed, and back in an hour';

// Keys are Engine tutorialStep after the prior objective is done:
// 20 = board open, still need to start; 30 = need to claim.
const COACH = {
  20: 'Pick a mission, choose 1–3 available followers, then Start.',
  30: 'When they return, talk to the guild master — take what you want from the haul chest (or sell the rest).',
};

// Zone names vary by contract, so match loosely. Holds without their own art borrow a similar one.
const ZONE_MAP = [
  [/whiterun/i, 'zone-whiterun.jpg'],
  [/riften/i, 'zone-riften.jpg'],
  [/solitude|haafingar/i, 'zone-solitude.jpg'],
  [/reach|markarth/i, 'zone-reach.jpg'],
  [/winterhold/i, 'zone-winterhold.jpg'],
  [/pale|dawnstar/i, 'zone-pale.jpg'],
  [/eastmarch/i, 'zone-whiterun.jpg'],
  [/falkreath/i, 'zone-reach.jpg'],
  [/blackreach/i, 'zone-winterhold.jpg'],
];

const FAMILY_ICON = {
  Combat: 'icon-combat.jpg',
  Stealth: 'icon-stealth.jpg',
  Arcane: 'icon-arcane.jpg',
  Excavation: 'icon-dig.jpg',
  Dig: 'icon-dig.jpg',
  Social: 'icon-social.jpg',
  'R&R': 'icon-rest.jpg',
};

// Loot pills over the board, in order. Names match rewardTypes from the engine.
const LOOT_TYPES = ['Gold', 'Gear', 'Collectables', 'Smithing', 'Alchemy', 'Arcane', 'Training'];

function activeRunning() { return (state.data?.active || []).filter(m => !m.completed); }
function pendingClaims() { return (state.data?.active || []).filter(m => m.completed && m.success && !m.claimed); }
function injured() { return (state.data?.roster || []).filter(f => f.status === 'Injured'); }
// On leave, wherever they are: also in the party, if the player hired them meanwhile.
function onLeave() { return (state.data?.roster || []).filter(f => Number(f.leaveHours) > 0); }
function gmName() {
  return state.data?.guildMasterName || 'Sera Halden';
}
function editingPending() {
  if (!state.editMissionId) return null;
  return (state.data?.active || []).find(m => m.id === state.editMissionId && m.pending) || null;
}

// Editing a pending mission reuses the staging panel, which expects an offer.
function offerFromPending(m) {
  if (!m) return null;
  const cost = m.baseGold || 0;
  return {
    id: m.offerId || m.id,
    title: m.title,
    zone: m.zone || '',
    family: m.family || 'Combat',
    tier: m.tier,
    durationHours: m.workHours != null ? m.workHours : m.durationHours,
    workHours: m.workHours != null ? m.workHours : m.durationHours,
    requirement: m.requirement,
    baseGold: cost,
    estGold: cost,
    goldSpent: m.goldSpent || 0,
    difficulty: m.difficulty,
    rarity: m.rarity,
    rewardTypes: m.rewardTypes || [],
    demands: m.demands || [],
    restId: m.restId, place: m.place, joke: m.joke,
  };
}

function selectedOffer() {
  const pending = editingPending();
  if (pending) return offerFromPending(pending);
  return (state.data?.offers || []).find(o => o.id === state.offerId);
}

// While editing a pending mission, its own members stay pickable even though they are not Available.
function canStageFollower(f) {
  if (!f) return false;
  if (f.status === 'Available') return true;
  // An R&R trip also takes people who are on leave.
  if (f.status === 'Vacation' && selectedOffer()?.restId) return true;
  if (!state.editMissionId) return false;
  if (state.members.includes(f.formId)) return true;
  const m = editingPending();
  return !!(m && (m.members || []).includes(f.formId));
}

function playerGold() {
  return Number(state.data?.playerGold ?? 0);
}

function stagedRosterMembers() {
  const roster = state.data?.roster || [];
  return state.members
    .map(id => roster.find(f => f.formId === id))
    .filter(Boolean);
}
