#!/bin/bash
# build-flatpak.sh - Build a Flatpak package for Cove
#
# Prerequisites:
#   sudo dnf install flatpak flatpak-builder  # Fedora/RHEL
#   sudo apt install flatpak flatpak-builder  # Debian/Ubuntu
#
#   flatpak remote-add --if-not-exists flathub https://flathub.org/repo/flathub.flatpakrepo
#   flatpak install flathub org.kde.Platform//6.10 org.kde.Sdk//6.10

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(dirname "$(dirname "$SCRIPT_DIR")")"
BUILD_DIR="${BUILD_DIR:-$PROJECT_DIR/build/flatpak}"
VERSION="${VERSION:-1.0.0}"

echo "========================================"
echo "Building Cove Flatpak v$VERSION"
echo "========================================"
echo ""

# Check for flatpak-builder
if ! command -v flatpak-builder &> /dev/null; then
    echo "Error: flatpak-builder not found"
    echo ""
    echo "Install on Fedora/RHEL:"
    echo "  sudo dnf install flatpak flatpak-builder"
    echo ""
    echo "Install on Debian/Ubuntu:"
    echo "  sudo apt install flatpak flatpak-builder"
    exit 1
fi

# Check for required runtime
RUNTIME_VERSION="6.10"
if ! flatpak info org.kde.Platform//$RUNTIME_VERSION &> /dev/null; then
    echo "Error: KDE Platform runtime $RUNTIME_VERSION not found"
    echo ""
    echo "Install with:"
    echo "  flatpak remote-add --if-not-exists flathub https://flathub.org/repo/flathub.flatpakrepo"
    echo "  flatpak install flathub org.kde.Platform//$RUNTIME_VERSION org.kde.Sdk//$RUNTIME_VERSION"
    exit 1
fi

# Compile translations first
echo "Compiling translations..."
if command -v lrelease-qt6 &> /dev/null; then
    LRELEASE="lrelease-qt6"
elif command -v lrelease6 &> /dev/null; then
    LRELEASE="lrelease6"
elif command -v lrelease &> /dev/null; then
    LRELEASE="lrelease"
else
    echo "Warning: lrelease not found, using pre-compiled translations if available"
    LRELEASE=""
fi

if [ -n "$LRELEASE" ]; then
    for ts in "$PROJECT_DIR/translations/"*.ts; do
        if [ -f "$ts" ]; then
            qm="${ts%.ts}.qm"
            echo "  Compiling $(basename "$ts")..."
            "$LRELEASE" "$ts" -qm "$qm" 2>/dev/null || true
        fi
    done
fi

# Create build directory
mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"

echo ""
echo "Building Flatpak (this may take a while on first run)..."
echo ""

# Build the Flatpak
flatpak-builder \
    --force-clean \
    --state-dir="$BUILD_DIR/.flatpak-builder" \
    --repo="$BUILD_DIR/repo" \
    "$BUILD_DIR/build" \
    "$SCRIPT_DIR/com.projecthax.Cove.yml"

echo ""
echo "Creating single-file bundle..."

# Create a single-file bundle for distribution
flatpak build-bundle \
    "$BUILD_DIR/repo" \
    "$BUILD_DIR/Cove-$VERSION.flatpak" \
    com.projecthax.Cove

echo ""
echo "========================================"
echo "Flatpak build complete!"
echo ""
echo "Bundle: $BUILD_DIR/Cove-$VERSION.flatpak"
echo "Repo:   $BUILD_DIR/repo"
echo "========================================"
echo ""
echo "To install the bundle:"
echo "  flatpak install --user $BUILD_DIR/Cove-$VERSION.flatpak"
echo ""
echo "Or install from the local repo:"
echo "  flatpak remote-add --user --no-gpg-verify cove-local $BUILD_DIR/repo"
echo "  flatpak install --user cove-local com.projecthax.Cove"
echo ""
echo "To run:"
echo "  flatpak run com.projecthax.Cove"
