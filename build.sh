#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OUT_DIR="$SCRIPT_DIR/out"
PROJECT="${1:-k6833v1_64_6360}"
TOOLCHAIN_PREFIX="${TOOLCHAIN_PREFIX:-arm-none-eabi-}"
PYTHON3="${PYTHON3:-python3}"
JOBS="${JOBS:-$(nproc)}"

if [ "$PROJECT" = "clean" ]; then
    rm -rf "$OUT_DIR" "$SCRIPT_DIR"/build-*
    echo "Cleaned $OUT_DIR"
    exit 0
fi

mkdir -p "$OUT_DIR"
chmod +x "$SCRIPT_DIR/scripts/mkimage" "$SCRIPT_DIR"/scripts/sign/SignTool* 2>/dev/null || true

export python="${python:-python2}"

make -C "$SCRIPT_DIR" -j"$JOBS" \
    BOOTLOADER_OUT="$OUT_DIR" \
    TOOLCHAIN_PREFIX="$TOOLCHAIN_PREFIX" \
    "$PROJECT"

BUILD_DIR="$OUT_DIR/build-$PROJECT"
cp -f "$BUILD_DIR/lk.img" "$OUT_DIR/lk.img"
cp -f "$BUILD_DIR/lk-bin.img" "$OUT_DIR/lk-bin.img"
cp -f "$BUILD_DIR/lk-no-mtk-header.bin" "$OUT_DIR/lk-no-mtk-header.bin"
cp -f "$BUILD_DIR/lk" "$OUT_DIR/lk"

"$PYTHON3" "$SCRIPT_DIR/scripts/apply_official_cert_override.py" \
    "$OUT_DIR/lk.img" \
    "$SCRIPT_DIR/certs/mt6833_ref/cert1_lk.img" \
    "$SCRIPT_DIR/certs/mt6833_ref/cert2_lk.img"

echo ""
echo "Build complete:"
ls -lh "$OUT_DIR/lk.img" "$OUT_DIR/lk-bin.img" "$OUT_DIR/lk-no-mtk-header.bin"
