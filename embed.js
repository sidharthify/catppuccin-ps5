/* Turns the palettes, the color rules and the flat backgrounds into what the
 * payload embeds. Usage: embed.js <output folder> */
const fs = require('fs');
const path = require('path');
const zlib = require('zlib');
const colors = require('./colors.json');
const palettes = require('./palettes.json');

const output = process.argv[2];

/* 3840x2160 BC7, like every tile background of Sony's. */
function textureHeader() {
  const header = Buffer.alloc(148);
  header.write('DDS ', 0);
  const fields = {4: 124, 8: 0x81007, 12: 2160, 16: 3840, 20: 3840 * 2160, 24: 1, 28: 1, 76: 32, 80: 4, 108: 0x1000, 128: 98, 132: 3, 140: 1};
  Object.entries(fields).forEach(([at, value]) => header.writeUInt32LE(value, Number(at)));
  header.write('DX10', 84);
  return header;
}

/* One 4x4 block in BC7 mode 5, both endpoints the same color. It keeps 7 bits
 * per channel, so odd values lose one. */
function flatBlock(hex) {
  const channels = [...Buffer.from(hex, 'hex')];
  const fields = [[32, 6], [0, 2], ...channels.flatMap((c) => [[c >> 1, 7], [c >> 1, 7]]), [255, 8], [255, 8]];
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

function background(hex) {
  const texture = Buffer.concat([textureHeader(), Buffer.alloc(3840 * 2160, flatBlock(hex))]);
  return zlib.zstdCompressSync(texture, {
    params: {[zlib.constants.ZSTD_c_windowLog]: 22, [zlib.constants.ZSTD_c_contentSizeFlag]: 1},
    pledgedSrcSize: texture.length,
  });
}

const names = Object.keys(palettes.mocha);
const lines = ['/* Made by embed.js from palettes.json and colors.json. */', '#include "colors.h"', ''];
lines.push(`const char *const COLOR_NAMES[COLOR_COUNT] = {${names.map((n) => `"${n}"`).join(', ')}};`, '');
lines.push('const struct flavor FLAVORS[FLAVOR_COUNT] = {');
for (const [flavor, palette] of Object.entries(palettes)) {
  const bytes = [...background(palette.base)].join(',');
  lines.push(`    {"${flavor}", {${names.map((n) => '0x' + palette[n]).join(', ')}},`);
  lines.push(`     (const uint8_t[]){${bytes}}, sizeof((const uint8_t[]){${bytes}})},`);
}
lines.push('};', '', 'const struct rule RULES[] = {');
for (const [role, prefixes] of Object.entries(colors)) {
  prefixes.forEach((prefix) => lines.push(`    {"${prefix}", ${role === 'accent' ? 'ACCENT' : names.indexOf(role)}},`));
}
lines.push('};', 'const int RULE_COUNT = sizeof(RULES) / sizeof(*RULES);', '');
fs.writeFileSync(path.join(output, 'colors.c'), lines.join('\n'));

const script = fs.readFileSync(path.join(__dirname, 'src/theme.js'), 'utf8');
fs.writeFileSync(path.join(output, 'theme.js'), script.replace('"@PALETTES@"', JSON.stringify(palettes)));
