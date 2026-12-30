#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QPalette>
#include <QString>
#if defined(Q_OS_LINUX)
#include <QDBusVariant>
#endif

#include <optional>

namespace cove {

// Detects whether the desktop prefers a dark color scheme and tracks live
// changes (xdg-desktop-portal on Linux, KDE/XFCE/GNOME/GTK fallbacks, Qt
// styleHints on all platforms).
class SystemAppearance : public QObject {
    Q_OBJECT

public:
    explicit SystemAppearance(const QPalette& startupPalette, QObject* parent = nullptr);

    [[nodiscard]] bool prefersDark() const { return dark_; }
    [[nodiscard]] QString source() const { return source_; }
    void setIgnoreQtColorScheme(bool ignore) { ignoreQtScheme_ = ignore; }

Q_SIGNALS:
    void changed(bool dark);

#if defined(Q_OS_LINUX)
private Q_SLOTS:
    void onPortalSettingChanged(const QString& ns, const QString& key, const QDBusVariant& value);
#endif

private:
    void refresh();
    void set(bool dark, const QString& source);
    void watchFiles();
    void queryPortalAsync();

    std::optional<bool> fromKde() const;
    std::optional<bool> fromXfce() const;
    std::optional<bool> fromGsettings() const;
    std::optional<bool> fromGtk() const;
    std::optional<bool> fromQt() const;

    QPalette startupPalette_;
    QFileSystemWatcher watcher_;
    int portalScheme_ = -1; // -1 unknown, 0 no preference, 1 dark, 2 light
    bool dark_ = false;
    bool ignoreQtScheme_ = false;
    QString source_;
};

} // namespace cove
