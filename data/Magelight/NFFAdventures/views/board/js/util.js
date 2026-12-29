// Engine calls, DOM reuse, and small formatting helpers.

// Send a command to Board.cpp. Does nothing outside the game, so the page can be opened in a browser.
function call(cmd, arg) {
  try {
    if (window.magelight && typeof magelight.send === 'function') {
      magelight.send('nffa', JSON.stringify({ cmd, a: arg == null ? '' : arg }));
    }
  } catch (e) { console.error(e); }
}

// Two-click confirm. Do not use window.confirm: Magelight swallows it and the action never runs.
// Returns true on the second click within 4s; the first click only swaps the label.
function confirmClick(btn, label) {
  if (btn._confirmTimer) {
    clearTimeout(btn._confirmTimer);
    btn._confirmTimer = null;
    btn.textContent = btn._confirmLabel;
    return true;
  }
  btn._confirmLabel = btn.textContent;
  btn.textContent = label;
  btn._confirmTimer = setTimeout(() => {
    btn._confirmTimer = null;
    btn.textContent = btn._confirmLabel;
  }, 4000);
  return false;
}

// Card signatures use rounded values so tiny skill drift does not rebuild the card.
function roundMap(obj) {
  if (!obj || typeof obj !== 'object') return obj;
  const out = {};
  for (const k of Object.keys(obj)) out[k] = Math.round(Number(obj[k]) || 0);
  return out;
}

// Keep a list in the order the player last saw, so cards don't shuffle while being read. It is sorted
// again when key (their sort and filters) changes, or after releaseOrder. New items go where they sort;
// ids that leave keep their place in case they come back.
function holdOrder(name, key, items, keyOf) {
  const ids = items.map(i => String(keyOf(i)));
  const held = state.order[name];
  if (!held || held.key !== key) {
    state.order[name] = { key, ids };
    return items;
  }
  ids.forEach((id, i) => {
    if (held.ids.includes(id)) return;
    held.ids.splice(i ? held.ids.indexOf(ids[i - 1]) + 1 : 0, 0, id);
  });
  const rank = new Map(held.ids.map((id, i) => [id, i]));
  return items.slice().sort((a, b) => rank.get(String(keyOf(a))) - rank.get(String(keyOf(b))));
}

function releaseOrder(name) {
  if (name) delete state.order[name];
  else state.order = {};
}

// Reuse DOM nodes by key so portraits / zone art don't flash on full pushes. A node already in place
// is not touched: taking it out and putting it back loses its scroll position, hover and focus.
function reconcileKeyed(container, items, keyOf, build, update) {
  const prev = new Map();
  Array.from(container.children).forEach(el => {
    const k = el.dataset.key;
    if (k != null) prev.set(k, el);
  });
  const els = items.map(item => {
    const key = String(keyOf(item));
    let el = prev.get(key);
    if (el) {
      update(el, item);
      prev.delete(key);
    } else {
      el = build(item);
      el.dataset.key = key;
    }
    return el;
  });
  prev.forEach(el => el.remove());
  let next = container.firstElementChild;
  els.forEach(el => {
    if (el === next) next = next.nextElementSibling;
    else container.insertBefore(el, next);
  });
}

function esc(s) {
  return String(s ?? '').replace(/[&<>"']/g, c => ({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
}
function formatHours(h) {
  const total = Math.max(0, Math.round(Number(h) || 0));
  if (total >= 48) {
    const d = Math.floor(total / 24);
    const rem = total % 24;
    return rem ? `${d}d ${rem}h` : `${d}d`;
  }
  if (total >= 24) {
    const d = Math.floor(total / 24);
    const rem = total % 24;
    return rem ? `${d}d ${rem}h` : `${d}d`;
  }
  return `${total}h`;
}

function signedPct(fraction) {
  const v = Math.round(fraction * 1000) / 10;
  return `${v < 0 ? '−' : '+'}${Math.abs(v)}%`;
}

// Contract demands arrive as display labels; filters and lookups need the skill key.
function skillKeyFromLabel(label) {
  if (!label) return '';
  if (Object.prototype.hasOwnProperty.call(SKILL_LABEL, label)) return label;
  return SKILL_KEY_BY_LABEL[label] || '';
}
