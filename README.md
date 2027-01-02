<p align="center">
  <img src="resources/icons/cove-256.png" alt="Cove" width="96" height="96">
</p>

<h1 align="center">Cove</h1>

<p align="center">
  A native multi-protocol file transfer client for Linux, macOS, and Windows.<br>
  Connect over SFTP, SCP, FTP, FTPS, S3, and WebDAV in a clean dual-pane workspace.
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Qt-6.4%2B-41CD52?logo=qt&logoColor=white" alt="Qt 6.4+">
  <img src="https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white" alt="C++20">
  <img src="https://img.shields.io/badge/Platform-Linux%20%7C%20macOS%20%7C%20Windows-5B96FF" alt="Linux | macOS | Windows">
  <img src="https://img.shields.io/badge/License-GPLv3-blue" alt="GPLv3 License">
</p>

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: light)" srcset="docs/screenshots/main-light.png">
    <img src="docs/screenshots/main-dark.png" alt="Cove main dual-pane workspace showing bookmarks sidebar, local files, and an active remote session" width="900">
  </picture>
</p>

Cove is a native **Qt 6 / C++20** desktop application for **Linux, macOS, and
Windows** (x86_64 and arm64). It pairs a clean, modern dual-pane browser with
multi-tab remote sessions, a collapsible transfer drawer, folder-organized
bookmarks, and OS keyring credential storage.

## Screenshots

| | |
|---|---|
| ![Expanded transfer drawer with completed, active, and pending transfers](docs/screenshots/transfers-dark.png) | ![Quick-Connect hub with URL bar and saved server cards](docs/screenshots/quick-connect-dark.png) |
| **Transfer queue drawer**: live progress, speed, status filters, pause/resume/retry, and bandwidth limits | **Quick-Connect hub**: jump straight to any URL or launch saved bookmarks in one click |
| ![Settings dialog in dark mode showing Appearance and title bar options](docs/screenshots/settings-dark.png) | ![Connection dialog in dark mode](docs/screenshots/connect-dark.png) |
| **Settings**: theme, DPI-aware chrome, browsing, transfers, and protocol defaults ([light mode](docs/screenshots/settings-light.png)) | **Connect dialog**: configure SFTP, SCP, FTP, FTPS, S3, or WebDAV and save to bookmarks |

The data in these screenshots is simulated. `scripts/screenshots.py` renders
them again against a local in-memory demo server without touching your
settings, bookmarks, files, or keychain.

## Features

- **Seven transfer protocols**
  - **SFTP & SCP** (via libssh2): password, private key file, and SSH agent
    authentication, host key verification, and remote Unix permission
    (`chmod`/`chown`) editing.
  - **FTP & FTPS** (via libcurl): explicit and implicit TLS with configurable
    passive mode.
  - **Amazon S3 & S3-compatible storage**: AWS S3, Cloudflare R2, Backblaze B2,
    DigitalOcean Spaces, Wasabi, MinIO, and Google Cloud Storage — with
    multi-bucket browsing and S3 ACL editing.
  - **WebDAV & WebDAVS** (via libneon): secure HTTP/HTTPS remote directories.
- **Modern dual-pane workspace**
  - Browse your local computer beside multiple concurrent remote server tabs
    (`Ctrl+T` / `Ctrl+W`), or hide the local pane (`Ctrl+Shift+L`) or bookmark
    sidebar (`Ctrl+Shift+B`) whenever you want more room.
  - Clickable breadcrumb path bars with inline editing, live filename
    filtering, hidden-file toggle (`Ctrl+H`), and drag-and-drop uploads and
    downloads.
  - Picks up where you left off: the last local folder, the last folder on each
    server, and your open bookmark tabs are saved as you go and restored on the
    next launch.
  - **Quick-Connect hub**: paste a URL (`sftp://`, `scp://`, `ftp://`,
    `ftps://`, `s3://`, `webdav://`, `webdavs://`) or click a saved server
    card to connect immediately.
