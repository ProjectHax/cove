cmake_minimum_required(VERSION 3.25)

# Minimum supported macOS version (Info.plist declares the same). Must be set
# before project().
set(CMAKE_OSX_DEPLOYMENT_TARGET "13.0" CACHE STRING "Minimum macOS version")

# Project version is the single source of truth read by packaging & release CI.
project(Cove
    VERSION 0.1.0
    DESCRIPTION "Multi-Protocol File Transfer Client"
    HOMEPAGE_URL "https://github.com/ProjectHax/cove"
    LANGUAGES CXX
)

# Include custom CMake modules
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Modules")
include(cmake/CompilerSettings.cmake)
include(cmake/Dependencies.cmake)

# Qt6 specific settings
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# Source files
set(CORE_SOURCES
    src/core/config/Config.cpp
    src/core/config/SessionStore.cpp
    src/core/models/FileItem.cpp
    src/core/models/Bookmark.cpp
    src/core/models/TransferItem.cpp
    src/core/models/Connection.cpp
    src/core/utils/SystemAppearance.cpp
    src/core/utils/ThemeManager.cpp
    src/core/S3Acl.cpp
)

set(PROTOCOL_SOURCES
    src/protocol/IProtocolHandler.cpp
    src/protocol/ProtocolFactory.cpp
    src/protocol/handlers/CurlInit.cpp
    src/protocol/handlers/FtpHandler.cpp
    src/protocol/handlers/FtpsHandler.cpp
    src/protocol/handlers/SftpHandler.cpp
    src/protocol/handlers/ScpHandler.cpp
    src/protocol/handlers/S3Handler.cpp
    src/protocol/ssh/SshSession.cpp
    src/protocol/ssh/SshChannel.cpp
    src/protocol/ssh/SshKeyAuth.cpp
)

if(NEON_FOUND)
    list(APPEND PROTOCOL_SOURCES src/protocol/handlers/WebDavHandler.cpp)
endif()

set(MANAGER_SOURCES
    src/managers/ConnectionManager.cpp
    src/managers/TransferManager.cpp
    src/managers/BookmarkManager.cpp
    src/managers/CredentialManager.cpp
)

set(TRANSFER_SOURCES
    src/transfer/TransferQueue.cpp
    src/transfer/TransferWorker.cpp
    src/transfer/BandwidthLimiter.cpp
)

set(UI_SOURCES
    src/ui/MainWindow.cpp
    src/ui/theme/IconProvider.cpp
    src/ui/chrome/WindowChrome.cpp
    src/ui/chrome/TitleBar.cpp
    src/ui/chrome/Dialogs.cpp
    src/ui/chrome/HeaderFit.cpp
    src/ui/widgets/BreadcrumbBar.cpp
    src/ui/widgets/QuickConnectHub.cpp
    src/ui/widgets/RemoteSessionTabs.cpp
    src/ui/widgets/StatusTransferBar.cpp
    src/ui/widgets/SettingsDialog.cpp
    src/ui/widgets/AboutDialog.cpp
    src/ui/widgets/FileBrowserPane.cpp
    src/ui/widgets/TransferQueueWidget.cpp
    src/ui/widgets/BookmarkSidebar.cpp
    src/ui/widgets/ConnectionDialog.cpp
    src/ui/widgets/BookmarkDialog.cpp
    src/ui/widgets/FilePropertiesDialog.cpp
    src/ui/widgets/UnixPermissionsWidget.cpp
    src/ui/widgets/S3AclWidget.cpp
    src/ui/models/FileSystemModel.cpp
    src/ui/models/RemoteFileModel.cpp
    src/ui/models/FileSortFilterProxyModel.cpp
    src/ui/models/TransferQueueModel.cpp
    src/ui/models/BookmarkModel.cpp
    src/ui/delegates/FileItemDelegate.cpp
    src/ui/delegates/TransferItemDelegate.cpp
    src/ui/delegates/BookmarkDelegate.cpp
)

set(APP_SOURCES
    src/main.cpp
    src/app/Application.cpp
)

# UI files (none - widgets are created programmatically)
set(UI_FILES)

# Resources
set(RESOURCE_FILES
    src/app/Resources.qrc
)

