// Adventure kit and supply pickers.

// The list is fetched per follower because gear is valued for its wearer.
function openKitModal(f) {
  state.kitModal = { formId: f.formId, name: f.name || 'follower', gear: [], q: '', tab: 'Armor' };
  const modal = document.getElementById('kitModal');
  const sub = document.getElementById('kitModalSub');
  const search = document.getElementById('kitSearch');
  if (sub) sub.textContent = `Power each piece gives ${f.name || 'them'}, and the change from what they wear now. ${suitsText(f)}`;
  if (search) search.value = '';
  if (modal) modal.classList.add('on');
  syncRosterToggle('kitFavorites', state.kitShowFavorites);
  renderKitModalList();
  call('getPlayerGear', String(f.formId || 0));
}

function closeKitModal() {
  const modal = document.getElementById('kitModal');
  if (modal) modal.classList.remove('on');
  state.kitModal.formId = 0;
  state.kitModal.gear = [];
  state.kitModal.q = '';
  state.kitModal.tab = 'Armor';
}

function kitGearForTab(tab) {
  const want = tab || state.kitModal.tab || 'Armor';
  return (state.kitModal.gear || []).filter(g => (g.kind || '') === want && (state.kitShowFavorites || !g.favorite));
}

function syncKitModalTabs() {
  const tab = state.kitModal.tab || 'Armor';
  const armorN = kitGearForTab('Armor').length;
  const weaponN = kitGearForTab('Weapon').length;
  const armorCount = document.getElementById('kitArmorCount');
  const weaponCount = document.getElementById('kitWeaponCount');
  if (armorCount) armorCount.textContent = String(armorN);
  if (weaponCount) weaponCount.textContent = String(weaponN);
  document.querySelectorAll('#kitTabs .kit-tab').forEach(btn => {
    const on = btn.dataset.kitTab === tab;
    btn.classList.toggle('on', on);
    btn.setAttribute('aria-selected', on ? 'true' : 'false');
  });
  const search = document.getElementById('kitSearch');
  if (search) {
    search.placeholder = tab === 'Weapon' ? 'Search weapons…' : 'Search armor…';
  }
}

function renderKitModalList() {
  const list = document.getElementById('kitList');
  if (!list) return;
  syncKitModalTabs();
  const tab = state.kitModal.tab || 'Armor';
  const q = (state.kitModal.q || '').trim().toLowerCase();
  let gear = kitGearForTab(tab);
  if (q) gear = gear.filter(g => [g.name || '', ...(g.effects || [])].some(t => t.toLowerCase().includes(q)));
  if (!gear.length) {
    const total = kitGearForTab(tab).length;
    const label = tab === 'Weapon' ? 'weapons' : 'armor';
    const skipped = state.kitShowFavorites ? 'worn items are skipped' : 'worn and favorited items are skipped';
    const empty = total
      ? 'No matches'
      : `No sendable ${label} in your inventory (${skipped}).`;
    list.innerHTML = `<div class="kit-empty">${empty}</div>`;
    return;
  }
  list.innerHTML = gear.map(g => {
    const count = g.count > 1 ? ` ×${g.count}` : '';
    return `<button type="button" class="kit-item${g.lockedBy ? ' locked' : ''}"${g.lockedBy ? ' disabled' : ''} data-item="${esc(String(g.formId || 0))}" data-copy="${esc(g.copy || '')}">
      <span class="nm">${g.favorite ? '<span class="fav" title="Favorited">★</span> ' : ''}${esc(g.name || 'Unknown')}${count}</span>
      <span class="val" title="Power if they wear it">${Math.round(g.value || 0)}</span>
      ${changeHtml(g)}
      <span class="meta">${gearKindHtml(g)}${wornPlainHtml(g, 'enchanting and tempering count on missions only')}</span>
      ${g.lockedBy ? `<span class="lock-note">Locked: ${esc(g.lockedBy)} is pinned</span>` : ''}
      ${effectsHtml(g)}
    </button>`;
  }).join('');
  list.querySelectorAll('.kit-item').forEach(btn => {
    btn.onclick = () => {
      const itemFormId = Number(btn.dataset.item || 0);
      if (!itemFormId || !state.kitModal.formId) return;
      call('sendKit', { formId: state.kitModal.formId, itemFormId, copy: btn.dataset.copy || '', count: 1 });
    };
  });
}

