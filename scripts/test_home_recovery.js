const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const index = fs.readFileSync(path.join(__dirname, '../resources/web/flutter_web/index.html'), 'utf8');
const guard = index.match(/<script id="snorca-home-startup">([\s\S]*?)<\/script>/)[1];

function launch(storage, pathname = '/web/flutter_web/home') {
  const handlers = {};
  const timers = new Map();
  const loading = { style: {} };
  const error = { style: { display: 'none' } };
  const session = { reloads: 0 };
  const location = { pathname, reload() { session.reloads++; } };
  const window = { addEventListener(type, fn) { handlers[type] = fn; } };
  window.top = window;
  class Observer {
    constructor(callback) { session.mutated = callback; }
    observe() {}
    disconnect() {}
  }
  const document = {
    body: {},
    getElementById(id) { return id === 'flutter-loading' ? loading : error; },
    addEventListener: window.addEventListener,
  };
  vm.runInNewContext(guard, {
    window, location, document, MutationObserver: Observer, sessionStorage: storage,
    setTimeout(fn, delay) { assert.equal(delay, 20000); timers.set(1, fn); return 1; },
    clearTimeout(id) { timers.delete(id); },
  });
  return Object.assign(session, { timers, handlers, error, loading, stall() { timers.get(1)(); } });
}
function memory() {
  const values = new Map();
  return {
    getItem: key => values.get(key), setItem: (key, value) => values.set(key, value),
    removeItem: key => values.delete(key), values,
  };
}
const storage = memory();
let page = launch(storage);
page.handlers['flutter-first-frame']();
assert.equal(page.timers.size, 0);
assert.equal(page.reloads, 0);
page = launch(storage);
page.stall();
assert.equal(page.reloads, 1);
page = launch(storage);
page.stall();
assert.equal(page.reloads, 0);
assert.equal(page.error.style.display, 'flex');
assert.equal(page.loading.style.display, 'none');
page.handlers.click({ target: { closest: () => true } });
assert.equal(storage.values.size, 0);
page = launch(storage);
page.stall();
assert.equal(page.reloads, 1);
page = launch(storage);
page.handlers['flutter-first-frame']();
assert.equal(storage.values.size, 0);
page = launch(storage);
page.error.style.display = 'flex';
page.mutated();
assert.equal(page.timers.size, 0);
page = launch({ getItem() { throw Error('unavailable'); } });
page.stall();
assert.equal(page.reloads, 0);
assert.equal(page.error.style.display, 'flex');
for (const route of ['/web/flutter_web/device_control', '/multiace/', '/']) {
  assert.equal(launch(storage, route).timers.size, 0);
}
console.log('Home startup recovery passed');