# macOS app bundle icon
if(APPLE)
    set(ICON_FILE ${CMAKE_SOURCE_DIR}/resources/icons/cove.icns)
    set_source_files_properties(${ICON_FILE} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
    set(PLATFORM_RESOURCES ${ICON_FILE})
endif()

# Windows executable icon and version info
if(WIN32)
    set(PLATFORM_RESOURCES ${CMAKE_SOURCE_DIR}/resources/cove.rc)
    # Disable vcpkg auto-deploy; deployment is handled cleanly via install/windeployqt
    set(VCPKG_APPLOCAL_DEPS OFF)
endif()

# Create executable
add_executable(cove
    ${APP_SOURCES}
    ${CORE_SOURCES}
    ${PROTOCOL_SOURCES}
    ${MANAGER_SOURCES}
    ${TRANSFER_SOURCES}
    ${UI_SOURCES}
    ${UI_FILES}
    ${RESOURCE_FILES}
    ${PLATFORM_RESOURCES}
)

# macOS app bundle properties
if(APPLE)
    set_target_properties(cove PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/resources/Info.plist
        MACOSX_BUNDLE_ICON_FILE cove.icns
        MACOSX_BUNDLE_GUI_IDENTIFIER com.projecthax.cove
        MACOSX_BUNDLE_BUNDLE_NAME Cove
        MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
        MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
        INSTALL_RPATH "@executable_path/../Frameworks"
        BUILD_WITH_INSTALL_RPATH TRUE
    )
endif()

# Windows: build as GUI application (no console window)
if(WIN32)
    set_target_properties(cove PROPERTIES
        WIN32_EXECUTABLE TRUE
    )
endif()

# Include directories
target_include_directories(cove PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_BINARY_DIR}
)

# Optional feature definitions
if(NEON_FOUND)
    target_compile_definitions(cove PRIVATE COVE_HAVE_WEBDAV)
endif()

# Query Wayland compositor for server-side decorations (optional, Linux only)
if(UNIX AND NOT APPLE)
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(WAYLAND_CLIENT IMPORTED_TARGET wayland-client)
    endif()
    if(WAYLAND_CLIENT_FOUND)
        target_link_libraries(cove PRIVATE PkgConfig::WAYLAND_CLIENT)
        target_compile_definitions(cove PRIVATE COVE_HAVE_WAYLAND_CLIENT)
    endif()
endif()

# Extra system libs when linking static universal deps on macOS
set(COVE_APPLE_EXTRA_LIBS)
if(APPLE)
    find_package(ZLIB QUIET)
    if(ZLIB_FOUND)
        list(APPEND COVE_APPLE_EXTRA_LIBS ZLIB::ZLIB)
    endif()
    if(NEON_FOUND)
        find_package(LibXml2 QUIET)
        if(LibXml2_FOUND)
            list(APPEND COVE_APPLE_EXTRA_LIBS LibXml2::LibXml2)
        endif()
    endif()
    find_library(SECURITY_FRAMEWORK Security)
    find_library(COREFOUNDATION_FRAMEWORK CoreFoundation)
    if(SECURITY_FRAMEWORK)
        list(APPEND COVE_APPLE_EXTRA_LIBS ${SECURITY_FRAMEWORK})
    endif()
    if(COREFOUNDATION_FRAMEWORK)
        list(APPEND COVE_APPLE_EXTRA_LIBS ${COREFOUNDATION_FRAMEWORK})
    endif()
endif()

# Link libraries
target_link_libraries(cove PRIVATE
    Qt6::Core
    Qt6::Widgets
    Qt6::Network
    Qt6::Concurrent
    Qt6::Svg
    $<$<AND:$<NOT:$<PLATFORM_ID:Darwin>>,$<NOT:$<PLATFORM_ID:Windows>>>:Qt6::DBus>
    CURL::libcurl
    LibSSH2::LibSSH2
    $<$<BOOL:${NEON_FOUND}>:Neon::Neon>
    ${QTKEYCHAIN_LIBRARIES}
    OpenSSL::SSL
    OpenSSL::Crypto
    nlohmann_json::nlohmann_json
    ${COVE_APPLE_EXTRA_LIBS}
    $<$<PLATFORM_ID:Windows>:ws2_32>
)

# Translation support
include(GNUInstallDirs)
set(COVE_LANGUAGES en es fr de it pt ru zh_CN zh_TW ja ko ar nl pl tr)

# Find lrelease for compiling translations
find_program(LRELEASE_EXECUTABLE NAMES lrelease lrelease-qt6 lrelease6 HINTS "${Qt6_DIR}/../../../bin")