function openSupplyModal(f) {
  if (!f || !f.formId) return;
  if (!state.offerId && !state.editMissionId) return;
  state.supplyModal = { memberFormId: f.formId, name: f.name || 'follower', items: [], q: '' };
  const modal = document.getElementById('supplyModal');
  const sub = document.getElementById('supplyModalSub');
  const search = document.getElementById('supplySearch');
  const clearBtn = document.getElementById('supplyClear');
  const rest = !!selectedOffer()?.restId;
  const title = modal?.querySelector('h3');
  if (title) title.textContent = rest ? 'Pack a cure' : 'Pack a supply';
  if (sub) {
    sub.textContent = rest
      ? `Pick the trait ${f.name || 'they'} should come back without. The item is used up on the trip.`
      : 'Pack one potion, scroll, or edible for ' + (f.name || 'them') + '.';
  }
  if (search) search.value = '';
  if (clearBtn) clearBtn.hidden = !consumableForMember(f.formId);
  if (modal) modal.classList.add('on');
  renderSupplyModalList();
  call('listPlayerConsumables', {
    offerId: state.offerId || '',
    missionId: state.editMissionId || '',
    memberFormId: f.formId,
  });
}

// R&R trips: one row per trait and item, and what to look for when it isn't carried.
function cureRowHtml(g) {
  const trait = traitName(g.treatMut);
  if (!(g.count > 0)) {
    const hint = g.recipeMissing ? 'Recipe not found yet: try Alchemy contracts' : g.plugin === 'NFFAdventures.esp' ? 'Cook it at a cooking pot' : 'Not in your inventory';
    return `<div class="kit-item missing"><span class="nm">${esc(trait)}</span><span class="meta">needs ${esc(g.name)}. ${hint}</span></div>`;
  }
  return `<button type="button" class="kit-item" data-plugin="${esc(g.plugin || '')}" data-local="${esc(String(g.localId || 0))}" data-form-id="${esc(String(g.formId || 0))}" data-treat="${esc(g.treatMut)}">
      <span class="nm">Cure: ${esc(trait)}</span>
      <span class="meta">uses ${esc(g.name)}${g.count > 1 ? ` (you have ${g.count})` : ''}</span>
    </button>`;
}

function closeSupplyModal() {
  const modal = document.getElementById('supplyModal');
  if (modal) modal.classList.remove('on');
  state.supplyModal.memberFormId = 0;
  state.supplyModal.items = [];
  state.supplyModal.q = '';
}

function renderSupplyModalList() {
  const list = document.getElementById('supplyList');
  if (!list) return;
  const q = (state.supplyModal.q || '').trim().toLowerCase();
  let items = state.supplyModal.items || [];
  const rest = !!selectedOffer()?.restId;
  if (q) items = items.filter(g => `${g.name || ''} ${g.treatMut ? traitName(g.treatMut) : ''}`.toLowerCase().includes(q));
  if (!items.length) {
    const none = rest ? 'They have told you about nothing that can be cured.' : 'No potions, scrolls, or edibles in your inventory.';
    list.innerHTML = `<div class="kit-empty">${(state.supplyModal.items || []).length ? 'No matches' : none}</div>`;
    return;
  }
  list.innerHTML = items.map(g => {
    if (g.treatMut) return cureRowHtml(g);
    const count = g.count > 1 ? ` ×${g.count}` : '';
    const match = g.match ? ` · ${g.match}` : '';
    return `<button type="button" class="kit-item" data-plugin="${esc(g.plugin || '')}" data-local="${esc(String(g.localId || 0))}" data-form-id="${esc(String(g.formId || 0))}">
      <span class="nm">${esc(g.name || 'Unknown')}${count}</span>
      <span class="meta">${esc(g.kind || 'Item')}${esc(match)}</span>
      <span class="val">+${Math.round(g.power || 0)}</span>
    </button>`;
  }).join('');
  list.querySelectorAll('button.kit-item').forEach(btn => {
    btn.onclick = () => {
      const plugin = btn.dataset.plugin || '';
      const localId = Number(btn.dataset.local || 0);
      const formId = Number(btn.dataset.formId || 0);
      if (!state.supplyModal.memberFormId) return;
      // Crafted potions have no plugin RefOf — pack by runtime formId instead.
      if ((!plugin || !localId) && !formId) return;
      call('setConsumable', {
        memberFormId: state.supplyModal.memberFormId,
        plugin,
        localId,
        formId,
        treatMut: btn.dataset.treat || '',
        offerId: state.offerId || '',
        missionId: state.editMissionId || '',
      });
      closeSupplyModal();
      preview();
    };
  });
}

