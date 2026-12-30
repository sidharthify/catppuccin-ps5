#!/usr/bin/env bash
# Builds out/catppuccin-ps5.elf. Needs PS5_PAYLOAD_SDK, LLVM, curl and node.
set -euo pipefail
cd "$(dirname "$0")"
CC="$PS5_PAYLOAD_SDK/bin/prospero-clang"
OUT="$PWD/out"
VERSION=0.2.0
PS5_THEME_URL=https://github.com/Blaze414/ps5-theme/releases/download/v2.30/ps5-theme.elf
PS5_THEME_SHA256=f2e0b8a366fc7f15bd22dbcce3c20e830f8db1bbae6afccfd8b1b2c5e218570b
mkdir -p "$OUT"

node embed.js "$OUT"

# Carried along unchanged, so there is only one file to load.
if ! echo "$PS5_THEME_SHA256  $OUT/ps5-theme.elf" | sha256sum -c --status 2> /dev/null; then
  curl -fsSL -o "$OUT/ps5-theme.elf" "$PS5_THEME_URL"
  echo "$PS5_THEME_SHA256  $OUT/ps5-theme.elf" | sha256sum -c --quiet
fi

# The cave runs wherever it ends up, so it can't have absolute addresses in its code.
"$CC" -Os -fPIE -fvisibility=hidden -fdirect-access-external-data -fno-stack-protector -fno-asynchronous-unwind-tables \
  -ffreestanding -fno-jump-tables -mno-red-zone -Wall -Wextra -c src/cave.c -o "$OUT/cave.o"
if readelf -rW "$OUT/cave.o" | sed '/rela.cave/,/^$/d' | grep -E 'GOTPCREL|R_X86_64_(32|32S|64)\b'; then
  echo 'cave.c has absolute addresses' >&2
  exit 1
fi
ld.lld -T src/cave.ld -e evaluate -nostdlib "$OUT/cave.o" -o "$OUT/cave.elf"
llvm-objcopy -O binary "$OUT/cave.elf" "$OUT/cave.bin"

"$CC" -O2 -Wall -Wextra -DCAVE_BIN="\"$OUT/cave.bin\"" -DTHEME_SCRIPT="\"$OUT/theme.js\"" \
  -DVERSION="\"$VERSION\"" -DPS5_THEME="\"$OUT/ps5-theme.elf\"" -Isrc \
  src/main.c src/hook.c src/process.c src/theme.c src/palette.c "$OUT/colors.c" -lkernel_sys -o "$OUT/catppuccin-ps5.elf"
ls -l "$OUT/catppuccin-ps5.elf"
