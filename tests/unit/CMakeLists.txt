# Unit Tests

# Result tests
add_executable(test_result
    TestResult.cpp
)

target_link_libraries(test_result
    PRIVATE
        cove_test_utils
        Qt6::Core
        Qt6::Test
)

target_include_directories(test_result
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
)

add_test(NAME Result COMMAND test_result)

# FileItem tests
add_executable(test_fileitem
    TestFileItem.cpp
    ${CMAKE_SOURCE_DIR}/src/core/models/FileItem.cpp
)

target_link_libraries(test_fileitem
    PRIVATE
        cove_test_utils
        Qt6::Core
        Qt6::Test
)

target_include_directories(test_fileitem
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
)

add_test(NAME FileItem COMMAND test_fileitem)

# Bookmark tests
add_executable(test_bookmark
    TestBookmark.cpp
    ${CMAKE_SOURCE_DIR}/src/core/models/Bookmark.cpp
)

target_link_libraries(test_bookmark
    PRIVATE
        cove_test_utils
        Qt6::Core
        Qt6::Test
)

target_include_directories(test_bookmark
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
)

add_test(NAME Bookmark COMMAND test_bookmark)

# BandwidthLimiter tests
add_executable(test_bandwidth_limiter
    TestBandwidthLimiter.cpp
    ${CMAKE_SOURCE_DIR}/src/transfer/BandwidthLimiter.cpp
)

target_link_libraries(test_bandwidth_limiter
    PRIVATE
        cove_test_utils
        Qt6::Core
        Qt6::Test
)

target_include_directories(test_bandwidth_limiter
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
)

add_test(NAME BandwidthLimiter COMMAND test_bandwidth_limiter)

# UI Helper tests (sorting/filtering proxy + quick-connect URL parsing)
add_executable(test_ui_helpers
    TestUiHelpers.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/models/FileSortFilterProxyModel.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/widgets/QuickConnectHub.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/theme/IconProvider.cpp
    ${CMAKE_SOURCE_DIR}/src/core/models/Bookmark.cpp
    ${CMAKE_SOURCE_DIR}/src/core/models/Connection.cpp
    ${CMAKE_SOURCE_DIR}/src/core/config/Config.cpp
    ${CMAKE_SOURCE_DIR}/src/core/config/SessionStore.cpp
    ${CMAKE_SOURCE_DIR}/src/core/utils/SystemAppearance.cpp
    ${CMAKE_SOURCE_DIR}/src/core/utils/ThemeManager.cpp
    ${CMAKE_SOURCE_DIR}/src/managers/BookmarkManager.cpp
    ${CMAKE_SOURCE_DIR}/src/managers/CredentialManager.cpp
)

target_link_libraries(test_ui_helpers
    PRIVATE
        cove_test_utils
        Qt6::Core
        Qt6::Widgets
        Qt6::Svg
        Qt6::Test
        $<$<AND:$<NOT:$<PLATFORM_ID:Darwin>>,$<NOT:$<PLATFORM_ID:Windows>>>:Qt6::DBus>
        ${QTKEYCHAIN_LIBRARIES}
        nlohmann_json::nlohmann_json
)

target_include_directories(test_ui_helpers
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
)

add_test(NAME UiHelpers COMMAND test_ui_helpers)

# Audit regression tests
add_executable(test_audit_regressions
    TestAuditRegressions.cpp
    ${CMAKE_SOURCE_DIR}/src/core/S3Acl.cpp
    ${CMAKE_SOURCE_DIR}/src/core/models/Bookmark.cpp
    ${CMAKE_SOURCE_DIR}/src/core/models/TransferItem.cpp
    ${CMAKE_SOURCE_DIR}/src/core/config/Config.cpp
    ${CMAKE_SOURCE_DIR}/src/core/config/SessionStore.cpp
    ${CMAKE_SOURCE_DIR}/src/managers/BookmarkManager.cpp
    ${CMAKE_SOURCE_DIR}/src/managers/CredentialManager.cpp
    ${CMAKE_SOURCE_DIR}/src/transfer/TransferQueue.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/models/BookmarkModel.cpp
)

target_link_libraries(test_audit_regressions
    PRIVATE
        cove_test_utils
        Qt6::Core
        Qt6::Widgets
        Qt6::Test
        ${QTKEYCHAIN_LIBRARIES}
        nlohmann_json::nlohmann_json
)

target_include_directories(test_audit_regressions
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
)

add_test(NAME AuditRegressions COMMAND test_audit_regressions)

# Bookmark UI tests (bookmark dialog pages + sidebar, including local-folder bookmarks)
add_executable(test_bookmark_ui
    TestBookmarkUi.cpp
    ${CMAKE_SOURCE_DIR}/src/core/models/Bookmark.cpp
    ${CMAKE_SOURCE_DIR}/src/core/models/Connection.cpp
    ${CMAKE_SOURCE_DIR}/src/core/config/Config.cpp
    ${CMAKE_SOURCE_DIR}/src/core/config/SessionStore.cpp
    ${CMAKE_SOURCE_DIR}/src/core/utils/SystemAppearance.cpp
    ${CMAKE_SOURCE_DIR}/src/core/utils/ThemeManager.cpp
    ${CMAKE_SOURCE_DIR}/src/managers/BookmarkManager.cpp
    ${CMAKE_SOURCE_DIR}/src/managers/CredentialManager.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/chrome/Dialogs.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/chrome/TitleBar.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/chrome/WindowChrome.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/delegates/BookmarkDelegate.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/models/BookmarkModel.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/theme/IconProvider.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/widgets/BookmarkDialog.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/widgets/BookmarkSidebar.cpp
)

target_link_libraries(test_bookmark_ui
    PRIVATE
        cove_test_utils
        Qt6::Core
        Qt6::Widgets
        Qt6::Svg
        Qt6::Test
        $<$<AND:$<NOT:$<PLATFORM_ID:Darwin>>,$<NOT:$<PLATFORM_ID:Windows>>>:Qt6::DBus>
        ${QTKEYCHAIN_LIBRARIES}
        nlohmann_json::nlohmann_json
)

target_include_directories(test_bookmark_ui
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
)

add_test(NAME BookmarkUi COMMAND test_bookmark_ui)
set_tests_properties(BookmarkUi PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