function setKitFavorites(on) {
  state.kitShowFavorites = !!on;
  syncRosterToggle('kitFavorites', state.kitShowFavorites);
  renderKitModalList();
}

// Escape is caught here so that it closes only the picker.
(function bindKitModal() {
  const modal = document.getElementById('kitModal');
  const close = document.getElementById('kitModalClose');
  const search = document.getElementById('kitSearch');
  const tabs = document.getElementById('kitTabs');
  const fav = document.getElementById('kitFavorites');
  const favLabel = document.getElementById('kitFavoritesLabel');
  const flipFav = () => setKitFavorites(!state.kitShowFavorites);
  if (fav) {
    fav.onclick = flipFav;
    fav.onkeydown = (e) => {
      if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); flipFav(); }
    };
  }
  if (favLabel) favLabel.onclick = flipFav;
  if (close) close.onclick = (e) => { e.stopPropagation(); closeKitModal(); };
  if (modal) {
    modal.addEventListener('click', (e) => {
      if (e.target === modal) closeKitModal();
    });
  }
  if (tabs) {
    tabs.querySelectorAll('.kit-tab').forEach(btn => {
      btn.onclick = (e) => {
        e.stopPropagation();
        const next = btn.dataset.kitTab || 'Armor';
        if (state.kitModal.tab === next) return;
        state.kitModal.tab = next;
        renderKitModalList();
      };
    });
  }
  if (search) {
    search.addEventListener('input', () => {
      state.kitModal.q = search.value || '';
      renderKitModalList();
    });
  }
  document.addEventListener('keydown', (e) => {
    if (e.key !== 'Escape') return;
    if (!modal || !modal.classList.contains('on')) return;
    e.preventDefault();
    e.stopPropagation();
    closeKitModal();
  }, true);
})();

// Same Escape handling as the kit picker.
(function bindSupplyModal() {
  const modal = document.getElementById('supplyModal');
  const close = document.getElementById('supplyModalClose');
  const clearBtn = document.getElementById('supplyClear');
  const search = document.getElementById('supplySearch');
  if (close) close.onclick = (e) => { e.stopPropagation(); closeSupplyModal(); };
  if (clearBtn) {
    clearBtn.onclick = (e) => {
      e.stopPropagation();
      if (!state.supplyModal.memberFormId) return;
      clearMemberConsumable(state.supplyModal.memberFormId);
      closeSupplyModal();
      preview();
    };
  }
  if (modal) {
    modal.addEventListener('click', (e) => {
      if (e.target === modal) closeSupplyModal();
    });
  }
  if (search) {
    search.addEventListener('input', () => {
      state.supplyModal.q = search.value || '';
      renderSupplyModalList();
    });
  }
  document.addEventListener('keydown', (e) => {
    if (e.key !== 'Escape') return;
    if (!modal || !modal.classList.contains('on')) return;
    e.preventDefault();
    e.stopPropagation();
    closeSupplyModal();
  }, true);
})();
