// Photos load when they come near the screen, not all when the board opens: a big roster and
// old report crews are many PNGs, most of them on tabs nobody has opened. An <img data-src>
// is one (photoImg in gallery.js); it gets its src once visible. A hidden tab, or a card the
// filters hide, loads when shown. Without IntersectionObserver they load at once, as before.

const lazyPhotos = (() => {
  function load(img) {
    const src = img.dataset.src;
    if (!src) return;
    img.removeAttribute('data-src');
    img.src = src;
  }

  // An observer reports every new target once on the next frame. If it never reports, the page
  // engine has one that does not work: then load everything rather than leave photos blank.
  let alive = false;
  let io = typeof IntersectionObserver === 'function'
    ? new IntersectionObserver(entries => {
      alive = true;
      entries.forEach(e => {
        if (!e.isIntersecting) return;
        io.unobserve(e.target);
        load(e.target);
      });
    }, { rootMargin: '400px' })
    : null;

  let checkQueued = false;
  function checkAlive() {
    if (checkQueued || alive) return;
    checkQueued = true;
    setTimeout(() => {
      checkQueued = false;
      if (alive || !io) return;
      io.disconnect();
      io = null;
      document.querySelectorAll('img[data-src]').forEach(load);
    }, 1500);
  }

  function scan(root) {
    if (!root || root.nodeType !== 1) return;
    const imgs = root.matches('img[data-src]') ? [root] : Array.from(root.querySelectorAll('img[data-src]'));
    if (!imgs.length) return;
    imgs.forEach(img => (io ? io.observe(img) : load(img)));
    if (io) checkAlive();
  }

  // Renders build cards from HTML strings in many places; catch every new photo here.
  if (typeof MutationObserver === 'function') {
    new MutationObserver(records => {
      records.forEach(r => r.addedNodes.forEach(scan));
    }).observe(document.body, { childList: true, subtree: true });
  } else {
    setInterval(() => scan(document.body), 500);
  }
  scan(document.body);

  return { scan, get supported() { return !!io; } };
})();
