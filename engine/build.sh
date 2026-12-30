#!/bin/bash
# Сборка: компиляция шейдеров в SPIR-V и сборка движка (Linux headless-тест).
set -e
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SHADERS="$ROOT/engine/shaders"
OUT="$ROOT/build/shaders"
GLSLANG="${GLSLANG:-/tmp/tools/lp/usr/bin/glslang}"
export LD_LIBRARY_PATH="${LD_LIBRARY_PATH:-/tmp/tools/lp/usr/lib/x86_64-linux-gnu}"
CXX="${CXX:-g++}"

mkdir -p "$OUT" "$ROOT/build"

echo "--- шейдеры ---"
EXT="#version 460\n#extension GL_EXT_scalar_block_layout : require\n#extension GL_EXT_nonuniform_qualifier : require\n#extension GL_GOOGLE_include_directive : require\n"
for f in "$SHADERS"/*.vert "$SHADERS"/*.frag "$SHADERS"/*.comp; do
  [ -e "$f" ] || continue
  base=$(basename "$f")
  stage="${base##*.}"
  tmp="$OUT/_tmp_$base"
  # если у файла нет своего #version — добавляем шапку
  if ! grep -q "^#version" "$f"; then
    printf "$EXT" > "$tmp"
    cat "$f" >> "$tmp"
  else
    cp "$f" "$tmp"
  fi
  "$GLSLANG" -V --target-env vulkan1.3 -I"$SHADERS" "$tmp" -o "$OUT/$base.spv" 2>&1 | grep -iE "error" && { echo "ОШИБКА в $base"; exit 1; } || true
done
rm -f "$OUT"/_tmp_*
echo "шейдеры: $(ls "$OUT"/*.spv | wc -l) SPIR-V файлов"

echo "--- движок (Linux headless) ---"
SRC="$ROOT/engine/src"
OBJS=""
for f in core assets geom vk renderer renderer_frame physics anim audio level game game2 png; do
  o="$ROOT/build/$f.o"
  $CXX -std=c++20 -O1 -I"$SRC" -I"${VK_HEADERS:-/tmp/tools/vk/vk/include}" -c "$SRC/$f.cpp" -o "$o" &
  OBJS="$OBJS $o"
done
wait
$CXX -std=c++20 -O1 -I"$SRC" -I"${VK_HEADERS:-/tmp/tools/vk/vk/include}" "$SRC/test_main.cpp" $OBJS -o "$ROOT/build/bodycam_test" -lpthread -ldl
echo "готово: $ROOT/build/bodycam_test"
