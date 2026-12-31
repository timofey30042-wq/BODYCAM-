#!/bin/bash
# Восстановление инструментов сборки в /tmp после перезапуска песочницы:
# zig 0.16.0, Vulkan-Headers 1.3.290, glslang (из deb).
set -e
mkdir -p /tmp/dl /tmp/tools
cd /tmp/dl

# --- zig ---
if [ ! -x /tmp/zig/zig ]; then
  curl -sSL -o zig.tar.xz https://ziglang.org/download/0.16.0/zig-x86_64-linux-0.16.0.tar.xz
  tar xf zig.tar.xz -C /tmp
  mv /tmp/zig-x86_64-linux-0.16.0 /tmp/zig
fi

# --- Vulkan headers ---
if [ ! -f /tmp/tools/vk/vk/include/vulkan/vulkan.h ]; then
  curl -sSL -o vh.tar.gz https://github.com/KhronosGroup/Vulkan-Headers/archive/refs/tags/v1.3.290.tar.gz
  tar xf vh.tar.gz -C /tmp/tools
  mkdir -p /tmp/tools/vk
  rm -rf /tmp/tools/vk/vk
  mv /tmp/tools/Vulkan-Headers-1.3.290 /tmp/tools/vk/vk
fi

# --- glslang ---
if [ ! -x /tmp/tools/lp/usr/bin/glslang ]; then
  apt-get download glslang-tools >/dev/null 2>&1 || true
  for d in /tmp/dl/glslang-tools_*.deb; do dpkg-deb -x "$d" /tmp/tools/lp; done
  ln -sf /tmp/tools/lp/usr/bin/glslang /tmp/tools/lp/usr/bin/glslangValidator
fi

echo "zig: $(/tmp/zig/zig version)"
echo "glslang: $(LD_LIBRARY_PATH=/tmp/tools/lp/usr/lib/x86_64-linux-gnu /tmp/tools/lp/usr/bin/glslang --version 2>/dev/null | head -1)"
echo "vulkan.h: $(ls /tmp/tools/vk/vk/include/vulkan/vulkan.h)"