- **Bookmarks & migration**
  - Organize connections into collapsible folders with protocol badges, live
    active-session indicators, and instant search.
  - Bookmark folders on your own computer too: star the current local folder
    (`Ctrl+Shift+D`) and jump the local pane back to it from the sidebar.
  - Import and export JSON bookmark bundles, or import directly from
    FileZilla (`sitemanager.xml`).
- **Transfer queue**
  - Collapsible bottom drawer (`Ctrl+J`) with All / Active / Failed filters,
    pause, resume, retry, and cancel controls.
  - Configurable concurrency (1–10 workers), transfer buffer size, shared
    bandwidth cap, timestamp and POSIX permission preservation, and optional
    auto-clear of completed items.
- **Native appearance & DPI-aware chrome**
  - Automatic light and dark theme detection (xdg-desktop-portal, KDE,
    GNOME/GTK, XFCE, macOS, Windows) with manual override.
  - DPI-aware integrated frameless title bar on Linux (aware of Wayland
    server-side decorations) plus an optional system title bar mode.
- **Secrets stay in the OS keyring**
  - Saved passwords and S3 secret keys are stored in the system keyring
    (GNOME Keyring / KWallet via Secret Service, macOS Keychain, or Windows
    Credential Manager) using QtKeychain — never written in plaintext to
    `bookmarks.json`.

## Install

