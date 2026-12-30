#-------------------------------------------------
# Cove - Multi-Protocol File Transfer Client
# Qt Project File for qmake / Qt Creator
#-------------------------------------------------

QT += core gui widgets network concurrent svg
unix:!macx: QT += dbus

CONFIG += c++20
!macx: CONFIG -= app_bundle

TARGET = cove
TEMPLATE = app

VERSION = 0.1.0

# Application info
DEFINES += \
    APP_NAME=\\\"Cove\\\" \
    APP_VERSION=\\\"$$VERSION\\\"

# Include paths
INCLUDEPATH += src

# Compiler warnings
QMAKE_CXXFLAGS += -Wall -Wextra -Wpedantic

#-------------------------------------------------
# Sources
#-------------------------------------------------

SOURCES += \
    # Application
    src/main.cpp \
    src/app/Application.cpp \
    # Core
    src/core/config/Config.cpp \
    src/core/config/SessionStore.cpp \
    src/core/models/FileItem.cpp \
    src/core/models/Bookmark.cpp \
    src/core/models/TransferItem.cpp \
    src/core/models/Connection.cpp \
    src/core/utils/SystemAppearance.cpp \
    src/core/utils/ThemeManager.cpp \
    src/core/S3Acl.cpp \
    # Protocol
    src/protocol/IProtocolHandler.cpp \
    src/protocol/ProtocolFactory.cpp \
    src/protocol/handlers/CurlInit.cpp \
    src/protocol/handlers/FtpHandler.cpp \
    src/protocol/handlers/FtpsHandler.cpp \
    src/protocol/handlers/SftpHandler.cpp \
    src/protocol/handlers/ScpHandler.cpp \
    src/protocol/handlers/S3Handler.cpp \
    src/protocol/handlers/WebDavHandler.cpp \
    src/protocol/ssh/SshSession.cpp \
    src/protocol/ssh/SshChannel.cpp \
    src/protocol/ssh/SshKeyAuth.cpp \
    # Managers
    src/managers/ConnectionManager.cpp \
    src/managers/TransferManager.cpp \
    src/managers/BookmarkManager.cpp \
    src/managers/CredentialManager.cpp \
    # Transfer
    src/transfer/TransferQueue.cpp \
    src/transfer/TransferWorker.cpp \
    src/transfer/BandwidthLimiter.cpp \
    # UI
    src/ui/MainWindow.cpp \
    src/ui/theme/IconProvider.cpp \
    src/ui/chrome/WindowChrome.cpp \
    src/ui/chrome/TitleBar.cpp \
    src/ui/chrome/Dialogs.cpp \
    src/ui/chrome/HeaderFit.cpp \
    src/ui/widgets/BreadcrumbBar.cpp \
    src/ui/widgets/QuickConnectHub.cpp \
    src/ui/widgets/RemoteSessionTabs.cpp \
    src/ui/widgets/StatusTransferBar.cpp \
    src/ui/widgets/SettingsDialog.cpp \
    src/ui/widgets/AboutDialog.cpp \
    src/ui/widgets/FileBrowserPane.cpp \
    src/ui/widgets/TransferQueueWidget.cpp \
    src/ui/widgets/BookmarkSidebar.cpp \
    src/ui/widgets/ConnectionDialog.cpp \
    src/ui/widgets/BookmarkDialog.cpp \
    src/ui/widgets/FilePropertiesDialog.cpp \
    src/ui/widgets/UnixPermissionsWidget.cpp \
    src/ui/widgets/S3AclWidget.cpp \
    src/ui/models/FileSystemModel.cpp \
    src/ui/models/RemoteFileModel.cpp \
    src/ui/models/FileSortFilterProxyModel.cpp \
    src/ui/models/TransferQueueModel.cpp \
    src/ui/models/BookmarkModel.cpp \
    src/ui/delegates/FileItemDelegate.cpp \
    src/ui/delegates/TransferItemDelegate.cpp \
    src/ui/delegates/BookmarkDelegate.cpp

