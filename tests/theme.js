/* Runs out/theme.js against small copies of the two module systems Sony's
 * shared library comes in. Run build.sh first. */
const assert = require('assert');
const fs = require('fs');
const path = require('path');
const vm = require('vm');
const palettes = require('../palettes.json');

const script = fs.readFileSync(path.join(__dirname, '../out/theme.js'), 'utf8');

/* What normalizeColor gives for these names, as 0xRRGGBBAA. */
const COLORS = `const colors = {white: 0xffffffff, black: 0x000000ff, scrim: 0x00000080, panel: 0x11141aff, clear: 0,
  faint: 0xffffff28, red: 0xed2024ff, blue: 0x0070d1ff};`;

const MODULES = `
  const modules = {
    base: (m) => { m.exports = function normalizeColor(c) { return typeof c === 'number' ? c : colors[c]; }; },
    normalize: (m, load) => { const base = load('base'); m.exports = function normalizeColor(c) { return base(c); }; },
    process: (m, load) => { const normalize = load('normalize'); m.exports = (c) => normalize(c); },
    styles: (m) => { m.exports = {create: (s) => s, flatten: (s) => s, absoluteFill: {}}; },
    container: (m, load) => {
      globalThis.root = load('styles').create({appContainer: {flex: 1}}).appContainer;
      globalThis.other = load('styles').create({appContainer: {}, text: {}}).appContainer;
    },
    registry: (m, load) => {
      load('container');
      m.exports = {registerComponent() {}, runApplication: (...args) => { globalThis.ran.push(args); }};
    },
    native: (m, load) => {
      m.exports = {};
      m.exports.NativeModules = {SourceCode: globalThis.source};
      Object.entries({AppRegistry: 'registry', StyleSheet: 'styles', processColor: 'process'}).forEach(([key, id]) => {
        Object.defineProperty(m.exports, key, {get: () => load(id), enumerable: true});
      });
    },
    again: (m, load) => { m.exports = load('registry'); },
    app: (m, load) => { load('again'); globalThis.native = load('native'); globalThis.convert = globalThis.native.processColor; },
  };
  globalThis.ran = [];
`;

const WEBPACK = `
  function pack(entry) {
    const cache = {};
    function require(id) {
      if (cache[id]) return cache[id].exports;
      const module = cache[id] = {exports: {}};
      factories[id].call(module.exports, module, module.exports, require);
      return module.exports;
    }
    require.c = cache;
    const factories = Object.fromEntries(Object.entries(modules).map(([id, f]) => [id, (m, e, r) => f(m, r)]));
    factories.nothing = () => {};
    require(entry);
    return require;
  }
  const library = pack('nothing');
  globalThis.base_dll = library;
  library('app');
`;

const METRO = `
  const defined = {}, cache = {};
  globalThis.__d = (factory, id, dependencies) => { defined[id] = [factory, dependencies]; };
  function require(id) {
    if (cache[id]) return cache[id].exports;
    const module = cache[id] = {exports: {}};
    defined[id][0].call(undefined, globalThis, require, require, require, module, module.exports, defined[id][1]);
    return module.exports;
  }
  Object.entries(modules).forEach(([id, f]) => __d((g, r, i, a, m) => f(m, r), id, []));
  require('app');
`;

function start(loader, chosen) {
  const context = vm.createContext({});
  vm.runInContext(`globalThis.__catppuccin=${JSON.stringify(chosen)};` + script + script, context, {filename: '/NPXS40141/library'});
  vm.runInContext(COLORS + MODULES + loader, context, {filename: '/NPXS40141/library'});
  return context;
}

function runApp(context, id) {
  vm.runInContext('native.AppRegistry.runApplication("Main", 7)', context, {filename: `/apps/${id}/application.ps.bundle`});
}

for (const loader of [WEBPACK, METRO]) {
  for (const [flavor, palette] of Object.entries(palettes)) {
    for (const accent of ['lavender', 'peach']) {
      const context = start(loader, [flavor, accent]);
      const convert = (name) => context.convert(name).toString(16).padStart(8, '0');
      assert.equal(convert('white'), palette.text + 'ff');
      assert.equal(convert('black'), palette.base + 'ff');
      assert.equal(convert('scrim'), palette.crust + '80');
      assert.equal(convert('panel'), palette.base + 'ff');
      assert.equal(convert('faint'), palette.text + '28');
      assert.equal(convert('blue'), palette[accent] + 'ff');
      assert.equal(convert('red'), 'ed2024ff');
      assert.equal(convert('clear'), '00000000');
      for (const hex of Object.values(palette)) {
        assert.equal(context.convert(parseInt(hex, 16) * 256 + 255).toString(16).padStart(8, '0'), hex + 'ff');
      }
    }
  }
  const home = start(loader, ['mocha', 'lavender']);
  runApp(home, 'NPXS40002');
  assert.equal(home.root.backgroundColor, undefined);
  const settings = start(loader, ['mocha', 'lavender']);
  runApp(settings, 'NPXS40008');
  assert.equal(settings.root.backgroundColor, '#1e1e2e');
  assert.equal(settings.other.backgroundColor, undefined);
  assert.equal(JSON.stringify(settings.ran), '[["Main",7]]');
}

/* Sony's bytecode has no file names in its stack traces. */
for (const source of ['{scriptURL: url}', '{getConstants: () => ({scriptURL: url})}']) {
  const context = start(`const url = "/apps/NPXS40008/application.ps.bundle"; globalThis.source = ${source};` + WEBPACK, ['mocha', 'lavender']);
  vm.runInContext('native.AppRegistry.runApplication("Main", 7)', context, {filename: 'bytecode'});
  assert.equal(context.root.backgroundColor, '#1e1e2e');
}

const restored = start(WEBPACK, ['mocha', 'lavender']);
assert.equal(vm.runInContext('Function.prototype.call.name', restored), 'call');
const unknown = start(WEBPACK, ['nope', 'nope']);
assert.equal(unknown.convert('blue'), 0xb4befeff);
console.log('ok');
