#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 ProjectHax LLC
#
# Scan Cove for committed secrets with betterleaks, using the same
# .betterleaks.toml as CI (.github/workflows/ci.yml).
#
#   scripts/secret-scan.sh            # history + working tree (default: all)
#   scripts/secret-scan.sh staged     # only what is staged for the next commit
#   scripts/secret-scan.sh tree       # tracked and untracked (not ignored) files
#   scripts/secret-scan.sh history    # full git history, exactly as CI runs it
#
# Exits 1 if a secret is found. Findings are always redacted in the output.
# Set BETTERLEAKS to use a specific binary. The pre-commit hook in
# scripts/git-hooks sets SECRET_SCAN_OPTIONAL=1 so a missing betterleaks
# warns instead of blocking the commit (CI still enforces the scan).
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$repo_root"

mode="${1:-all}"
case "$mode" in
    all|staged|tree|history) ;;
    -h|--help)
        sed -n '5,16p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
        exit 0
        ;;
    *)
        echo "Usage: scripts/secret-scan.sh [all|staged|tree|history]" >&2
        exit 2
        ;;
esac

betterleaks="${BETTERLEAKS:-$(command -v betterleaks 2>/dev/null || true)}"
if [ -z "$betterleaks" ] || [ ! -x "$betterleaks" ]; then
    echo "betterleaks not found: install it from https://github.com/betterleaks/betterleaks/releases" >&2
    echo "or set BETTERLEAKS to its path." >&2
    if [ "${SECRET_SCAN_OPTIONAL:-0}" = "1" ]; then
        echo "Skipping the local secret scan; CI will still run it." >&2
        exit 0
    fi
    exit 127
fi

common=(--config .betterleaks.toml --redact --no-banner --verbose --exit-code 1)

scan_staged() {
    "$betterleaks" git --pre-commit --staged "${common[@]}" .
}

scan_history() {
    "$betterleaks" git "${common[@]}" .
}

# Working tree as git sees it: tracked files plus untracked ones that are not
# ignored, so build output, caches, ignored .env files, and .git itself are
# never scanned. The files are scanned from a temporary snapshot because
# betterleaks is far slower when handed hundreds of individual paths.
scan_tree() {
    local snapshot
    snapshot="$(mktemp -d)"
    (
        trap 'rm -rf "$snapshot"' EXIT
        mkdir "$snapshot/tree"
        while IFS= read -r -d '' f; do
            if [ -f "$f" ]; then
                printf '%s\0' "$f"
            fi
        done < <(git ls-files -z --cached --others --exclude-standard) > "$snapshot/files"
        if [ ! -s "$snapshot/files" ]; then
            exit 0
        fi
        tar -cf - --null -T "$snapshot/files" | tar -xf - -C "$snapshot/tree"
        cd "$snapshot/tree"
        "$betterleaks" dir --config "$repo_root/.betterleaks.toml" --redact --no-banner --verbose --exit-code 1 .
    )
}

status=0
case "$mode" in
    staged)  scan_staged  || status=$? ;;
    tree)    scan_tree    || status=$? ;;
    history) scan_history || status=$? ;;
    all)
        scan_history || status=$?
        scan_tree    || status=$?
        ;;
esac

if [ "$status" -ne 0 ]; then
    echo "" >&2
    echo "Secret scan failed. Remove the secret (and rotate it if it was ever pushed)." >&2
    echo "For a confirmed false positive, allowlist it in .betterleaks.toml." >&2
    exit 1
fi
