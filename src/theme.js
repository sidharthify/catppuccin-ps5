/* Recolors every React screen. Runs ahead of Sony's shared library, whose
 * normalizeColor returns every style color as 0xRRGGBBAA. */
(function () {
  const chosen = globalThis.__catppuccin;
  delete globalThis.__catppuccin;
  if (!chosen || globalThis.__themed) return;
  globalThis.__themed = true;

  const PALETTES = "@PALETTES@";
  const names = PALETTES[chosen[0]] || PALETTES.mocha;
  const palette = {};
  Object.keys(names).forEach((name) => {
    palette[name] = parseInt(names[name], 16);
  });
  const accent = palette[chosen[1]] || palette.lavender;
  const ours = new Set(Object.values(palette));

  const NEUTRAL_SPREAD = 9; /* Sony's greys are slightly blue */
  /* The darkest brightness each color replaces. */
  const GREYS = [
    [0xe0, palette.text], [0x90, palette.subtext0], [0x60, palette.overlay0],
    [0x38, palette.surface1], [0x20, palette.surface0], [0x0c, palette.base],
  ];

  function recolor(rgb, alpha) {
    if (ours.has(rgb)) return rgb;
    const r = rgb >>> 16;
    const g = rgb >>> 8 & 255;
    const b = rgb & 255;
    const brightest = Math.max(r, g, b);
    if (b >= 0xa0 && b - r >= 0x60 && b > g) return accent;
    if (brightest - Math.min(r, g, b) > NEUTRAL_SPREAD) return rgb;
    const grey = GREYS.find(([from]) => brightest >= from);
    if (grey) return grey[1];
    return alpha === 255 ? palette.base : palette.crust;
  }

  function wrap(normalizeColor) {
    return function (color) {
      const value = normalizeColor(color);
      if (typeof value !== 'number' || !(value & 255)) return value;
      return (recolor(value >>> 8, value & 255) * 256 + (value & 255)) >>> 0;
    };
  }

  /* Full screens on Sony's animated background, which no color or file
   * controls, so their root view covers it. A view of our own there breaks
   * the back button in Settings. */
  const FULL_SCREENS = [
    'NPXS40008', 'NPXS40009', /* settings */
    'NPXS40013', /* profile */
    'NPXS40015', /* search */
    'NPXS40025', /* trophies */
    'NPXS40071', /* library */
    'NPXS40075', /* media gallery */
    'NPXS40147', /* legal documents */
    'NPXS40167', /* wishlist */
  ];
  const SHARED_LIBRARY = 'NPXS40141';
  let rootStyle = null;
  let ReactNative = null;

  /* Every app is registered as Main, so go by the file it came from. The
   * stack trace only names it in some of them. */
  function appId() {
    const {SourceCode} = ReactNative.NativeModules || {};
    const constants = SourceCode && SourceCode.getConstants ? SourceCode.getConstants() : SourceCode;
    const places = new Error().stack + ' ' + (constants && constants.scriptURL);
    return (places.match(/NPXS\d{5}/g) || []).find((id) => id !== SHARED_LIBRARY);
  }

  /* Apps export the shared library's modules again, so both of these can see
   * the same one twice. */
  function hookApps(registry) {
    if (registry.themed) return;
    registry.themed = true;
    const run = registry.runApplication;
    registry.runApplication = function (...args) {
      if (rootStyle && FULL_SCREENS.includes(appId())) rootStyle.backgroundColor = '#' + names.base;
      return run.apply(registry, args);
    };
  }

  /* AppContainer, around every app, creates just this one style. */
  function findRootStyle(sheet) {
    if (sheet.themed) return;
    sheet.themed = true;
    const create = sheet.create;
    sheet.create = function (styles) {
      const created = create.call(sheet, styles);
      if (created && created.appContainer && Object.keys(created).length === 1) rootStyle = created.appContainer;
      return created;
    };
  }

  function has(object, ...keys) {
    return keys.every((key) => Object.getOwnPropertyDescriptor(object, key));
  }

  function patch(module) {
    const exports = module && module.exports;
    if (typeof exports === 'function' && exports.name === 'normalizeColor') {
      module.exports = Object.assign(wrap(exports), exports);
    }
    if (!exports || typeof exports !== 'object') return;
    if (has(exports, 'AppRegistry', 'StyleSheet')) ReactNative = exports;
    else if (has(exports, 'create', 'flatten', 'absoluteFill')) findRootStyle(exports);
    else if (has(exports, 'runApplication', 'registerComponent')) hookApps(exports);
  }

  /* webpack starts each module with factory.call(exports, module, exports,
   * require). This is slow, so stop once the shared library is loaded. */
  const call = Function.prototype.call;
  let finished = false;

  function hookedCall(self, ...args) {
    const result = Reflect.apply(this, self, args);
    if (args.length === 3 && args[0] && args[0].exports && typeof args[2] === 'function' && args[2].c) patch(args[0]);
    if (!finished && globalThis.base_dll && ReactNative) {
      finished = true;
      /* Loads what is patched above while it still can be. */
      void [ReactNative.processColor, ReactNative.View, ReactNative.AppRegistry];
      if (Function.prototype.call === hookedCall) Function.prototype.call = call;
    }
    return result;
  }
  Function.prototype.call = hookedCall;

  /* Metro registers modules with __d(factory, id, dependencies) and gives
   * factories their module as the fifth argument. */
  let define;
  Object.defineProperty(globalThis, '__d', {
    configurable: true,
    get: () => define,
    set(original) {
      define = (factory, ...rest) => original(function (...args) {
        const result = Reflect.apply(factory, this, args);
        patch(args[4]);
        return result;
      }, ...rest);
    },
  });
})();
