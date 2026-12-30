#include "core/utils/SystemAppearance.hpp"

#include <QColor>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QStyleHints>

#if defined(Q_OS_LINUX)
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#endif

#include <cstdio>

namespace cove {

namespace {

#if defined(Q_OS_LINUX)
const QString kPortalService = QStringLiteral("org.freedesktop.portal.Desktop");
const QString kPortalPath = QStringLiteral("/org/freedesktop/portal/desktop");
const QString kSettingsIface = QStringLiteral("org.freedesktop.portal.Settings");

bool nameLooksDark(const QString& name) {
    return name.contains(QLatin1String("dark"), Qt::CaseInsensitive);
}

std::optional<QString> runQuick(const QString& program, const QStringList& args) {
    if (QStandardPaths::findExecutable(program).isEmpty())
        return std::nullopt;
    QProcess p;
    p.start(program, args);
    if (!p.waitForFinished(400) || p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
        p.kill();
        p.waitForFinished(200);
        return std::nullopt;
    }
    return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
}

QString desktop() {
    return qEnvironmentVariable("XDG_CURRENT_DESKTOP").toUpper();
}

QString configPath(const QString& rel) {
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QLatin1Char('/') + rel;
}

int unwrapScheme(QVariant v) {
    for (int i = 0; i < 3 && v.canConvert<QDBusVariant>(); ++i)
        v = v.value<QDBusVariant>().variant();
    bool ok = false;
    const uint u = v.toUInt(&ok);
    return ok ? static_cast<int>(u) : -1;
}
#endif

} // namespace

SystemAppearance::SystemAppearance(const QPalette& startupPalette, QObject* parent)
    : QObject(parent)
    , startupPalette_(startupPalette)
{
#if defined(Q_OS_LINUX)
    QDBusConnection::sessionBus().connect(
        kPortalService, kPortalPath, kSettingsIface,
        QStringLiteral("SettingChanged"), this,
        SLOT(onPortalSettingChanged(QString, QString, QDBusVariant)));
#endif

#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged,
            this, [this] { refresh(); });
#endif

#if defined(Q_OS_LINUX)
    connect(&watcher_, &QFileSystemWatcher::fileChanged, this, [this] {
        watchFiles();
        refresh();
    });
    connect(&watcher_, &QFileSystemWatcher::directoryChanged, this, [this] {
        watchFiles();
        refresh();
    });
    watchFiles();
#endif

    refresh();
    queryPortalAsync();
}

void SystemAppearance::watchFiles() {
#if defined(Q_OS_LINUX)
    const QStringList dirs = {
        configPath(QString()),
        configPath(QStringLiteral("gtk-3.0")),
        configPath(QStringLiteral("gtk-4.0"))
    };
    for (const QString& d : dirs) {
        const QString clean = QDir::cleanPath(d);
        if (QDir(clean).exists() && !watcher_.directories().contains(clean))
            watcher_.addPath(clean);
    }

    const QStringList files = {
        configPath(QStringLiteral("kdeglobals")),
        configPath(QStringLiteral("gtk-3.0/settings.ini")),
        configPath(QStringLiteral("gtk-4.0/settings.ini"))
    };
    for (const QString& f : files) {
        if (QFile::exists(f) && !watcher_.files().contains(f))
            watcher_.addPath(f);
    }
#endif
}

void SystemAppearance::queryPortalAsync() {
#if defined(Q_OS_LINUX)
    QDBusMessage msg = QDBusMessage::createMethodCall(
        kPortalService, kPortalPath, kSettingsIface, QStringLiteral("ReadOne"));
    msg << QStringLiteral("org.freedesktop.appearance") << QStringLiteral("color-scheme");
    auto* w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg, 2000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* watcher) {
        watcher->deleteLater();
        const QDBusMessage reply = watcher->reply();
        if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
            portalScheme_ = unwrapScheme(reply.arguments().constFirst());
            refresh();
            return;
        }
        if (reply.errorName() == QLatin1String("org.freedesktop.DBus.Error.UnknownMethod")) {
            QDBusMessage old = QDBusMessage::createMethodCall(
                kPortalService, kPortalPath, kSettingsIface, QStringLiteral("Read"));
            old << QStringLiteral("org.freedesktop.appearance") << QStringLiteral("color-scheme");
            auto* w2 = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(old, 2000), this);
            connect(w2, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* watcher2) {
                watcher2->deleteLater();
                const QDBusMessage r = watcher2->reply();
                if (r.type() == QDBusMessage::ReplyMessage && !r.arguments().isEmpty()) {
                    portalScheme_ = unwrapScheme(r.arguments().constFirst());
                    refresh();
                }
            });
        }
    });
#endif
}

#if defined(Q_OS_LINUX)
void SystemAppearance::onPortalSettingChanged(const QString& ns, const QString& key, const QDBusVariant& value) {
    if (ns == QLatin1String("org.freedesktop.appearance") && key == QLatin1String("color-scheme")) {
        portalScheme_ = unwrapScheme(QVariant::fromValue(value));
        refresh();
    } else if (ns == QLatin1String("org.gnome.desktop.interface") ||
               ns == QLatin1String("org.kde.kdeglobals.General")) {
        refresh();
    }
}
#endif