if(LRELEASE_EXECUTABLE)
    set(QM_FILES)
    foreach(LANG ${COVE_LANGUAGES})
        set(TS_FILE "${CMAKE_SOURCE_DIR}/translations/cove_${LANG}.ts")
        set(QM_FILE "${CMAKE_BINARY_DIR}/translations/cove_${LANG}.qm")

        if(EXISTS "${TS_FILE}")
            add_custom_command(
                OUTPUT "${QM_FILE}"
                COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/translations"
                COMMAND ${LRELEASE_EXECUTABLE} "${TS_FILE}" -qm "${QM_FILE}"
                DEPENDS "${TS_FILE}"
                COMMENT "Compiling translation ${LANG}"
            )
            list(APPEND QM_FILES "${QM_FILE}")
        endif()
    endforeach()

    if(QM_FILES)
        add_custom_target(translations ALL DEPENDS ${QM_FILES})
        add_dependencies(cove translations)

        if(APPLE)
            # Copy translations into the app bundle
            foreach(QM_FILE ${QM_FILES})
                add_custom_command(TARGET cove POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_BUNDLE_CONTENT_DIR:cove>/Resources/translations"
                    COMMAND ${CMAKE_COMMAND} -E copy "${QM_FILE}" "$<TARGET_BUNDLE_CONTENT_DIR:cove>/Resources/translations/"
                )
            endforeach()
        elseif(WIN32)
            install(FILES ${QM_FILES} DESTINATION translations)
        else()
            install(FILES ${QM_FILES}
                DESTINATION ${CMAKE_INSTALL_DATADIR}/cove/translations
            )
        endif()
    endif()
endif()

# Optional post-build deployment for local developer runs (release CI deploys
# explicitly before signing and packaging).
option(COVE_AUTO_DEPLOY "Run macdeployqt/windeployqt automatically after build" OFF)

if(APPLE AND COVE_AUTO_DEPLOY)
    find_program(MACDEPLOYQT_EXECUTABLE macdeployqt HINTS "${Qt6_DIR}/../../../bin")
    if(MACDEPLOYQT_EXECUTABLE)
        add_custom_command(TARGET cove POST_BUILD
            COMMAND "${MACDEPLOYQT_EXECUTABLE}" "$<TARGET_BUNDLE_DIR:cove>" -always-overwrite
            COMMAND codesign --force --deep --sign - "$<TARGET_BUNDLE_DIR:cove>"
            COMMENT "Deploying Qt frameworks and re-signing app bundle"
        )
    else()
        message(WARNING "macdeployqt not found - app bundle will not be self-contained")
    endif()
endif()

if(WIN32 AND COVE_AUTO_DEPLOY)
    find_program(WINDEPLOYQT_EXECUTABLE windeployqt HINTS "${Qt6_DIR}/../../../bin")
    get_filename_component(_QT_BIN_DIR "${Qt6_DIR}/../../../bin" ABSOLUTE)

    if(WINDEPLOYQT_EXECUTABLE)
        file(WRITE "${CMAKE_BINARY_DIR}/run_windeployqt.cmake" [=[
            file(COPY "${QTKEYCHAIN_DLL}" DESTINATION "${QT_BIN_DIR}")
            execute_process(COMMAND "${WINDEPLOYQT_EXE}" --no-translations "${TARGET_EXE}")
            file(REMOVE "${QT_BIN_DIR}/qt6keychain.dll")
        ]=])
        if(TARGET qt6keychain)
            add_custom_command(TARGET cove POST_BUILD
                COMMAND ${CMAKE_COMMAND}
                    -DTARGET_EXE="$<TARGET_FILE:cove>"
                    -DWINDEPLOYQT_EXE="${WINDEPLOYQT_EXECUTABLE}"
                    -DQTKEYCHAIN_DLL="$<TARGET_FILE:qt6keychain>"
                    -DQT_BIN_DIR="${_QT_BIN_DIR}"
                    -P "${CMAKE_BINARY_DIR}/run_windeployqt.cmake"
                COMMENT "Deploying Qt runtime dependencies"
            )
        else()
            add_custom_command(TARGET cove POST_BUILD
                COMMAND "${WINDEPLOYQT_EXECUTABLE}" --no-translations "$<TARGET_FILE:cove>"
                COMMENT "Deploying Qt runtime dependencies"
            )
        endif()
    else()
        message(WARNING "windeployqt not found - executable will not be self-contained")
    endif()

    add_custom_command(TARGET cove POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_RUNTIME_DLLS:cove>
            $<TARGET_FILE_DIR:cove>
        COMMAND_EXPAND_LISTS
        COMMENT "Copying runtime DLLs"
    )
endif()

# Install rules and CPack (.deb / .rpm)
include(cmake/Packaging.cmake)

# Tests
option(BUILD_TESTS "Build unit tests" ON)
option(COVE_BUILD_INTEGRATION_TESTS "Build integration tests (requires external services)" OFF)

if(BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
