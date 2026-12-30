#pragma once

#include "core/Types.hpp"
#include "core/utils/ThemeManager.hpp"
#include "ui/chrome/WindowChrome.hpp"

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class QStackedWidget;

namespace cove {

class SettingsDialog : public ChromeDialog {
    Q_OBJECT

public:
    enum Page {
        AppearancePage = 0,
        BrowsingPage = 1,
        TransfersPage = 2,
        ConnectionsPage = 3
    };

    explicit SettingsDialog(QWidget* parent = nullptr);

    void selectPage(int index);

    // Appearance & Workspace
    [[nodiscard]] ThemeMode selectedThemeMode() const;
    [[nodiscard]] TitleBarMode selectedTitleBarMode() const;
    [[nodiscard]] bool saveWindowState() const;
    [[nodiscard]] bool restoreLastSession() const;
    [[nodiscard]] bool autoOpenTransferDrawer() const;

    // Browsing & Files
    [[nodiscard]] QString defaultLocalDirectory() const;
    [[nodiscard]] bool showHiddenFiles() const;
    [[nodiscard]] bool followSymlinks() const;
    [[nodiscard]] bool confirmDelete() const;
    [[nodiscard]] bool confirmOverwrite() const;

    // Transfers
    [[nodiscard]] int maxConcurrentTransfers() const;
    [[nodiscard]] int transferBufferSize() const;
    [[nodiscard]] bool bandwidthLimitEnabled() const;
    [[nodiscard]] int bandwidthLimitBytesPerSec() const;
    [[nodiscard]] bool preserveTimestamps() const;
    [[nodiscard]] bool preservePermissions() const;
    [[nodiscard]] bool autoClearCompleted() const;

    // Connections & Security
    [[nodiscard]] int connectionTimeout() const;
    [[nodiscard]] bool ftpPassiveMode() const;
    [[nodiscard]] bool verifyHostKeys() const;
    [[nodiscard]] QString defaultSshKeyPath() const;

private:
    void setupUi();
    QWidget* buildAppearancePage();
    QWidget* buildBrowsingPage();
    QWidget* buildTransfersPage();
    QWidget* buildConnectionsPage();
    void updateBandwidthHint();
    void loadFromConfig();
    void loadDefaults();

    QButtonGroup* navGroup_ = nullptr;
    QStackedWidget* pages_ = nullptr;

    // Appearance
    QComboBox* themeCombo_ = nullptr;
    QComboBox* titleBarCombo_ = nullptr;
    QCheckBox* saveWindowStateCheck_ = nullptr;
    QCheckBox* restoreLastSessionCheck_ = nullptr;
    QCheckBox* autoOpenDrawerCheck_ = nullptr;

    // Browsing
    QLineEdit* defaultLocalDirEdit_ = nullptr;
    QCheckBox* showHiddenCheck_ = nullptr;
    QCheckBox* followSymlinksCheck_ = nullptr;
    QCheckBox* confirmDeleteCheck_ = nullptr;
    QCheckBox* confirmOverwriteCheck_ = nullptr;

    // Transfers
    QSpinBox* maxConcurrentSpin_ = nullptr;
    QComboBox* bufferSizeCombo_ = nullptr;
    QCheckBox* bandwidthEnableCheck_ = nullptr;
    QSpinBox* bandwidthLimitKbpsSpin_ = nullptr;
    QLabel* bandwidthHintLabel_ = nullptr;
    QCheckBox* preserveTimestampsCheck_ = nullptr;
    QCheckBox* preservePermissionsCheck_ = nullptr;
    QCheckBox* autoClearCompletedCheck_ = nullptr;

    // Connections
    QSpinBox* timeoutSpin_ = nullptr;
    QComboBox* ftpModeCombo_ = nullptr;
    QCheckBox* verifyHostKeysCheck_ = nullptr;
    QLineEdit* defaultSshKeyEdit_ = nullptr;
};

} // namespace cove
