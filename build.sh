#!/usr/bin/env bash
# Builds out/catppuccin-ps5.elf. Needs PS5_PAYLOAD_SDK, LLVM and node.
set -euo pipefail
cd "$(dirname "$0")"
CC="$PS5_PAYLOAD_SDK/bin/prospero-clang"
OUT="$PWD/out"
mkdir -p "$OUT"

node -e '
  const [script, palettes] = [process.argv[1], process.argv[2]].map((f) => require("fs").readFileSync(f, "utf8"));
  process.stdout.write(script.replace("\"@PALETTES@\"", JSON.stringify(JSON.parse(palettes))));
' src/theme.js palettes.json > "$OUT/theme.js"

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
  src/main.c src/hook.c src/process.c -lkernel_sys -o "$OUT/catppuccin-ps5.elf"
ls -l "$OUT/catppuccin-ps5.elf"