#-------------------------------------------------
# Headers
#-------------------------------------------------

HEADERS += \
    # Application
    src/app/Application.hpp \
    # Core
    src/core/Types.hpp \
    src/core/Result.hpp \
    src/core/config/Config.hpp \
    src/core/config/SessionStore.hpp \
    src/core/models/FileItem.hpp \
    src/core/models/Bookmark.hpp \
    src/core/models/TransferItem.hpp \
    src/core/models/Connection.hpp \
    src/core/utils/SystemAppearance.hpp \
    src/core/utils/ThemeManager.hpp \
    src/core/utils/SafePath.hpp \
    src/core/utils/MimeType.hpp \
    src/core/utils/S3Providers.hpp \
    src/core/S3Acl.hpp \
    # Protocol
    src/protocol/IProtocolHandler.hpp \
    src/protocol/ProtocolTypes.hpp \
    src/protocol/ProtocolFactory.hpp \
    src/protocol/handlers/CurlInit.hpp \
    src/protocol/handlers/FtpHandler.hpp \
    src/protocol/handlers/FtpsHandler.hpp \
    src/protocol/handlers/SftpHandler.hpp \
    src/protocol/handlers/ScpHandler.hpp \
    src/protocol/handlers/S3Handler.hpp \
    src/protocol/handlers/WebDavHandler.hpp \
    src/protocol/ssh/SshSession.hpp \
    src/protocol/ssh/SshChannel.hpp \
    src/protocol/ssh/SshKeyAuth.hpp \
    # Managers
    src/managers/ConnectionManager.hpp \
    src/managers/TransferManager.hpp \
    src/managers/BookmarkManager.hpp \
    src/managers/CredentialManager.hpp \
    # Transfer
    src/transfer/TransferQueue.hpp \
    src/transfer/TransferWorker.hpp \
    src/transfer/BandwidthLimiter.hpp \
    # UI
    src/ui/MainWindow.hpp \
    src/ui/theme/IconProvider.hpp \
    src/ui/chrome/WindowChrome.hpp \
    src/ui/chrome/TitleBar.hpp \
    src/ui/chrome/Dialogs.hpp \
    src/ui/chrome/HeaderFit.hpp \
    src/ui/widgets/BreadcrumbBar.hpp \
    src/ui/widgets/QuickConnectHub.hpp \
    src/ui/widgets/RemoteSessionTabs.hpp \
    src/ui/widgets/StatusTransferBar.hpp \
    src/ui/widgets/SettingsDialog.hpp \
    src/ui/widgets/AboutDialog.hpp \
    src/ui/widgets/FileBrowserPane.hpp \
    src/ui/widgets/TransferQueueWidget.hpp \
    src/ui/widgets/BookmarkSidebar.hpp \
    src/ui/widgets/ConnectionDialog.hpp \
    src/ui/widgets/BookmarkDialog.hpp \
    src/ui/widgets/FilePropertiesDialog.hpp \
    src/ui/widgets/UnixPermissionsWidget.hpp \
    src/ui/widgets/S3AclWidget.hpp \
    src/ui/models/FileSystemModel.hpp \
    src/ui/models/RemoteFileModel.hpp \
    src/ui/models/FileSortFilterProxyModel.hpp \
    src/ui/models/TransferQueueModel.hpp \
    src/ui/models/BookmarkModel.hpp \
    src/ui/delegates/FileItemDelegate.hpp \
    src/ui/delegates/TransferItemDelegate.hpp \
    src/ui/delegates/BookmarkDelegate.hpp

#-------------------------------------------------
# Resources
#-------------------------------------------------

RESOURCES += \
    src/app/Resources.qrc

#-------------------------------------------------
# Translations
#-------------------------------------------------

