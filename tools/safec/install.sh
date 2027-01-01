#!/bin/sh
# Install the pinned Safe C / Safe C++ toolchain used by the ratchet.
# Puts safecc and safec++ in ~/.local/bin (or $SAFEC_BIN).
set -eu

SAFEC_VERSION=${SAFEC_VERSION:-safe-c-v0.5.32}
export SAFEC_VERSION
PINNED=0.5.32

if command -v safec++ >/dev/null 2>&1; then
  have=$(safec++ --version 2>/dev/null | sed -n 's/.*Safe C \([0-9][0-9.]*\).*/\1/p' | head -1)
  if [ "$have" = "$PINNED" ]; then
    echo "Safe C $PINNED already on PATH"
    exit 0
  fi
fi

curl -fsSL https://raw.githubusercontent.com/safe-c-project/safe-c/main/clang/utils/safe-c/install.sh | sh

bindir=${SAFEC_BIN:-$HOME/.local/bin}
export PATH="$bindir:$PATH"
have=$(safec++ --version 2>/dev/null | sed -n 's/.*Safe C \([0-9][0-9.]*\).*/\1/p' | head -1)
if [ "$have" != "$PINNED" ]; then
  echo "expected Safe C $PINNED, got '${have:-missing}'" >&2
  exit 1
fi
echo "Safe C $PINNED ready"
