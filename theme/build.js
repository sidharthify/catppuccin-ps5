#!/usr/bin/env node
/* Builds a ps5-theme theme from your own console's /system_ex/vsh_asset. The
 * result contains Sony's artwork, so don't share it, share this script. */
const fs = require('fs');
const path = require('path');
const zlib = require('zlib');
const colors = require('./colors.json');
const palettes = require('../palettes.json');

const INTERFACE = 'Sce.PlayStation.PUI_UI3.rco';
const BACKGROUND = /^(bg_(hub_default|NPXS\d+)|Library_BG_\w+)\.dds\.zst$/;
const DDS_HEADER = 148;
const BC7_FORMAT = 98;
const COLOR_PAIR = /("([^"\\]+)"\s*:\s*)(\d+)/g;

/* The most specific entry wins, so button.fill.focused can differ from button. */
function roleOf(name) {
  let best = {role: null, length: 0};
  for (const [role, prefixes] of Object.entries(colors)) {
    for (const prefix of prefixes) {
      if ((name === prefix || name.startsWith(prefix + '.')) && prefix.length > best.length) {
        best = {role, length: prefix.length};
      }
    }
  }
  return best.role;
}

/* Each colour is a 0xAARRGGBB number. Sony's transparency stays. */
function recolor(text, palette, accent) {
  return text.replace(COLOR_PAIR, (pair, head, name, value) => {
    const role = roleOf(name);
    if (!role) {
      return pair;
    }
    const rgb = parseInt(palette[role === 'accent' ? accent : role], 16);
    return head + ((Number(value) & 0xff000000 | rgb) >>> 0);
  });
}

/* One 4x4 block in BC7 mode 5, both endpoints the same colour. It keeps 7 bits
 * per channel, so odd values lose one. */
function flatBlock(rgb) {
  const fields = [[32, 6], [0, 2]];
  for (const shift of [16, 8, 0]) {
    const channel = rgb >> shift & 255;
    fields.push([channel >> 1, 7], [channel >> 1, 7]);
  }
  fields.push([255, 8], [255, 8]);
  let bits = 0n;
  let at = 0n;
  for (const [value, width] of fields) {
    bits |= BigInt(value) << at;
    at += BigInt(width);
  }
  const block = Buffer.alloc(16);
  block.writeBigUInt64LE(bits & 0xffffffffffffffffn, 0);
  block.writeBigUInt64LE(bits >> 64n, 8);
  return block;
}

/* Keeps Sony's header, which has the size and format the console expects. */
function flatBackground(original, rgb) {
  const texture = zlib.zstdDecompressSync(original);
  if (texture.readUInt32LE(128) !== BC7_FORMAT) {
    throw new Error('not a BC7 texture');
  }
  texture.fill(flatBlock(rgb), DDS_HEADER);
  return zlib.zstdCompressSync(texture, {
    params: {[zlib.constants.ZSTD_c_windowLog]: 22, [zlib.constants.ZSTD_c_contentSizeFlag]: 1},
    pledgedSrcSize: texture.length,
  });
}

function main([assets, parserFile, output, flavor = 'mocha', accent = 'lavender']) {
  if (!output || !palettes[flavor]?.[accent]) {
    console.error('usage: build.js <vsh_asset folder> <rco.js of ps5-theme> <output folder> [flavor] [accent]');
    process.exit(1);
  }
  const parser = fs.readFileSync(parserFile, 'utf8');
  const {rcoParse, rcoColors, rcoRebuild} = new Function(parser + '\nreturn {rcoParse, rcoColors, rcoRebuild};')();
  const file = rcoParse(new Uint8Array(fs.readFileSync(path.join(assets, INTERFACE))));
  const found = rcoColors(file).find((p) => p.id === 'color_default');
  const text = recolor(found.text, palettes[flavor], accent);
  const replaced = new Map([[`${found.f.el}\t${found.f.attr}`, new TextEncoder().encode(text)]]);

  const target = path.join(output, 'files/system_ex/vsh_asset');
  fs.mkdirSync(target, {recursive: true});
  fs.writeFileSync(path.join(target, INTERFACE), rcoRebuild(file, replaced));
  const backgrounds = fs.readdirSync(assets).filter((name) => BACKGROUND.test(name));
  for (const name of backgrounds) {
    const flat = flatBackground(fs.readFileSync(path.join(assets, name)), parseInt(palettes[flavor].base, 16));
    fs.writeFileSync(path.join(target, name), flat);
  }
  const title = `Catppuccin ${flavor} ${accent}`.replace(/\b[a-z]/g, (c) => c.toUpperCase());
  fs.writeFileSync(path.join(output, 'theme.ini'), `name=${title}\nfw=any\n`);
  console.log(`${title}, with ${backgrounds.length} backgrounds`);
}

main(process.argv.slice(2));
