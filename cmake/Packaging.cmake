# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 ProjectHax LLC

# Install rules and CPack (.deb, .rpm) configuration.
#
# Bundled builds (AppImage, Flatpak, macOS .app, Windows installer) are
# assembled by .github/workflows/release.yml with linuxdeploy / flatpak-builder
# / macdeployqt / windeployqt; this file describes what Cove itself installs.

include(GNUInstallDirs)

set(COVE_ICON_DIR "${PROJECT_SOURCE_DIR}/resources/icons")

# --- Install rules ------------------------------------------------------------
if(APPLE)
    install(TARGETS cove BUNDLE DESTINATION .)
elseif(WIN32)
    install(TARGETS cove RUNTIME DESTINATION .)
    install(FILES "${PROJECT_SOURCE_DIR}/LICENSE" "${PROJECT_SOURCE_DIR}/README.md"
            DESTINATION . OPTIONAL)
    # Bundle the MSVC runtime next to cove.exe so the per-user installer and
    # portable zip work without admin privileges or vc_redist.
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION .)
    set(CMAKE_INSTALL_UCRT_LIBRARIES TRUE)
    include(InstallRequiredSystemLibraries)
else()
    install(TARGETS cove RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
    install(FILES "${PROJECT_SOURCE_DIR}/packaging/cove.desktop"
            DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
    install(FILES "${PROJECT_SOURCE_DIR}/packaging/flatpak/com.projecthax.Cove.metainfo.xml"
            DESTINATION "${CMAKE_INSTALL_DATADIR}/metainfo")
    if(EXISTS "${COVE_ICON_DIR}/cove.svg")
        install(FILES "${COVE_ICON_DIR}/cove.svg"
                DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps")
    endif()
    foreach(size 16 24 32 48 64 128 256 512)
        set(png "${COVE_ICON_DIR}/cove-${size}.png")
        if(EXISTS "${png}")
            install(FILES "${png}"
                    DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps"
                    RENAME "cove.png")
        endif()
    endforeach()
    install(FILES "${PROJECT_SOURCE_DIR}/LICENSE" "${PROJECT_SOURCE_DIR}/README.md"
            DESTINATION "${CMAKE_INSTALL_DATADIR}/doc/cove" OPTIONAL)
endif()

# --- CPack (Linux: .deb, .rpm) ------------------------------------------------
if(APPLE OR WIN32)
    return()
endif()

set(CPACK_PACKAGE_NAME "cove")
set(CPACK_PACKAGE_VENDOR "ProjectHax LLC")
set(CPACK_PACKAGE_CONTACT "ProjectHax LLC")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "${PROJECT_DESCRIPTION}")
set(CPACK_PACKAGE_DESCRIPTION
    "Cove is a modern multi-protocol file transfer client built with Qt 6. \
It provides a dual-pane workspace with tabbed remote sessions, a bookmark \
sidebar, a resumable transfer queue with bandwidth limiting, SSH key and \
system keyring support, and support for SFTP, SCP, FTP, FTPS, S3, WebDAV, \
and WebDAVS.")
set(CPACK_PACKAGE_HOMEPAGE_URL "${PROJECT_HOMEPAGE_URL}")
set(CPACK_RESOURCE_FILE_LICENSE "${PROJECT_SOURCE_DIR}/LICENSE")
set(CPACK_STRIP_FILES ON)
set(CPACK_PACKAGE_INSTALL_DIRECTORY "cove")
set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
set(CPACK_GENERATOR "DEB;RPM")

# .deb -------------------------------------------------------------------------
# dpkg-shlibdeps resolves directly linked libraries (Qt6, libcurl, libssh2,
# neon, qt6keychain, OpenSSL, libwayland-client). Runtime Qt plugins that are
# loaded dynamically (platform plugins, Wayland, SVG icon/image plugins) are
# declared explicitly and verified in CI inside a clean ubuntu:24.04 container.
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "ProjectHax LLC")
set(CPACK_DEBIAN_PACKAGE_SECTION "net")
set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_PACKAGE_DEPENDS "qt6-qpa-plugins, qt6-wayland, libqt6svg6")
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "qt6-svg-plugins")

# .rpm -------------------------------------------------------------------------
set(CPACK_RPM_FILE_NAME RPM-DEFAULT)
set(CPACK_RPM_PACKAGE_LICENSE "GPL-3.0-or-later")
set(CPACK_RPM_PACKAGE_GROUP "Applications/Internet")
set(CPACK_RPM_PACKAGE_URL "${PROJECT_HOMEPAGE_URL}")
set(CPACK_RPM_PACKAGE_AUTOREQ ON)
set(CPACK_RPM_PACKAGE_REQUIRES "qt6-qtsvg, qt6-qtwayland")
set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION
    /usr/share/applications
    /usr/share/metainfo
    /usr/share/icons
    /usr/share/icons/hicolor
    /usr/share/icons/hicolor/scalable
    /usr/share/icons/hicolor/scalable/apps
    /usr/share/doc)
foreach(size 16 24 32 48 64 128 256 512)
    list(APPEND CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION
        /usr/share/icons/hicolor/${size}x${size}
        /usr/share/icons/hicolor/${size}x${size}/apps)
endforeach()

include(CPack)
