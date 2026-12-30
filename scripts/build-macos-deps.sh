#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 ProjectHax LLC
#
# Build universal (arm64 + x86_64) static native dependencies for Cove on macOS
# (OpenSSL, libssh2, neon, nlohmann-json, and QtKeychain) into a single prefix.
# macOS ships universal libcurl, zlib, and libxml2 in the system SDK.
#
#   scripts/build-macos-deps.sh <prefix>
#
# Expects QT_ROOT_DIR (or Qt6_DIR) to point to a universal Qt 6 installation.
set -euo pipefail

PREFIX="${1:?usage: build-macos-deps.sh <prefix>}"
mkdir -p "$PREFIX"
PREFIX="$(cd "$PREFIX" && pwd)"

if [ -f "$PREFIX/.cove-macos-deps-ready" ]; then
  echo "==> Universal macOS dependencies already cached at $PREFIX"
  exit 0
fi

export MACOSX_DEPLOYMENT_TARGET="${MACOSX_DEPLOYMENT_TARGET:-13.0}"
SDKROOT="$(xcrun --sdk macosx --show-sdk-path)"
JOBS="$(sysctl -n hw.ncpu)"
WORK="$(mktemp -d "${RUNNER_TEMP:-/tmp}/cove-macos-deps.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT

OPENSSL_VER="3.5.0"
OPENSSL_SHA="344d0a79f1a9b08029b0744e2cc401a43f9c90acd1044d09a530b4885a8e9fc0"
LIBSSH2_VER="1.11.1"
NEON_VER="0.33.0"
NEON_SHA="659a5cc9cea05e6e7864094f1e13a77abbbdbab452f04d751a8c16a9447cf4b8"
QTKEYCHAIN_VER="0.14.3"
QTKEYCHAIN_SHA="a22c708f351431d8736a0ac5c562414f2b7bb919a6292cbca1ff7ac0849cb0a7"
JSON_VER="3.11.3"
JSON_SHA="0d8ef5af7f9794e3263480193c491549b2ba6cc74bb018906202ada498a79406"

fetch() {
  local url="$1" out="$2" sha="${3:-}"
  curl -fsSL -o "$out" "$url"
  if [ -n "$sha" ]; then
    echo "$sha  $out" | shasum -a 256 -c -
  fi
}

# 1. OpenSSL (universal static libssl.a + libcrypto.a)
echo "==> Building universal OpenSSL $OPENSSL_VER..."
fetch "https://github.com/openssl/openssl/releases/download/openssl-${OPENSSL_VER}/openssl-${OPENSSL_VER}.tar.gz" \
      "$WORK/openssl.tar.gz" "$OPENSSL_SHA"
mkdir -p "$WORK/openssl-arm64" "$WORK/openssl-x86_64" "$WORK/stage-arm64" "$WORK/stage-x86_64"
tar -xzf "$WORK/openssl.tar.gz" -C "$WORK/openssl-arm64" --strip-components=1
tar -xzf "$WORK/openssl.tar.gz" -C "$WORK/openssl-x86_64" --strip-components=1

(
  cd "$WORK/openssl-arm64"
  ./Configure darwin64-arm64-cc no-shared no-tests no-apps no-docs \
    --prefix="$WORK/stage-arm64" -mmacosx-version-min="$MACOSX_DEPLOYMENT_TARGET"
  make -j"$JOBS" build_libs
  make install_dev
)
(
  cd "$WORK/openssl-x86_64"
  ./Configure darwin64-x86_64-cc no-shared no-tests no-apps no-docs \
    --prefix="$WORK/stage-x86_64" -mmacosx-version-min="$MACOSX_DEPLOYMENT_TARGET"
  make -j"$JOBS" build_libs
  make install_dev
)

