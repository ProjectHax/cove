#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 ProjectHax LLC
#
# Point this clone at the tracked hooks in scripts/git-hooks (currently a
# pre-commit secret scan). Only changes this clone's .git/config.
#
#   scripts/install-git-hooks.sh              # enable
#   scripts/install-git-hooks.sh --uninstall  # go back to .git/hooks
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$repo_root"

if [ "${1:-}" = "--uninstall" ]; then
    git config --local --unset core.hooksPath || true
    echo "Git hooks reset to the default .git/hooks."
    exit 0
fi

existing="$(git config --local --get core.hooksPath || true)"
if [ -n "$existing" ] && [ "$existing" != "scripts/git-hooks" ]; then
    echo "core.hooksPath is already set to '$existing'; not changing it." >&2
    echo "Unset it first, or call scripts/git-hooks/pre-commit from your own hook." >&2
    exit 1
fi

git config --local core.hooksPath scripts/git-hooks
echo "Git hooks enabled from scripts/git-hooks (pre-commit secret scan)."
if ! command -v betterleaks >/dev/null 2>&1; then
    echo "Note: betterleaks is not installed, so the hook will only warn until it is:"
    echo "  https://github.com/betterleaks/betterleaks/releases"
fi
