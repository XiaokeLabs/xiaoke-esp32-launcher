#!/usr/bin/env bash
# Regenerate the checked-in host preview set. ESP CMake generates one locale
# into its own build directory; it never needs or mutates this host output.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SRC="$ROOT/i18n/locales"
FW_GEN="$ROOT/i18n/scripts/gen_device_i18n.py"
OUT="$ROOT/main/i18n"

mkdir -p "$OUT"
python3 "$FW_GEN" \
  --locales "$SRC" \
  --out-dir "$OUT" \
  --langs "${I18N_DEVICE_LANGS:-en,zh-CN,ja,zh-TW,ko,de,fr,es,pt-BR,ru}"
echo "synced device strings → main/i18n (${I18N_DEVICE_LANGS:-en,zh-CN,ja,zh-TW,ko,de,fr,es,pt-BR,ru})"
