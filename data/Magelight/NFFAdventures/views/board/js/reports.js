// Reports tab.

function formatSkillGain(g) {
  const amt = Number(g.amount);
  const shown = Number.isFinite(amt) ? (Math.round(amt * 10) / 10) : g.amount;
  return `${esc(g.skill)} +${esc(String(shown))}`;
}

function reportOutcome(r) {
  if (r.recalled) return { key: 'recalled', label: 'Recalled' };
  if (r.success) return { key: 'ok', label: 'Success' };
  return { key: 'bad', label: 'Failed' };
}

// The badge already gives the outcome, so drop the stock opening and keep the story.
function reportFlavor(r) {
  let s = String(r.summary || '').trim();
  s = s.replace(/^Success - trade the haul with Sera(?: - )?/i, '');
  s = s.replace(/^Failure - team returned empty-handed(?: - )?/i, '');
  s = s.replace(/^Recalled - rewards forfeited, 50% cost refunded(?: - )?/i, '');
  return s.trim();
}

function reportWhenLabel(r) {
  const d = Number(r.when);
  if (!d) return '';
  return 'Day ' + Math.floor(d);
}

function reportWantsTalk(r) {
  return (r.memberDetails || []).some(m => m.wantsTalk);
}

// Use the names and gains when the report has them, otherwise just the member ids.
function reportCrew(r) {
  const roster = state.data?.roster || [];
  const details = r.memberDetails || [];
  if (details.length) {
    return details.map(md => {
      const f = roster.find(x => (md.formId && x.formId === md.formId) || (md.name && x.name === md.name));
      return {
        formId: md.formId || f?.formId || 0,
        name: md.name || f?.name || 'Companion',
        formIdHex: f?.formIdHex,
        portraitRev: f?.portraitRev || 0,
        // The portrait they had when sent; gone = it was deleted since.
        portraitMug: md.portraitMug,
        portraitDossier: md.portraitDossier,
        portraitGone: !!md.portraitGone,
        skills: md.skills || [],
        learnedSpells: md.learnedSpells || [],
        levelsGained: md.levelsGained || 0,
        wantsTalk: !!md.wantsTalk,
      };
    });
  }
  return (r.members || []).map(id => {
    const f = roster.find(x => x.formId === id);
    return {
      formId: id,
      name: f?.name || 'Companion',
      formIdHex: f?.formIdHex,
      portraitRev: f?.portraitRev || 0,
      skills: [],
      learnedSpells: [],
      levelsGained: 0,
      wantsTalk: false,
    };
  });
}

function reportCrewHtml(r) {
  const crew = reportCrew(r);
  if (!crew.length) return '';
  const parts = crew.map(c => {
    const shot = c.portraitGone
      ? `<div class="ph">NPC</div>`
      : c.portraitMug
      ? `<img src="${esc(c.portraitMug)}" alt="" data-mug="${esc(c.portraitDossier || '')}" onerror="fallbackShot(this)"/>`
      : c.formIdHex
      ? `<img src="${esc(portrait(c.formIdHex, c.portraitRev))}" alt="" data-mug="${esc(dossier(c.formIdHex, c.portraitRev))}" onerror="fallbackShot(this)"/>`
      : `<div class="ph">NPC</div>`;
    const skills = (c.skills || []).map(g => {
      const amt = Number(g.amount);
      const shown = Number.isFinite(amt) ? (Math.round(amt * 10) / 10) : g.amount;
      return `<span class="sk-pill">${esc(g.skill)} <em>+${esc(String(shown))}</em></span>`;
    }).join('');
    const levelPill = Number(c.levelsGained) > 0
      ? `<span class="sk-pill">Level <em>+${esc(String(c.levelsGained))}</em></span>`
      : '';
    const spells = (c.learnedSpells || []).map(s =>
      `<span class="sk-pill spell">learned ${esc(s)}</span>`
    ).join('');
    const pick = c.portraitMug || (c.formIdHex ? portrait(c.formIdHex, c.portraitRev) : '');
    const zoom = c.formId && !c.portraitGone && pick
      ? ` data-zoom="${esc(String(c.formId))}" data-name="${esc(c.name)}" data-pick="${esc(pick)}" title="View ${esc(c.name)}'s portraits"`
      : '';
    return `<div class="mate${c.wantsTalk ? ' talk' : ''}${zoom ? ' zoom' : ''}"${zoom}>
      ${shot}
      <div class="nm" title="${esc(c.name)}">${esc(c.name)}</div>
      ${(levelPill || skills || spells) ? `<div class="sk">${levelPill}${skills}${spells}</div>` : ''}
    </div>`;
  });
  return `<div class="report-crew">${parts.join('')}</div>`;
}

