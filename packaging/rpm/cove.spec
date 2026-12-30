Name:           cove
Version:        1.0.0
Release:        1%{?dist}
Summary:        Multi-Protocol File Transfer Client

License:        GPL-3.0-or-later
URL:            https://github.com/projecthax/cove
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  cmake >= 3.25
BuildRequires:  gcc-c++
BuildRequires:  ninja-build
BuildRequires:  qt6-qtbase-devel >= 6.4
BuildRequires:  qt6-qtbase-private-devel
BuildRequires:  qt6-linguist
BuildRequires:  pkgconfig(libcurl)
BuildRequires:  pkgconfig(libssh2)
BuildRequires:  pkgconfig(neon)
BuildRequires:  pkgconfig(openssl)
BuildRequires:  qtkeychain-qt6-devel
BuildRequires:  nlohmann-json-devel
BuildRequires:  libsecret-devel
BuildRequires:  desktop-file-utils

Requires:       qt6-qtbase
Requires:       qt6-qtwayland
Requires:       libcurl
Requires:       libssh2
Requires:       neon
Requires:       openssl-libs
Requires:       libsecret

%description
Cove is a modern multi-protocol file transfer client built with Qt6.
It supports SFTP, SCP, FTP, FTPS, S3, and WebDAV protocols with a
dual-pane interface, drag-and-drop transfers, bookmarks, and secure
credential storage via system keyring integration.

Features:
- Multi-protocol support: SFTP, SCP, FTP, FTPS, S3, WebDAV, WebDAVS
- Dual-pane local and remote file browser
- Drag-and-drop file transfers
- Transfer queue with pause, resume, and cancel
- Bookmark management with folder organization
- Bandwidth limiting for uploads and downloads
- SSH key authentication support
- Secure credential storage via QtKeychain
- Multi-language support

%prep
%autosetup -n %{name}-%{version}

%build
%cmake -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTS=OFF
%cmake_build

%install
%cmake_install

# Install desktop file
install -Dm644 packaging/cove.desktop %{buildroot}%{_datadir}/applications/cove.desktop
desktop-file-validate %{buildroot}%{_datadir}/applications/cove.desktop

# Install icon
install -Dm644 resources/icons/cove.svg %{buildroot}%{_datadir}/icons/hicolor/scalable/apps/cove.svg

# Install translations
install -d %{buildroot}%{_datadir}/cove/translations
install -m644 translations/*.qm %{buildroot}%{_datadir}/cove/translations/ 2>/dev/null || true

%files
%license LICENSE
%doc README.md
%{_bindir}/cove
%{_datadir}/applications/cove.desktop
%{_datadir}/icons/hicolor/scalable/apps/cove.svg
%{_datadir}/cove/

%changelog
* Mon Feb 03 2026 ProjectHax LLC <ryan@projecthax.com> - 1.0.0-1
- Initial package release
