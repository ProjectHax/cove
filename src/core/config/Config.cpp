#include "Config.hpp"
#include <QDir>
#include <QStandardPaths>
#include <QCoreApplication>

namespace cove {

namespace {
QString s_overrideDir;
} // namespace

void Config::setOverrideDir(const QString& dir) {
    s_overrideDir = dir;
}

Config& Config::instance() {
    static Config instance;
    return instance;
}

Config::Config() {
    if (!s_overrideDir.isEmpty()) {
        const QString base = QDir::cleanPath(s_overrideDir);
        configDir_ = base;
        dataDir_ = base;
        cacheDir_ = base;
    } else {
#if defined(Q_OS_MACOS) || defined(Q_OS_WIN)
        configDir_ = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
        dataDir_ = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        cacheDir_ = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
#else
        configDir_ = xdgPath("XDG_CONFIG_HOME", QDir::homePath() + "/.config") + "/cove";
        dataDir_ = xdgPath("XDG_DATA_HOME", QDir::homePath() + "/.local/share") + "/cove";
        cacheDir_ = xdgPath("XDG_CACHE_HOME", QDir::homePath() + "/.cache") + "/cove";
#endif
    }

    ensureDirectoriesExist();

    QString settingsFile = configDir_ + "/cove.conf";
    settings_ = std::make_unique<QSettings>(settingsFile, QSettings::IniFormat);
}

Config::~Config() = default;

void Config::load() {
    QMutexLocker locker(&mutex_);
    settings_->sync();
}

void Config::save() {
    QMutexLocker locker(&mutex_);
    settings_->sync();
}

void Config::reset() {
    QMutexLocker locker(&mutex_);
    settings_->clear();
    settings_->sync();
}

QVariant Config::value(const QString& key, const QVariant& defaultValue) const {
    QMutexLocker locker(&mutex_);
    return settings_->value(key, defaultValue);
}

void Config::setValue(const QString& key, const QVariant& value) {
    QMutexLocker locker(&mutex_);
    settings_->setValue(key, value);
}

bool Config::contains(const QString& key) const {
    QMutexLocker locker(&mutex_);
    return settings_->contains(key);
}

void Config::remove(const QString& key) {
    QMutexLocker locker(&mutex_);
    settings_->remove(key);
}

QString Config::configDir() const {
    return configDir_;
}

QString Config::dataDir() const {
    return dataDir_;
}

QString Config::cacheDir() const {
    return cacheDir_;
}

QString Config::bookmarksFile() const {
    return dataDir_ + "/bookmarks.json";
}

QString Config::sessionFile() const {
    return cacheDir_ + "/session.json";
}

QString Config::logFile() const {
    return cacheDir_ + "/cove.log";
}

int Config::maxConcurrentTransfers() const {
    return value(ConfigKeys::MaxConcurrentTransfers, ConfigDefaults::MaxConcurrentTransfers).toInt();
}

void Config::setMaxConcurrentTransfers(int count) {
    setValue(ConfigKeys::MaxConcurrentTransfers, qBound(1, count, 10));
}

int Config::transferBufferSize() const {
    return value(ConfigKeys::TransferBufferSize, ConfigDefaults::TransferBufferSize).toInt();
}

void Config::setTransferBufferSize(int size) {
    setValue(ConfigKeys::TransferBufferSize, qBound(4096, size, 1048576));
}

int Config::connectionTimeout() const {
    return value(ConfigKeys::ConnectionTimeout, ConfigDefaults::ConnectionTimeout).toInt();
}

void Config::setConnectionTimeout(int seconds) {
    setValue(ConfigKeys::ConnectionTimeout, qBound(5, seconds, 300));
}

bool Config::showHiddenFiles() const {
    return value(ConfigKeys::ShowHiddenFiles, ConfigDefaults::ShowHiddenFiles).toBool();
}

void Config::setShowHiddenFiles(bool show) {
    setValue(ConfigKeys::ShowHiddenFiles, show);
}

bool Config::followSymlinks() const {
    return value(ConfigKeys::FollowSymlinks, ConfigDefaults::FollowSymlinks).toBool();
}

void Config::setFollowSymlinks(bool follow) {
    setValue(ConfigKeys::FollowSymlinks, follow);
}

bool Config::confirmDelete() const {
    return value(ConfigKeys::ConfirmDelete, ConfigDefaults::ConfirmDelete).toBool();
}

void Config::setConfirmDelete(bool confirm) {
    setValue(ConfigKeys::ConfirmDelete, confirm);
}

bool Config::confirmOverwrite() const {
    return value(ConfigKeys::ConfirmOverwrite, ConfigDefaults::ConfirmOverwrite).toBool();
}

void Config::setConfirmOverwrite(bool confirm) {
    setValue(ConfigKeys::ConfirmOverwrite, confirm);
}

bool Config::preserveTimestamps() const {
    return value(ConfigKeys::PreserveTimestamps, ConfigDefaults::PreserveTimestamps).toBool();
}

void Config::setPreserveTimestamps(bool preserve) {
    setValue(ConfigKeys::PreserveTimestamps, preserve);
}

bool Config::preservePermissions() const {
    return value(ConfigKeys::PreservePermissions, ConfigDefaults::PreservePermissions).toBool();
}

void Config::setPreservePermissions(bool preserve) {
    setValue(ConfigKeys::PreservePermissions, preserve);
}

bool Config::autoOpenTransferDrawer() const {
    return value(ConfigKeys::AutoOpenTransferDrawer, ConfigDefaults::AutoOpenTransferDrawer).toBool();
}

void Config::setAutoOpenTransferDrawer(bool autoOpen) {
    setValue(ConfigKeys::AutoOpenTransferDrawer, autoOpen);
}

bool Config::autoClearCompleted() const {
    return value(ConfigKeys::AutoClearCompleted, ConfigDefaults::AutoClearCompleted).toBool();
}

void Config::setAutoClearCompleted(bool autoClear) {
    setValue(ConfigKeys::AutoClearCompleted, autoClear);
}

bool Config::ftpPassiveMode() const {
    return value(ConfigKeys::FtpPassiveMode, ConfigDefaults::FtpPassiveMode).toBool();
}

void Config::setFtpPassiveMode(bool passive) {
    setValue(ConfigKeys::FtpPassiveMode, passive);
}

bool Config::verifyHostKeys() const {
    return value(ConfigKeys::VerifyHostKeys, ConfigDefaults::VerifyHostKeys).toBool();
}

void Config::setVerifyHostKeys(bool verify) {
    setValue(ConfigKeys::VerifyHostKeys, verify);
}

QString Config::defaultSshKeyPath() const {
    return value(ConfigKeys::DefaultSshKeyPath, QString()).toString();
}

void Config::setDefaultSshKeyPath(const QString& path) {
    setValue(ConfigKeys::DefaultSshKeyPath, path);
}

bool Config::saveWindowState() const {
    return value(ConfigKeys::SaveWindowState, ConfigDefaults::SaveWindowState).toBool();
}

void Config::setSaveWindowState(bool save) {
    setValue(ConfigKeys::SaveWindowState, save);
}

bool Config::restoreLastSession() const {
    return value(ConfigKeys::RestoreLastSession, ConfigDefaults::RestoreLastSession).toBool();
}

void Config::setRestoreLastSession(bool restore) {
    setValue(ConfigKeys::RestoreLastSession, restore);
}

QString Config::defaultLocalDirectory() const {
    return value(ConfigKeys::DefaultLocalDirectory, QDir::homePath()).toString();
}

void Config::setDefaultLocalDirectory(const QString& path) {
    setValue(ConfigKeys::DefaultLocalDirectory, path);
}

int Config::bandwidthLimit() const {
    return value(ConfigKeys::BandwidthLimit, ConfigDefaults::BandwidthLimit).toInt();
}

void Config::setBandwidthLimit(int bytesPerSecond) {
    setValue(ConfigKeys::BandwidthLimit, qMax(0, bytesPerSecond));
}

bool Config::bandwidthLimitEnabled() const {
    return value(ConfigKeys::BandwidthLimitEnabled, ConfigDefaults::BandwidthLimitEnabled).toBool();
}

void Config::setBandwidthLimitEnabled(bool enabled) {
    setValue(ConfigKeys::BandwidthLimitEnabled, enabled);
}

QByteArray Config::windowGeometry() const {
    return value(ConfigKeys::WindowGeometry).toByteArray();
}

void Config::setWindowGeometry(const QByteArray& geometry) {
    setValue(ConfigKeys::WindowGeometry, geometry);
}

QByteArray Config::windowState() const {
    return value(ConfigKeys::WindowState).toByteArray();
}

void Config::setWindowState(const QByteArray& state) {
    setValue(ConfigKeys::WindowState, state);
}

QByteArray Config::splitterState() const {
    return value(ConfigKeys::SplitterState).toByteArray();
}

void Config::setSplitterState(const QByteArray& state) {
    setValue(ConfigKeys::SplitterState, state);
}

QByteArray Config::browserSplitterState() const {
    return value(ConfigKeys::BrowserSplitterState).toByteArray();
}

void Config::setBrowserSplitterState(const QByteArray& state) {
    setValue(ConfigKeys::BrowserSplitterState, state);
}

QByteArray Config::workspaceSplitterState() const {
    return value(ConfigKeys::WorkspaceSplitterState).toByteArray();
}

void Config::setWorkspaceSplitterState(const QByteArray& state) {
    setValue(ConfigKeys::WorkspaceSplitterState, state);
}

TitleBarMode Config::titleBarMode() const {
    int raw = value(ConfigKeys::TitleBarMode, ConfigDefaults::TitleBarModeDefault).toInt();
    return static_cast<TitleBarMode>(qBound(0, raw, 2));
}

void Config::setTitleBarMode(TitleBarMode mode) {
    setValue(ConfigKeys::TitleBarMode, static_cast<int>(mode));
}

bool Config::sidebarVisible() const {
    return value(ConfigKeys::SidebarVisible, ConfigDefaults::SidebarVisible).toBool();
}

void Config::setSidebarVisible(bool visible) {
    setValue(ConfigKeys::SidebarVisible, visible);
}

bool Config::localPaneVisible() const {
    return value(ConfigKeys::LocalPaneVisible, ConfigDefaults::LocalPaneVisible).toBool();
}

void Config::setLocalPaneVisible(bool visible) {
    setValue(ConfigKeys::LocalPaneVisible, visible);
}

bool Config::transferDrawerExpanded() const {
    return value(ConfigKeys::TransferDrawerExpanded, ConfigDefaults::TransferDrawerExpanded).toBool();
}

void Config::setTransferDrawerExpanded(bool expanded) {
    setValue(ConfigKeys::TransferDrawerExpanded, expanded);
}

void Config::ensureDirectoriesExist() {
    QDir().mkpath(configDir_);
    QDir().mkpath(dataDir_);
    QDir().mkpath(cacheDir_);
}

QString Config::xdgPath(const QString& envVar, const QString& defaultPath) const {
    QString path = qEnvironmentVariable(envVar.toUtf8().constData());
    if (path.isEmpty()) {
        return defaultPath;
    }
    return path;
}

} // namespace cove