function reportStatsHtml(r) {
  const cards = [];
  if (r.success && r.adventureXpGain) {
    const lvl = r.adventureLeveled
      ? ` · ${esc(String(r.adventureLevelBefore))}→${esc(String(r.adventureLevelAfter))}`
      : '';
    cards.push(`<div class="reward">
      <span class="ico">${iconSvg('Experience')}</span>
      <span class="txt">
        <span class="role">Adventure XP</span>
        <span class="name">+${esc(String(r.adventureXpGain))}${lvl}</span>
      </span>
    </div>`);
  }
  if (r.success && Number(r.goldLoot) > 0) {
    cards.push(`<div class="reward">
      <span class="ico">${iconSvg('Gold')}</span>
      <span class="txt">
        <span class="role">Gold</span>
        <span class="name">${esc(String(r.goldLoot))}g</span>
      </span>
    </div>`);
  }
  if (!cards.length) return '';
  return `<div class="rewards">${cards.join('')}</div>`;
}

function reportLootHtml(r) {
  if (!r.success) return '';
  const items = r.loot || [];
  if (!items.length) return '';
  const groups = {};
  items.forEach(item => {
    const cat = item.category || 'Loot';
    if (!groups[cat]) groups[cat] = [];
    groups[cat].push(item.count > 1 ? `${item.name} ×${item.count}` : item.name);
  });
  const blocks = Object.keys(groups).map(cat => {
    const iconKey = cat === 'Critical Success' ? 'Gear' : cat;
    const chips = groups[cat].map(n => `<span class="chip" title="${esc(n)}">${esc(n)}</span>`).join('');
    return `<div class="report-loot-cat">
      <span class="ico">${iconSvg(iconKey)}</span>
      <span class="txt">
        <span class="role">${esc(cat)}</span>
        <span class="chips">${chips}</span>
      </span>
    </div>`;
  }).join('');
  return `<div class="report-loot">${blocks}</div>`;
}

function reportTalkHtml(r) {
  const talkers = (r.memberDetails || []).filter(m => m.wantsTalk).map(m => m.name).filter(Boolean);
  if (!talkers.length) return '';
  const who = talkers.map(esc).join(', ');
  const verb = talkers.length === 1 ? 'wants' : 'want';
  return `<div class="report-talk">${who} ${verb} a word with you</div>`;
}

function reportClaimHtml(r) {
  if (!r.success || r.claimed || r.recalled) return '';
  return `<div class="report-claim">Haul waiting — settle with ${esc(gmName())}</div>`;
}