mkdir -p "$PREFIX/include" "$PREFIX/lib/pkgconfig"
cp -R "$WORK/stage-arm64/include/openssl" "$PREFIX/include/"
# Keep arch-specific configuration.h guarded by __arm64__ / __x86_64__.
cat > "$PREFIX/include/openssl/configuration.h" <<'EOF'
#if defined(__arm64__) || defined(__aarch64__)
#include "configuration-arm64.h"
#elif defined(__x86_64__)
#include "configuration-x86_64.h"
#else
#error "Unsupported macOS architecture"
#endif
EOF
cp "$WORK/stage-arm64/include/openssl/configuration.h" "$PREFIX/include/openssl/configuration-arm64.h"
cp "$WORK/stage-x86_64/include/openssl/configuration.h" "$PREFIX/include/openssl/configuration-x86_64.h"
lipo -create "$WORK/stage-arm64/lib/libssl.a" "$WORK/stage-x86_64/lib/libssl.a" -output "$PREFIX/lib/libssl.a"
lipo -create "$WORK/stage-arm64/lib/libcrypto.a" "$WORK/stage-x86_64/lib/libcrypto.a" -output "$PREFIX/lib/libcrypto.a"
for pc in "$WORK/stage-arm64/lib/pkgconfig"/*.pc; do
  sed "s|$WORK/stage-arm64|$PREFIX|g" "$pc" > "$PREFIX/lib/pkgconfig/$(basename "$pc")"
done

# 2. libssh2 (universal static libssh2.a via CMake)
echo "==> Building universal libssh2 $LIBSSH2_VER..."
fetch "https://github.com/libssh2/libssh2/releases/download/libssh2-${LIBSSH2_VER}/libssh2-${LIBSSH2_VER}.tar.gz" \
      "$WORK/libssh2.tar.gz"
mkdir -p "$WORK/libssh2"
tar -xzf "$WORK/libssh2.tar.gz" -C "$WORK/libssh2" --strip-components=1
cmake -S "$WORK/libssh2" -B "$WORK/libssh2-build" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="$PREFIX" \
  -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
  -DCMAKE_OSX_DEPLOYMENT_TARGET="$MACOSX_DEPLOYMENT_TARGET" \
  -DOPENSSL_ROOT_DIR="$PREFIX" \
  -DCRYPTO_BACKEND=OpenSSL \
  -DENABLE_ZLIB_COMPRESSION=ON \
  -DBUILD_SHARED_LIBS=OFF \
  -DBUILD_EXAMPLES=OFF \
  -DBUILD_TESTING=OFF
cmake --build "$WORK/libssh2-build"
cmake --install "$WORK/libssh2-build"

# 3. neon (universal static libneon.a for WebDAV)
echo "==> Building universal neon $NEON_VER..."
fetch "https://notroj.github.io/neon/neon-${NEON_VER}.tar.gz" "$WORK/neon.tar.gz" "$NEON_SHA"
mkdir -p "$WORK/neon-arm64" "$WORK/neon-x86_64" "$WORK/neon-stage-arm64" "$WORK/neon-stage-x86_64"
tar -xzf "$WORK/neon.tar.gz" -C "$WORK/neon-arm64" --strip-components=1
tar -xzf "$WORK/neon.tar.gz" -C "$WORK/neon-x86_64" --strip-components=1

for arch in arm64 x86_64; do
  host_triple="$( [ "$arch" = "arm64" ] && echo "aarch64-apple-darwin" || echo "x86_64-apple-darwin" )"
  (
    cd "$WORK/neon-$arch"
    PKG_CONFIG_PATH="$PREFIX/lib/pkgconfig" \
    CC="clang -arch $arch -isysroot $SDKROOT -mmacosx-version-min=$MACOSX_DEPLOYMENT_TARGET" \
    CPPFLAGS="-I$PREFIX/include -I$SDKROOT/usr/include/libxml2" \
    LDFLAGS="-L$PREFIX/lib -arch $arch -isysroot $SDKROOT -mmacosx-version-min=$MACOSX_DEPLOYMENT_TARGET" \
    LIBS="-lssl -lcrypto -lxml2 -lz" \
    ./configure --host="$host_triple" --prefix="$WORK/neon-stage-$arch" \
      --enable-static --disable-shared --with-ssl=openssl --with-libxml2 --without-gssapi --disable-nls
    make -j"$JOBS" -C src
    make install-lib install-headers install-config
  )
done
cp -R "$WORK/neon-stage-arm64/include/neon" "$PREFIX/include/"
lipo -create "$WORK/neon-stage-arm64/lib/libneon.a" "$WORK/neon-stage-x86_64/lib/libneon.a" -output "$PREFIX/lib/libneon.a"
sed "s|$WORK/neon-stage-arm64|$PREFIX|g" "$WORK/neon-stage-arm64/lib/pkgconfig/neon.pc" > "$PREFIX/lib/pkgconfig/neon.pc"

# 4. nlohmann-json (header-only)
echo "==> Installing nlohmann-json $JSON_VER..."
fetch "https://github.com/nlohmann/json/archive/refs/tags/v${JSON_VER}.tar.gz" "$WORK/json.tar.gz" "$JSON_SHA"
mkdir -p "$WORK/json"
tar -xzf "$WORK/json.tar.gz" -C "$WORK/json" --strip-components=1
cmake -S "$WORK/json" -B "$WORK/json-build" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
  -DCMAKE_INSTALL_PREFIX="$PREFIX" \
  -DJSON_BuildTests=OFF
cmake --install "$WORK/json-build"

# 5. QtKeychain (universal static against universal Qt 6)
echo "==> Building universal QtKeychain $QTKEYCHAIN_VER..."
fetch "https://github.com/frankosterfeld/qtkeychain/archive/refs/tags/${QTKEYCHAIN_VER}.tar.gz" \
      "$WORK/qtkeychain.tar.gz" "$QTKEYCHAIN_SHA"
mkdir -p "$WORK/qtkeychain"
tar -xzf "$WORK/qtkeychain.tar.gz" -C "$WORK/qtkeychain" --strip-components=1
cmake -S "$WORK/qtkeychain" -B "$WORK/qtkeychain-build" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
  -DCMAKE_INSTALL_PREFIX="$PREFIX" \
  -DCMAKE_PREFIX_PATH="${QT_ROOT_DIR:-${Qt6_DIR:-}}" \
  -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
  -DCMAKE_OSX_DEPLOYMENT_TARGET="$MACOSX_DEPLOYMENT_TARGET" \
  -DBUILD_WITH_QT6=ON \
  -DBUILD_SHARED_LIBS=OFF \
  -DBUILD_TRANSLATIONS=OFF
cmake --build "$WORK/qtkeychain-build"
cmake --install "$WORK/qtkeychain-build"

touch "$PREFIX/.cove-macos-deps-ready"
echo "==> Universal macOS dependencies ready in $PREFIX"
for lib in libssl.a libcrypto.a libssh2.a libneon.a; do
  lipo -info "$PREFIX/lib/$lib"
done
