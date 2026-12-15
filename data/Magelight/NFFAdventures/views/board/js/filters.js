// Filter toolbars and the .combo dropdown that replaces native <select>.

// Refill the menu after its select's options change.
function rebuildSelectCombo(sel) {
  const combo = sel.closest('.combo');
  if (!combo) return;
  const menu = combo.querySelector('.combo-menu');
  if (!menu) return;
  menu.innerHTML = '';
  Array.from(sel.options).forEach(opt => {
    const li = document.createElement('li');
    li.dataset.value = opt.value;
    li.textContent = opt.textContent;
    li.onclick = (e) => {
      e.stopPropagation();
      sel.value = opt.value;
      sel.dispatchEvent(new Event('change', { bubbles: true }));
      refreshComboLabel(combo, sel);
      closeAllCombos();
    };
    menu.appendChild(li);
  });
  refreshComboLabel(combo, sel);
}

// Picking a skill also sorts by it, since that is why the player picked it.
function syncRosterFiltersFromDom(ev) {
  const prevSkill = state.roster.skill;
  state.roster.q = document.getElementById('rosterSearch').value || '';
  state.roster.status = document.getElementById('rosterStatus').value || '';
  state.roster.location = document.getElementById('rosterLocation').value || '';
  state.roster.specialty = document.getElementById('rosterSpecialty').value || '';
  state.roster.skill = document.getElementById('rosterSkill').value || '';
  state.roster.sort = document.getElementById('rosterSort').value || 'name';
  if (ev && ev.target && ev.target.id === 'rosterSkill' && state.roster.skill && state.roster.skill !== prevSkill) {
    state.roster.sort = 'skill';
    const sortSel = document.getElementById('rosterSort');
    sortSel.value = 'skill';
    sortSel.dispatchEvent(new Event('change', { bubbles: true }));
  }
  renderRoster();
}

function syncBoardFiltersFromDom() {
  state.board.q = document.getElementById('boardSearch').value || '';
  state.board.family = document.getElementById('boardFamily').value || '';
  state.board.zone = document.getElementById('boardZone').value || '';
  state.board.tier = document.getElementById('boardTier').value || '';
  state.board.reward = document.getElementById('boardReward').value || '';
  state.board.sort = document.getElementById('boardSort').value || 'name';
  renderOffers();
}

function syncReportsFiltersFromDom() {
  state.reports.q = document.getElementById('reportSearch').value || '';
  state.reports.outcome = document.getElementById('reportOutcome').value || '';
  renderReports();
}

// What "cleared" means for each control; sorts and toggles are not blank.
function filterClearDefault(id) {
  if (id === 'rosterSort' || id === 'boardSort') return 'name';
  if (id === 'rosterNearby' || id === 'rosterParty') return false;
  return '';
}

function filterIsActive(id) {
  const def = filterClearDefault(id);
  if (id === 'rosterNearby') return !!state.roster.nearby;
  if (id === 'rosterParty') return !!state.roster.party;
  const el = document.getElementById(id);
  if (!el) return false;
  if (el.tagName === 'INPUT' || el.tagName === 'SELECT') {
    return (el.value || '') !== def;
  }
  return false;
}

function syncFilterClears(toolbarId) {
  const root = document.getElementById(toolbarId);
  if (!root) return;
  root.querySelectorAll('.filter-clear[data-clear]').forEach(btn => {
    btn.hidden = !filterIsActive(btn.dataset.clear);
  });
}

function setControlValue(id, value) {
  if (id === 'rosterNearby') {
    setRosterNearby(!!value);
    return;
  }
  if (id === 'rosterParty') {
    setRosterParty(!!value);
    return;
  }
  const el = document.getElementById(id);
  if (!el) return;
  el.value = value;
  el.dispatchEvent(new Event(el.tagName === 'INPUT' ? 'input' : 'change', { bubbles: true }));
}

function clearFilter(id) {
  setControlValue(id, filterClearDefault(id));
}

function closeAllCombos(except) {
  document.querySelectorAll('.combo.open').forEach(c => {
    if (c === except) return;
    c.classList.remove('open');
    const menu = c.querySelector('.combo-menu');
    if (menu) menu.hidden = true;
  });
}

function refreshComboLabel(combo, sel) {
  const opt = sel.options[sel.selectedIndex];
  const label = combo.querySelector('.combo-btn .combo-label');
  if (label) label.textContent = opt ? opt.textContent : '';
  combo.querySelectorAll('.combo-menu li').forEach(li => {
    li.classList.toggle('on', li.dataset.value === sel.value);
  });
}

// The OS draws native select popups, so wrap each one in a .combo that matches the board.
// The select stays as the source of truth.
function enhancePaneSelects() {
  document.querySelectorAll('.pane-toolbar select').forEach(sel => {
    if (sel.dataset.enhanced) return;
    sel.dataset.enhanced = '1';
    sel.classList.add('combo-native');
    const wrap = document.createElement('div');
    wrap.className = 'combo';
    const btn = document.createElement('button');
    btn.type = 'button';
    btn.className = 'combo-btn';
    btn.innerHTML = `<span class="combo-label"></span><span class="chev" aria-hidden="true"></span>`;
    const menu = document.createElement('ul');
    menu.className = 'combo-menu';
    menu.hidden = true;
    Array.from(sel.options).forEach(opt => {
      const li = document.createElement('li');
      li.dataset.value = opt.value;
      li.textContent = opt.textContent;
      li.onclick = (e) => {
        e.stopPropagation();
        sel.value = opt.value;
        sel.dispatchEvent(new Event('change', { bubbles: true }));
        refreshComboLabel(wrap, sel);
        closeAllCombos();
      };
      menu.appendChild(li);
    });
    btn.onclick = (e) => {
      e.stopPropagation();
      const opening = menu.hidden;
      closeAllCombos();
      if (opening) {
        wrap.classList.add('open');
        menu.hidden = false;
      }
    };
    sel.parentNode.insertBefore(wrap, sel);
    wrap.appendChild(btn);
    wrap.appendChild(menu);
    wrap.appendChild(sel);
    refreshComboLabel(wrap, sel);
    sel.addEventListener('change', () => refreshComboLabel(wrap, sel));
  });
  document.addEventListener('click', () => closeAllCombos());
}