function fillReportCard(el, r) {
  const outcome = reportOutcome(r);
  const parts = offerTitleParts(r);
  const family = (r.zone || r.tier) ? (r.family || '') : '';
  const flavor = reportFlavor(r);
  const when = reportWhenLabel(r);
  const zone = parts.zone || r.zone || '';
  const crewHtml = reportCrewHtml(r);
  el.className = 'report ' + outcome.key
    + (family ? ' family-' + family : '')
    + (r.rarity ? ' ' + rarityClass(r.rarity) : '');
  el.innerHTML = `
    <div class="hero">
      <img src="${zoneAsset(zone)}" alt=""/>
      ${family ? `<span class="family-stamp" title="Mission type: ${esc(family)}">
        <img src="${familyIcon(family)}" alt=""/>
      </span>` : ''}
      <div class="hero-pills">
        <div class="outcome-badge">${esc(outcome.label)}</div>
        ${family ? `<div class="family-badge" title="Mission type">${esc(family)}</div>` : ''}
        ${r.rarity ? `<div class="rarity-badge">${esc(rarityLabel(r.rarity))}</div>` : ''}
      </div>
      <div class="zone-name">${esc(zone)}</div>
      ${r.tier ? `<div class="tier-badge"><div class="n">${r.tier}</div><div class="l">Tier</div></div>` : ''}
    </div>
    <div class="body${crewHtml ? '' : ' no-crew'}">
      ${crewHtml}
      <div class="file">
        <div class="report-head">
          <h3>${esc(parts.stem || r.title)}</h3>
          ${when ? `<span class="when">${esc(when)}</span>` : ''}
        </div>
        ${flavor ? `<p class="flavor">${esc(flavor)}</p>` : ''}
        ${r.difficulty ? `<div class="diff-row"><span class="shape-l">Difficulty</span>${starCell(r.difficulty, 'Raises requirement, duration, and Adventure XP')}</div>` : ''}
        ${rewardsHtml(r)}
        ${reportStatsHtml(r)}
        ${reportLootHtml(r)}
        ${reportTalkHtml(r)}
        ${reportClaimHtml(r)}
      </div>
    </div>`;
  // Open the gallery on the portrait this report shows, which may not be the latest.
  el.querySelectorAll('.mate.zoom').forEach(mate => {
    const shot = mate.firstElementChild;
    if (!shot) return;
    shot.onclick = (e) => {
      if (shot.tagName !== 'IMG') return;
      e.stopPropagation();
      openDossierLightbox(Number(mate.dataset.zoom), mate.dataset.name, mate.dataset.pick);
    };
  });
}

function filteredReports() {
  const ui = state.reports;
  const q = (ui.q || '').trim().toLowerCase();
  let list = (state.data?.reports || []).slice().reverse();
  if (ui.outcome === 'ok') list = list.filter(r => r.success && !r.recalled);
  else if (ui.outcome === 'fail') list = list.filter(r => !r.success && !r.recalled);
  else if (ui.outcome === 'talk') list = list.filter(reportWantsTalk);
  else if (ui.outcome === 'haul') list = list.filter(r => r.success && !r.claimed && !r.recalled);
  if (q) {
    list = list.filter(r => {
      const parts = offerTitleParts(r);
      const crew = (r.memberDetails || []).map(m => m.name).join(' ');
      const hay = [r.title, r.zone, parts.stem, parts.zone, r.family, r.summary, crew].join(' ').toLowerCase();
      return hay.includes(q);
    });
  }
  return list;
}

function renderReports() {
  const root = document.getElementById('reports');
  const count = document.getElementById('reportsCount');
  const sub = document.getElementById('reportsSub');
  const all = (state.data?.reports || []).length;
  const list = filteredReports();
  syncFilterClears('reportsToolbar');

  if (sub) {
    sub.textContent = all ? (all + ' on file') : 'archive';
  }
  if (count) {
    count.textContent = all
      ? (list.length === all ? `${all} report${all === 1 ? '' : 's'}` : `${list.length} of ${all}`)
      : '';
  }

  if (!all) {
    root.innerHTML = `<div class="empty-illust report-empty">
      <img src="${ASSET}empty-board.jpg" alt=""/>
      <p>No field reports yet — dispatch a team from the Board.</p>
    </div>`;
    root.querySelector('.report-empty').onclick = () => setTab('board');
    return;
  }
  if (!list.length) {
    root.innerHTML = '<div class="loading">No reports match these filters</div>';
    return;
  }

  root.innerHTML = '';
  const grid = document.createElement('div');
  grid.className = 'reports-grid';
  list.forEach(r => {
    const el = document.createElement('article');
    fillReportCard(el, r);
    grid.appendChild(el);
  });
  root.appendChild(grid);
}
