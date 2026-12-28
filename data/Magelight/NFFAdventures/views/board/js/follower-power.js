// Follower skill and Power lookups, and the Power tooltip.

function skillOf(f, key) {
  const v = f.skills && f.skills[key];
  return typeof v === 'number' ? v : 0;
}

function familyOf(f, key) {
  const v = f.families && f.families[key];
  return typeof v === 'number' ? v : 0;
}

// Power depends on the mission type: follow the selected contract, else show Combat.
function powerFamily() {
  return selectedOffer()?.family || 'Combat';
}

function powerOf(f) {
  return Math.round(Number(f.powerByFamily?.[powerFamily()]) || 0);
}

// Rounded parts that always add up to powerOf(f); skills absorb the rounding.
function powerPartsOf(f) {
  const p = f.powerParts || {};
  const level = Math.round(p.level || 0), gear = Math.round(p.gear || 0), spells = Math.round(p.spells?.[powerFamily()] || 0);
  return { level, gear, spells, skills: powerOf(f) - level - gear - spells };
}

// Why a trait changes Power on this contract. Keys are MutId names plus Withdrawal and Untold.
const TRAIT_REASON = {
  Withdrawal: 'Withdrawal', Untold: 'Something they haven\'t told you about',
  ScarFace: 'Facial scar', ScarBurn: 'Burn scar', ScarClaw: 'Claw scars',
  BodyMuscle: 'Muscular build', BodyGaunt: 'Gaunt', BodyHeavy: 'Heavy build', Limp: 'Limp',
  MissingEye: 'Missing eye', FalmerScarred: 'Falmer scars', Insomnia: 'Insomnia on a night job',
  BloodThirst: 'Bloodthirst', PhobiaCaves: 'Fear of caves', PhobiaFire: 'Fear of fire',
  PhobiaFalmer: 'Fear of Falmer', PhobiaUndead: 'Fear of the undead',
  ZealDivine: 'Zeal for the Divines', ZealDaedra: 'Zeal for the Daedra', CursedTrophy: 'Cursed trophy',
  SkillQuirkCombat: 'Knack for combat', SkillQuirkStealth: 'Knack for stealth',
  SkillQuirkArcane: 'Knack for the arcane', SkillQuirkDig: 'Knack for digs', SkillQuirkSocial: 'Knack for people',
  VampireReal: 'Vampire among night or undead', VampireCosmetic: 'Vampire among night or undead',
  WereReal: 'Beast blood', WereCosmetic: 'Beast blood', DraugrTouched: 'Draugr-touched, facing undead',
  Haunted: 'Haunted, facing undead', DwemerScrap: 'Dwemer scrap', HagravenBargain: 'Hagraven bargain',
  Frostbitten: 'Frostbitten, at home in the cold', FelTouched: 'Fel-touched, at home in fire',
  DaedraTouched: 'Daedra-touched, facing Daedra', SprigganMark: 'Spriggan mark in the wilds',
  DivineFavor: 'Divine favor', ArcaneAttuned: 'Arcane attunement', BattleHardened: 'Battle-hardened',
  ShadowSoft: 'Shadow-soft', LuckyCharm: 'Lucky charm', Woodswalker: 'Woodswalker in the wilds',
};
// Trait names on their own, where TRAIT_REASON has none or says more than the name.
const TRAIT_NAME = {
  HairShift: 'Changed hair', PaleEyes: 'Pale eyes', TattooBrand: 'Brand', TattooRitual: 'Ritual tattoo',
  SkoomaHabit: 'Skooma habit', AlcoholHabit: 'Drinking habit', GamblingItch: 'Gambling itch', Insomnia: 'Insomnia',
  TrophyWeapon: 'Trophy weapon', DamagedKit: 'Damaged kit', DraugrTouched: 'Draugr-touched', Haunted: 'Haunted',
  Frostbitten: 'Frostbitten', FelTouched: 'Fel-touched', DaedraTouched: 'Daedra-touched',
  SprigganMark: 'Spriggan mark', Woodswalker: 'Woodswalker',
};
function traitName(id) { return TRAIT_NAME[id] || TRAIT_REASON[id] || id; }
const BOND_LABEL = { Friend: 'Friends', Lover: 'Lovers', Married: 'Married', Rival: 'Rivals', Mentor: 'Mentor' };

// Traits, bonds with the staged team and packed supplies, for the contract the preview was made for.
function powerAdjustOf(f) {
  const p = state.preview;
  const offer = selectedOffer();
  if (!f || !offer || !p || p.error || p.offerId !== offer.id) return null;
  return (p.roster || []).find(a => a.formId === f.formId) || null;
}

// Supplies only count for followers who are actually staged.
function suppliesPowerOf(f) {
  if (!state.members.includes(f.formId)) return 0;
  const c = (state.preview?.consumables || []).find(x => Number(x.memberFormId) === f.formId);
  return Number(c?.power) || 0;
}

// What they bring to the selected contract; plain Power when none is selected.
function finalPowerOf(f) {
  const a = powerAdjustOf(f);
  if (!a) return powerOf(f);
  const base = Number(f.powerByFamily?.[powerFamily()]) || 0;
  return Math.round((base + suppliesPowerOf(f)) * a.traitMult * a.bondMult);
}

function powerTooltip(f) {
  const base = `${powerOf(f)} base: ${powerBreakdown(f)}`;
  const a = powerAdjustOf(f);
  if (!a) return base;
  const lines = [base];
  const supplies = Math.round(suppliesPowerOf(f));
  if (supplies) lines.push(`+${supplies} packed supplies`);
  a.traits.forEach(t => lines.push(`${signedPct(t.mult - 1)} ${TRAIT_REASON[t.id] || t.id}`));
  if (a.traitsCapped) lines.push(`Traits limited to ${signedPct(a.traitMult - 1)} in total`);
  a.bonds.forEach(b => lines.push(`${signedPct(b.bonus)} ${BOND_LABEL[b.kind] || b.kind} with ${b.name} (level ${b.level})`));
  if (lines.length === 1) lines.push('No trait or bond changes it on this contract');
  else lines.push(`= ${finalPowerOf(f)} on this contract`);
  return lines.join('\n');
}

function powerHtml(f) {
  const final = finalPowerOf(f), base = powerOf(f);
  const cls = final > base ? ' up' : final < base ? ' down' : '';
  return `<span class="power${cls}" title="${esc(powerTooltip(f))}">${esc(powerFamily())} power <strong>${final}</strong></span>`;
}

function powerBreakdown(f) {
  const p = powerPartsOf(f);
  return `${p.level} level + ${p.skills} ${powerFamily()} skills + ${p.gear} gear + ${p.spells} spells`;
}
