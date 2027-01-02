# Changelog

All notable changes to Cove are documented here. This project adheres to
[Semantic Versioning](https://semver.org).

## [Unreleased]

### Added
- **Local folder bookmarks.** Bookmark any folder on this computer and jump the
  local pane back to it from the bookmark sidebar. Add one with the new star
  button in the local pane header, `Ctrl+Shift+D`, the local pane's right-click
  menu (for the current folder or a selected folder), or the new **Local
  Folder** page in the bookmark dialog. Local bookmarks can be renamed, filed
  into bookmark folders, filtered, imported and exported like server bookmarks,
  and opened from the command line with `--bookmark <name>`.

### Changed
- The last local folder, last remote folders, and open bookmark tabs are now
  saved shortly after every change instead of only when the window closes, so
  the next launch picks up where you left off even after a crash or forced
  quit.
- Tabs whose bookmark does not store its password are now reopened at launch
  too: Cove asks for the password (naming the bookmark) instead of silently
  leaving the tab closed. Cancelling the prompt leaves that tab closed.

### Fixed
- Open bookmark tabs were never reopened on the next launch: the tab list was
  overwritten with an empty one while the app shut down.

## [0.1.0] - 2026-12-30

### Added
- **First release.** Cove is a native Qt 6 / C++20 multi-protocol file transfer
  client for Linux, macOS, and Windows (x86_64 and arm64).
- **Protocols**:
  - **SFTP & SCP** (via libssh2): password, private key file, and SSH agent
    authentication, host key verification, and remote Unix permission
    (`chmod` / `chown`) editing.
  - **FTP & FTPS** (via libcurl): explicit and implicit TLS with configurable
    passive mode.
  - **Amazon S3 & S3-compatible storage**: 18 built-in provider presets (AWS S3,
    Cloudflare R2, Backblaze B2, DigitalOcean Spaces, Wasabi, MinIO, Google
    Cloud Storage, and more), multi-bucket browsing, and S3 ACL editing.
  - **WebDAV & WebDAVS** (via libneon): HTTP/HTTPS remote directory browsing
    and transfers.
- **Workspace & browsing**:
  - Dual-pane local and multi-tab remote file browser with toggleable local
    pane and bookmark sidebar.
  - Quick-Connect hub supporting direct protocol URLs and one-click saved
    server cards.
  - Clickable breadcrumb path bars with inline path editing, live filename
    filtering, hidden-file toggle, and drag-and-drop uploads and downloads.
- **Bookmarks & credential storage**:
  - Folder-organized bookmark sidebar with protocol badges, live active-session
    indicators, JSON import/export, and FileZilla (`sitemanager.xml`) import.
  - Passwords and S3 secret keys stored securely in the OS keychain via
    QtKeychain (Secret Service on Linux, macOS Keychain, Windows Credential
    Manager).
- **Transfer queue**:
  - Collapsible bottom transfer drawer with live progress, speed, All / Active /
    Failed filters, pause/resume/retry/cancel, configurable worker concurrency,
    shared bandwidth limiting, and timestamp/permission preservation.
- **Appearance & chrome**:
  - Automatic light/dark theme detection with manual override and DPI-aware
    integrated title bar on Linux (Wayland SSD-aware) alongside an optional
    system title bar mode.
- **Packages**:
  - **Linux** (x86_64 and aarch64): `.deb`, `.rpm`, `.AppImage`, and `.flatpak`.
  - **macOS** (universal — Apple Silicon and Intel): signed and notarized
    `.dmg` and `.zip`.
  - **Windows** (x86_64 and arm64): signed per-user installer (`-setup.exe`)
    and portable `.zip`.