std::optional<bool> SystemAppearance::fromKde() const {
#if defined(Q_OS_LINUX)
    const QString path = configPath(QStringLiteral("kdeglobals"));
    if (!QFile::exists(path))
        return std::nullopt;
    QSettings kde(path, QSettings::IniFormat);
    const QStringList rgb = kde.value(QStringLiteral("Colors:Window/BackgroundNormal")).toStringList();
    if (rgb.size() >= 3)
        return QColor(rgb[0].toInt(), rgb[1].toInt(), rgb[2].toInt()).lightness() < 128;
    const QString scheme = kde.value(QStringLiteral("General/ColorScheme")).toString();
    if (!scheme.isEmpty())
        return nameLooksDark(scheme);
#endif
    return std::nullopt;
}

std::optional<bool> SystemAppearance::fromGsettings() const {
#if defined(Q_OS_LINUX)
    const QString d = desktop();
    struct Schema {
        const char* desktop;
        const char* schema;
    };
    static const Schema schemas[] = {
        {"CINNAMON", "org.cinnamon.desktop.interface"},
        {"MATE", "org.mate.interface"},
        {"", "org.gnome.desktop.interface"}
    };
    for (const Schema& s : schemas) {
        if (*s.desktop && !d.contains(QLatin1String(s.desktop)))
            continue;
        if (QByteArray(s.schema) == "org.gnome.desktop.interface") {
            if (auto v = runQuick(QStringLiteral("gsettings"),
                                  {QStringLiteral("get"), QLatin1String(s.schema), QStringLiteral("color-scheme")})) {
                if (v->contains(QLatin1String("prefer-dark")))
                    return true;
                if (v->contains(QLatin1String("prefer-light")))
                    return false;
            }
        }
        if (auto v = runQuick(QStringLiteral("gsettings"),
                              {QStringLiteral("get"), QLatin1String(s.schema), QStringLiteral("gtk-theme")})) {
            if (!v->isEmpty())
                return nameLooksDark(*v);
        }
    }
#endif
    return std::nullopt;
}

std::optional<bool> SystemAppearance::fromXfce() const {
#if defined(Q_OS_LINUX)
    if (!desktop().contains(QLatin1String("XFCE")))
        return std::nullopt;
    if (auto v = runQuick(QStringLiteral("xfconf-query"),
                          {QStringLiteral("-c"), QStringLiteral("xsettings"),
                           QStringLiteral("-p"), QStringLiteral("/Net/ThemeName")})) {
        if (!v->isEmpty())
            return nameLooksDark(*v);
    }
#endif
    return std::nullopt;
}

std::optional<bool> SystemAppearance::fromGtk() const {
#if defined(Q_OS_LINUX)
    const QString env = qEnvironmentVariable("GTK_THEME");
    if (!env.isEmpty())
        return nameLooksDark(env);
    for (const char* rel : {"gtk-4.0/settings.ini", "gtk-3.0/settings.ini"}) {
        const QString path = configPath(QLatin1String(rel));
        if (!QFile::exists(path))
            continue;
        QSettings ini(path, QSettings::IniFormat);
        const QVariant prefer = ini.value(QStringLiteral("Settings/gtk-application-prefer-dark-theme"));
        if (prefer.isValid()) {
            const QString p = prefer.toString().toLower();
            if (p == QLatin1String("true") || p == QLatin1String("1"))
                return true;
        }
        const QString theme = ini.value(QStringLiteral("Settings/gtk-theme-name")).toString();
        if (!theme.isEmpty())
            return nameLooksDark(theme);
    }
#endif
    return std::nullopt;
}

std::optional<bool> SystemAppearance::fromQt() const {
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    const Qt::ColorScheme cs = QGuiApplication::styleHints()->colorScheme();
    if (cs == Qt::ColorScheme::Dark)
        return true;
    if (cs == Qt::ColorScheme::Light)
        return false;
#endif
    return std::nullopt;
}

void SystemAppearance::refresh() {
    if (portalScheme_ == 1)
        return set(true, tr("desktop portal (color-scheme: dark)"));
    if (portalScheme_ == 2)
        return set(false, tr("desktop portal (color-scheme: light)"));
    if (auto v = fromKde())
        return set(*v, tr("KDE color scheme"));
    if (auto v = fromXfce())
        return set(*v, tr("XFCE theme"));
    if (auto v = fromGsettings())
        return set(*v, tr("GNOME/GTK desktop settings"));
    if (auto v = fromGtk())
        return set(*v, tr("GTK settings"));
    if (!ignoreQtScheme_) {
        if (auto v = fromQt())
            return set(*v, tr("Qt platform theme"));
    }
    if (source_.isEmpty()) {
        return set(startupPalette_.color(QPalette::Window).lightness() < 128, tr("system palette"));
    }
}

void SystemAppearance::set(bool dark, const QString& source) {
    const bool changedValue = dark != dark_ || source_.isEmpty();
    dark_ = dark;
    source_ = source;
    if (qEnvironmentVariableIsSet("COVE_DEBUG_THEME"))
        std::fprintf(stderr, "cove: system appearance %s (from %s)\n", dark ? "dark" : "light", qPrintable(source));
    if (changedValue)
        Q_EMIT changed(dark);
}

} // namespace cove
