#!/bin/bash
# update-sources.sh - Extract translatable strings from source code
# Run this after adding/modifying translatable strings

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"

cd "$PROJECT_DIR"

# Find lupdate
if [ -z "${LUPDATE:-}" ]; then
    LUPDATE="$(command -v lupdate-qt6 2>/dev/null || command -v lupdate6 2>/dev/null || command -v lupdate 2>/dev/null || echo "")"
fi

if [ -z "$LUPDATE" ] || [ ! -x "$LUPDATE" ]; then
    echo "Error: lupdate not found. Please install Qt6 linguist tools."
    echo "Set LUPDATE environment variable to specify the path."
    exit 1
fi

echo "Using lupdate: $LUPDATE"
echo "Extracting translatable strings from source code..."

LANGUAGES="en es fr de it pt ru zh_CN zh_TW ja ko ar nl pl tr"

for lang in $LANGUAGES; do
    echo "  Updating cove_$lang.ts..."
    "$LUPDATE" -no-obsolete -source-language en -target-language "$lang" src -ts "translations/cove_$lang.ts" 2>/dev/null
done

echo ""
echo "Done! Translation files updated."
echo "Run scripts/translate-language.sh <lang> to translate a specific language."
echo "Run scripts/translate-all.sh to translate all languages."
