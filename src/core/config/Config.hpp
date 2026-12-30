#pragma once

#include "core/Types.hpp"
#include <QString>
#include <QVariant>
#include <QSettings>
#include <QMutex>
#include <memory>

namespace cove {

class Config {
public:
    static Config& instance();
    static void setOverrideDir(const QString& dir);

    Config(const Config&) = delete;
    Config& operator=(const Config&) = delete;

    void load();
    void save();
    void reset();

    QVariant value(const QString& key, const QVariant& defaultValue = {}) const;
    void setValue(const QString& key, const QVariant& value);
    bool contains(const QString& key) const;
    void remove(const QString& key);

    QString configDir() const;
    QString dataDir() const;
    QString cacheDir() const;

    QString bookmarksFile() const;
    QString sessionFile() const;
    QString logFile() const;

    int maxConcurrentTransfers() const;
    void setMaxConcurrentTransfers(int count);

    int transferBufferSize() const;
    void setTransferBufferSize(int size);

    int connectionTimeout() const;
    void setConnectionTimeout(int seconds);

    bool showHiddenFiles() const;
    void setShowHiddenFiles(bool show);

    bool followSymlinks() const;
    void setFollowSymlinks(bool follow);

    bool confirmDelete() const;
    void setConfirmDelete(bool confirm);

    bool confirmOverwrite() const;
    void setConfirmOverwrite(bool confirm);

    bool preserveTimestamps() const;
    void setPreserveTimestamps(bool preserve);

    bool preservePermissions() const;
    void setPreservePermissions(bool preserve);

    bool autoOpenTransferDrawer() const;
    void setAutoOpenTransferDrawer(bool autoOpen);

    bool autoClearCompleted() const;
    void setAutoClearCompleted(bool autoClear);

    bool ftpPassiveMode() const;
    void setFtpPassiveMode(bool passive);

    bool verifyHostKeys() const;
    void setVerifyHostKeys(bool verify);

    QString defaultSshKeyPath() const;
    void setDefaultSshKeyPath(const QString& path);

    bool saveWindowState() const;
    void setSaveWindowState(bool save);

    bool restoreLastSession() const;
    void setRestoreLastSession(bool restore);

    QString defaultLocalDirectory() const;
    void setDefaultLocalDirectory(const QString& path);

    int bandwidthLimit() const;
    void setBandwidthLimit(int bytesPerSecond);

    bool bandwidthLimitEnabled() const;
    void setBandwidthLimitEnabled(bool enabled);

    QByteArray windowGeometry() const;
    void setWindowGeometry(const QByteArray& geometry);

    QByteArray windowState() const;
    void setWindowState(const QByteArray& state);

    QByteArray splitterState() const;
    void setSplitterState(const QByteArray& state);

    QByteArray browserSplitterState() const;
    void setBrowserSplitterState(const QByteArray& state);

    QByteArray workspaceSplitterState() const;
    void setWorkspaceSplitterState(const QByteArray& state);

    TitleBarMode titleBarMode() const;
    void setTitleBarMode(TitleBarMode mode);

    bool sidebarVisible() const;
    void setSidebarVisible(bool visible);

    bool localPaneVisible() const;
    void setLocalPaneVisible(bool visible);

    bool transferDrawerExpanded() const;
    void setTransferDrawerExpanded(bool expanded);

private:
    Config();
    ~Config();

    void ensureDirectoriesExist();
    QString xdgPath(const QString& envVar, const QString& defaultPath) const;

    std::unique_ptr<QSettings> settings_;
    mutable QMutex mutex_;
    QString configDir_;
    QString dataDir_;
    QString cacheDir_;
};

namespace ConfigKeys {
    constexpr const char* MaxConcurrentTransfers = "transfer/maxConcurrent";
    constexpr const char* TransferBufferSize = "transfer/bufferSize";
    constexpr const char* ConnectionTimeout = "connection/timeout";
    constexpr const char* ShowHiddenFiles = "view/showHiddenFiles";
    constexpr const char* FollowSymlinks = "view/followSymlinks";
    constexpr const char* ConfirmDelete = "behavior/confirmDelete";
    constexpr const char* ConfirmOverwrite = "behavior/confirmOverwrite";
    constexpr const char* PreserveTimestamps = "transfer/preserveTimestamps";
    constexpr const char* PreservePermissions = "transfer/preservePermissions";
    constexpr const char* AutoOpenTransferDrawer = "transfer/autoOpenDrawer";
    constexpr const char* AutoClearCompleted = "transfer/autoClearCompleted";
    constexpr const char* FtpPassiveMode = "connection/ftpPassiveMode";
    constexpr const char* VerifyHostKeys = "connection/verifyHostKeys";
    constexpr const char* DefaultSshKeyPath = "connection/defaultSshKeyPath";
    constexpr const char* SaveWindowState = "window/saveState";
    constexpr const char* RestoreLastSession = "session/restoreLast";
    constexpr const char* DefaultLocalDirectory = "paths/defaultLocal";
    constexpr const char* BandwidthLimit = "transfer/bandwidthLimit";
    constexpr const char* BandwidthLimitEnabled = "transfer/bandwidthLimitEnabled";
    constexpr const char* WindowGeometry = "window/geometry";
    constexpr const char* WindowState = "window/state";
    constexpr const char* SplitterState = "window/splitter";
    constexpr const char* BrowserSplitterState = "window/browserSplitter";
    constexpr const char* WorkspaceSplitterState = "window/workspaceSplitter";
    constexpr const char* ThemeMode = "appearance/themeMode";
    constexpr const char* TitleBarMode = "appearance/titleBarMode";
    constexpr const char* SidebarVisible = "view/sidebarVisible";
    constexpr const char* LocalPaneVisible = "view/localPaneVisible";
    constexpr const char* TransferDrawerExpanded = "view/transferDrawerExpanded";
}

namespace ConfigDefaults {
    constexpr int MaxConcurrentTransfers = 3;
    constexpr int TransferBufferSize = 262144;
    constexpr int ConnectionTimeout = 30;
    constexpr bool ShowHiddenFiles = false;
    constexpr bool FollowSymlinks = false;
    constexpr bool ConfirmDelete = true;
    constexpr bool ConfirmOverwrite = true;
    constexpr bool PreserveTimestamps = true;
    constexpr bool PreservePermissions = true;
    constexpr bool AutoOpenTransferDrawer = true;
    constexpr bool AutoClearCompleted = false;
    constexpr bool FtpPassiveMode = true;
    constexpr bool VerifyHostKeys = true;
    constexpr bool SaveWindowState = true;
    constexpr bool RestoreLastSession = true;
    constexpr int BandwidthLimit = 0;
    constexpr bool BandwidthLimitEnabled = false;
    constexpr int TitleBarModeDefault = static_cast<int>(cove::TitleBarMode::Integrated);
    constexpr bool SidebarVisible = true;
    constexpr bool LocalPaneVisible = true;
    constexpr bool TransferDrawerExpanded = false;
}

} // namespace cove