Download a release package from [Releases](https://github.com/ProjectHax/cove/releases):

- **Linux** (x86_64 and aarch64)
  - `.deb` for Ubuntu 24.04+ and Debian 13+.
  - `.rpm` for Fedora 40+ and RHEL 10+.
  - `.AppImage` or `.flatpak` (with bundled Qt 6.10) for any other distribution.
- **macOS** (universal — Apple Silicon and Intel, macOS 13+): `.dmg` or `.zip`.
- **Windows** (x86_64 and arm64, Windows 10+): per-user installer
  (`-setup.exe`, no admin rights needed) or portable `.zip`.

## Command-line options

```sh
cove --connect sftp://user@host:22/var/www   # Connect to a URL on startup
cove --bookmark "Web Cluster 01"             # Open a saved bookmark (server or local folder)
cove --config-dir /path/to/profile           # Keep config, bookmarks, and cache in one folder
cove --theme dark                            # Override theme (system, light, dark)
cove --titlebar system                       # Override title bar mode (auto, integrated, system)
cove --debug                                 # Enable verbose debug logging
```

## Where Cove keeps its files

| | Linux | macOS | Windows |
|---|---|---|---|
| Settings (`cove.conf`) | `~/.config/cove` | `~/Library/Preferences/Cove` | `%LOCALAPPDATA%\Cove\Cove` |
| Bookmarks (`bookmarks.json`) | `~/.local/share/cove` | `~/Library/Application Support/Cove` | `%APPDATA%\Cove\Cove` |
| Cache (`session.json`, `cove.log`) | `~/.cache/cove` | `~/Library/Caches/Cove` | `%LOCALAPPDATA%\Cove\Cove\cache` |

Passwords and S3 secret keys are kept in the OS keychain, never in these
files. Pass `--config-dir <dir>` to store settings, bookmarks, and cache in a
single folder instead.

## Build from source

You need:

- **CMake 3.25+** and a **C++20** compiler (GCC, Clang, or MSVC)
- **Qt 6.4+** (`Core`, `Widgets`, `Network`, `Concurrent`, `Svg`, `DBus` on Linux, `Test` for unit tests, and `LinguistTools`)
- **libcurl**, **libssh2**, **OpenSSL**, **QtKeychain (Qt 6)**, **nlohmann/json**, and optionally **libneon** (WebDAV) and **wayland-client** (Linux SSD detection)

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

Use `cmake --preset release` for an optimized build without tests, or open
`cove.pro` in Qt Creator to build with `qmake6`.

### Platform dependencies

<details>
<summary><strong>Ubuntu 24.04+ / Debian 13+</strong></summary>

```sh
sudo apt-get install -y g++ cmake ninja-build pkg-config \
  qt6-base-dev qt6-svg-dev qt6-tools-dev qt6-l10n-tools libqt6svg6 qt6-qpa-plugins libgl-dev \
  libcurl4-openssl-dev libssh2-1-dev libneon27-dev \
  qtkeychain-qt6-dev nlohmann-json3-dev \
  libssl-dev libsecret-1-dev libwayland-dev
```
</details>

<details>
<summary><strong>Fedora 40+ / RHEL 10+</strong></summary>

```sh
sudo dnf install -y gcc-c++ cmake ninja-build pkgconf-pkg-config \
  qt6-qtbase-devel qt6-qttools-devel qt6-linguist qt6-qtsvg-devel \
  libcurl-devel libssh2-devel neon-devel \
  qtkeychain-qt6-devel json-devel \
  openssl-devel libsecret-devel wayland-devel
```
</details>

<details>
<summary><strong>Arch Linux</strong></summary>

```sh
sudo pacman -S cmake gcc ninja pkgconf \
  qt6-base qt6-svg qt6-tools qt6-wayland \
  curl libssh2 neon qtkeychain-qt6 nlohmann-json \
  openssl libsecret wayland
```
</details>

<details>
<summary><strong>macOS (Homebrew)</strong></summary>

```sh
brew install cmake ninja qt curl libssh2 openssl@3 neon qtkeychain nlohmann-json
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH="$(brew --prefix);$(brew --prefix qt);$(brew --prefix curl);$(brew --prefix openssl@3)"
cmake --build build
```
</details>

<details>
<summary><strong>Windows (MSVC + vcpkg)</strong></summary>

```powershell
vcpkg install curl libssh2 openssl nlohmann-json --triplet x64-windows
# Build QtKeychain against Qt 6, then configure Cove:
cmake --preset release `
  -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" `
  -DCMAKE_PREFIX_PATH="$env:QT_ROOT_DIR;C:/qtkeychain-install"
cmake --build --preset release
```
</details>

`.github/workflows/ci.yml` and `.github/workflows/release.yml` have the exact
dependency lists and build steps used in CI.

## Tests & security checks

```sh
# Unit tests (run offscreen on headless systems)
QT_QPA_PLATFORM=offscreen ctest --preset dev

# Secret scanning: full git history plus the working tree
scripts/secret-scan.sh

# Block commits that would add a secret (once per clone)
scripts/install-git-hooks.sh
```

Secret scanning uses [betterleaks](https://github.com/betterleaks/betterleaks)
with the rules in `.betterleaks.toml`, the same configuration CI and release
builds enforce. `scripts/secret-scan.sh` also takes `staged`, `tree`, or
`history` to scan just one of those. The pre-commit hook scans only what is
staged, so it adds well under a second to a commit; if betterleaks is not
installed it warns and lets the commit through. Findings are always redacted
in the output.

## Translations

UI catalogs live in `translations/cove_<lang>.ts` and are compiled to `.qm`
files automatically during CMake builds. Helper scripts live under `scripts/`:

```sh
./scripts/update-sources.sh       # Extract updated UI strings with lupdate
./scripts/compile-translations.sh # Compile .ts catalogs to .qm
```

## License

Copyright (C) 2026 ProjectHax LLC.

Cove is free software, released under the [GNU General Public License v3.0 or later](LICENSE) (`GPL-3.0-or-later`).

## Acknowledgements

| Library | Role | License |
|---|---|---|
| [Qt 6](https://www.qt.io/) | Cross-platform UI and core framework | LGPL v3 / Commercial |
| [libssh2](https://libssh2.org/) | SFTP and SCP transport | BSD-3-Clause |
| [libcurl](https://curl.se/libcurl/) | FTP, FTPS, and S3 HTTP transport | curl (MIT/X-style) |
| [OpenSSL](https://www.openssl.org/) | TLS and cryptography | Apache-2.0 |
| [Neon](https://notroj.github.io/neon/) | WebDAV / WebDAVS client | LGPL v2+ |
| [QtKeychain](https://github.com/frankosterfeld/qtkeychain) | OS keychain credential storage | BSD-3-Clause |
| [nlohmann/json](https://github.com/nlohmann/json) | JSON parsing and serialization | MIT |
| [libsecret](https://wiki.gnome.org/Projects/Libsecret) | Linux Secret Service D-Bus backend | LGPL v2.1+ |
