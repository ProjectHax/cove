# Changelog

All notable changes to Cove are documented here. This project adheres to
[Semantic Versioning](https://semver.org).

## [Unreleased]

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