TRANSLATIONS += \
    translations/cove_en.ts \
    translations/cove_es.ts \
    translations/cove_fr.ts \
    translations/cove_de.ts \
    translations/cove_it.ts \
    translations/cove_pt.ts \
    translations/cove_ru.ts \
    translations/cove_zh_CN.ts \
    translations/cove_zh_TW.ts \
    translations/cove_ja.ts \
    translations/cove_ko.ts \
    translations/cove_ar.ts \
    translations/cove_nl.ts \
    translations/cove_pl.ts \
    translations/cove_tr.ts

#-------------------------------------------------
# External Libraries
#-------------------------------------------------

# libssh2
LIBS += -lssh2

# libcurl
LIBS += -lcurl

# OpenSSL
LIBS += -lssl -lcrypto

# Neon (WebDAV)
LIBS += -lneon

# QtKeychain
CONFIG += link_pkgconfig
packagesExist(qt6keychain) {
    PKGCONFIG += qt6keychain
} else {
    # Fallback: try to find it manually
    LIBS += -lqt6keychain
}

# nlohmann/json (header-only, but may need include path)
# Usually found in /usr/include or /usr/local/include

#-------------------------------------------------
# Platform-specific settings
#-------------------------------------------------

unix:!macx {
    # Linux
    LIBS += -lsecret-1
    packagesExist(wayland-client) {
        PKGCONFIG += wayland-client
        DEFINES += COVE_HAVE_WAYLAND_CLIENT
    }

    # Install targets
    target.path = /usr/local/bin
    INSTALLS += target

    translations.path = /usr/local/share/cove/translations
    translations.files = translations/*.qm
    INSTALLS += translations

    desktop.path = /usr/local/share/applications
    desktop.files = resources/cove.desktop
    INSTALLS += desktop

    icons.path = /usr/local/share/icons/hicolor/scalable/apps
    icons.files = resources/icons/cove.svg
    INSTALLS += icons
}

macx {
    # macOS
    ICON = resources/icons/cove.icns
    QMAKE_INFO_PLIST = resources/Info.plist

    # Homebrew paths
    INCLUDEPATH += /opt/homebrew/include /usr/local/include
    LIBS += -L/opt/homebrew/lib -L/usr/local/lib

    # Use bundle-relative RPATH so @rpath references resolve inside the bundle
    QMAKE_RPATHDIR += @executable_path/../Frameworks

    # Deploy Qt frameworks into the bundle and re-sign after linking
    QMAKE_POST_LINK += macdeployqt $$OUT_PWD/$$DESTDIR/$${TARGET}.app -always-overwrite && \
        codesign --force --deep --sign - $$OUT_PWD/$$DESTDIR/$${TARGET}.app
}

win32 {
    # Windows
    RC_ICONS = resources/icons/cove.ico

    # vcpkg paths (adjust as needed)
    INCLUDEPATH += $$(VCPKG_ROOT)/installed/x64-windows/include
    LIBS += -L$$(VCPKG_ROOT)/installed/x64-windows/lib
}

#-------------------------------------------------
# Build output directories
#-------------------------------------------------

CONFIG(debug, debug|release) {
    DESTDIR = build/debug
    OBJECTS_DIR = build/debug/.obj
    MOC_DIR = build/debug/.moc
    RCC_DIR = build/debug/.rcc
} else {
    DESTDIR = build/release
    OBJECTS_DIR = build/release/.obj
    MOC_DIR = build/release/.moc
    RCC_DIR = build/release/.rcc
}

#-------------------------------------------------
# Custom targets
#-------------------------------------------------

# Update translation sources
lupdate.commands = lupdate $$_PRO_FILE_ -ts $$TRANSLATIONS
QMAKE_EXTRA_TARGETS += lupdate

# Compile translations
lrelease.commands = lrelease $$TRANSLATIONS
lrelease.depends = lupdate
QMAKE_EXTRA_TARGETS += lrelease
