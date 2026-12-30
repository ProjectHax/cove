#!/bin/bash
# build-deb.sh - Build Debian/Ubuntu .deb packages using fpm
# Works on any Linux system (RHEL, Fedora, etc.)
#
# Prerequisites:
#   sudo dnf install ruby ruby-devel gcc make rpm-build  # RHEL/Fedora
#   gem install fpm

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(dirname "$(dirname "$SCRIPT_DIR")")"
BUILD_DIR="${BUILD_DIR:-$PROJECT_DIR/build}"
VERSION="${VERSION:-1.0.0}"
ARCH="${ARCH:-amd64}"

echo "========================================"
echo "Building Cove .deb v$VERSION"
echo "========================================"
echo ""

# Check for fpm
if ! command -v fpm &> /dev/null; then
    echo "Error: fpm not found"
    echo ""
    echo "Install fpm on RHEL/Fedora:"
    echo "  sudo dnf install ruby ruby-devel gcc make rpm-build"
    echo "  gem install fpm"
    echo ""
    echo "Or with sudo:"
    echo "  sudo gem install fpm"
    exit 1
fi

# Check build exists
if [ ! -f "$BUILD_DIR/cove" ]; then
    echo "Error: Build not found at $BUILD_DIR/cove"
    echo "Run 'cmake --build build' first"
    exit 1
fi

# Create staging directory
STAGING="$BUILD_DIR/deb-staging"
rm -rf "$STAGING"
mkdir -p "$STAGING/usr/bin"
mkdir -p "$STAGING/usr/share/applications"
mkdir -p "$STAGING/usr/share/icons/hicolor/scalable/apps"
mkdir -p "$STAGING/usr/share/cove/translations"

echo "Staging files..."

# Copy binary
cp "$BUILD_DIR/cove" "$STAGING/usr/bin/"
chmod 755 "$STAGING/usr/bin/cove"

# Copy desktop file
cp "$PROJECT_DIR/packaging/cove.desktop" "$STAGING/usr/share/applications/"

# Copy icon
cp "$PROJECT_DIR/resources/icons/cove.svg" "$STAGING/usr/share/icons/hicolor/scalable/apps/"

# Copy translations if available
if ls "$PROJECT_DIR/translations/"*.qm 1> /dev/null 2>&1; then
    cp "$PROJECT_DIR/translations/"*.qm "$STAGING/usr/share/cove/translations/"
fi

echo "Building .deb with fpm..."

cd "$BUILD_DIR"

# Build the .deb package
fpm -s dir -t deb \
    --name cove \
    --version "$VERSION" \
    --iteration 1 \
    --architecture "$ARCH" \
    --description "Multi-Protocol File Transfer Client - SFTP, FTP, S3, WebDAV" \
    --url "https://github.com/projecthax/cove" \
    --maintainer "ProjectHax LLC <ryan@projecthax.com>" \
    --license "GPL-3.0-or-later" \
    --category "net" \
    --depends "libqt6core6 | qt6-base-abi-6" \
    --depends "libqt6gui6 | qt6-base-abi-6" \
    --depends "libqt6widgets6 | qt6-base-abi-6" \
    --depends "libqt6network6 | qt6-base-abi-6" \
    --depends "libqt6dbus6 | qt6-base-abi-6" \
    --depends "libcurl4" \
    --depends "libssh2-1" \
    --depends "libneon27" \
    --depends "libqt6keychain1" \
    --depends "libsecret-1-0" \
    --deb-priority optional \
    --deb-compression xz \
    --force \
    -C "$STAGING" \
    usr

# Clean up staging
rm -rf "$STAGING"

echo ""
echo "========================================"
echo ".deb package created successfully!"
echo "Output: $BUILD_DIR/cove_${VERSION}-1_${ARCH}.deb"
echo "========================================"
echo ""
echo "Install on Debian/Ubuntu with:"
echo "  sudo apt install ./cove_${VERSION}-1_${ARCH}.deb"
