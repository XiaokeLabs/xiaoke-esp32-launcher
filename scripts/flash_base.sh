#!/usr/bin/env bash
set -euo pipefail
PORT="${1:?Usage: flash_base.sh PORT VARIANT [FLASH_MB]}"
VARIANT="${2:?exact upstream variant required}"
FLASH_MB="${3:-16}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
python3 "$ROOT/scripts/flash_factory.py" "$PORT" "$ROOT/dist/$VARIANT/${FLASH_MB}mb/factory" "$VARIANT" "$FLASH_MB"
