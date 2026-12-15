// Copies of engine formulas, for estimates. Keep in step with src/mission/Progression.h and Chance.h.

// Extra Power a contract needs for each requirement the team doesn't meet.
function unmetPowerCost(requirement) {
  // Single precision like the engine, so both round the same way.
  return Math.fround(Number(requirement || 0) * Number(state.data?.odds?.unmetRequirementCost || 0));
}

function maxTierUnlocked() {
  const level = state.data?.orderRank ?? 0;
  return Math.max(1, Math.min(5, 1 + Math.floor(level / 3)));
}

function nextTierUnlockLevel() {
  const tier = maxTierUnlocked();
  if (tier >= 5) return null;
  return tier * 3; // levels 3,6,9,12 unlock T2–T5
}

function performanceFromChance(chance) {
  const { min = 15, max = 95 } = state.data?.odds || {};
  return Math.max(0.2, Math.min(1, ((chance ?? min) - min) / (max - min)));
}

function adventureXpFor(tier, difficulty, performance) {
  const t = Math.max(1, Math.min(5, Math.round(tier || 1)));
  const d = Math.max(1, Math.min(5, Math.round(difficulty || 1)));
  const perf = Math.max(0.2, Math.min(1, performance ?? 1));
  return Math.max(1, Math.floor((8 * t + 6 * d) * perf));
}

// Without a chance (no team yet), show the most the contract could give.
function offerXpEstimate(o, chance) {
  const maxXp = adventureXpFor(o.tier, o.difficulty, 1);
  if (chance == null) return { label: `up to ${maxXp} XP`, value: maxXp };
  const est = adventureXpFor(o.tier, o.difficulty, performanceFromChance(chance));
  return { label: `~${est} XP`, value: est, max: maxXp };
}
