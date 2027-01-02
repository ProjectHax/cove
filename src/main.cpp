#include "app/Application.hpp"
#include "core/config/Config.hpp"
#include "managers/ConnectionManager.hpp"
#include "managers/TransferManager.hpp"
#include "ui/MainWindow.hpp"
#include "ui/widgets/BookmarkDialog.hpp"
#include "ui/widgets/ConnectionDialog.hpp"
#include "ui/widgets/RemoteSessionTabs.hpp"
#include "ui/widgets/SettingsDialog.hpp"

#include <QCommandLineParser>
#include <QDebug>
#include <QDir>
#include <QGuiApplication>
#include <QMenu>
#include <QPointer>
#include <QStandardPaths>
#include <QTimer>

#include <cstdio>

int main(int argc, char* argv[]) {
#if defined(Q_OS_LINUX)
    // Qt's qgtk3 platform theme loads GTK3 purely for desktop metrics/dialogs;
    // disable GTK's redundant atk-bridge so stale AT-SPI sockets don't spam
    // dbind-WARNING (Qt's own AT-SPI bridge remains unaffected).
    if (!qEnvironmentVariableIsSet("NO_AT_BRIDGE")) {
        qputenv("NO_AT_BRIDGE", "1");
    }
#endif

    if (!QStandardPaths::locate(QStandardPaths::ApplicationsLocation, QStringLiteral("cove.desktop")).isEmpty()) {
        QGuiApplication::setDesktopFileName(QStringLiteral("cove"));
    }

    cove::Application app(argc, argv);

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Multi-protocol file transfer client"));
    parser.addHelpOption();
    parser.addVersionOption();

    QCommandLineOption debugOption(
        QStringList() << QStringLiteral("d") << QStringLiteral("debug"),
        QStringLiteral("Enable debug output"));
    parser.addOption(debugOption);

    QCommandLineOption configDirOption(
        QStringLiteral("config-dir"),
        QStringLiteral("Store settings, bookmarks, and cache in <dir>"),
        QStringLiteral("dir"));
    parser.addOption(configDirOption);

    QCommandLineOption connectOption(
        QStringList() << QStringLiteral("c") << QStringLiteral("connect"),
        QStringLiteral("Connect to <url> on startup"),
        QStringLiteral("url"));
    parser.addOption(connectOption);

    QCommandLineOption bookmarkOption(
        QStringList() << QStringLiteral("b") << QStringLiteral("bookmark"),
        QStringLiteral("Open bookmark <name> (server or local folder) on startup"),
        QStringLiteral("name"));
    parser.addOption(bookmarkOption);

    QCommandLineOption themeOption(
        QStringLiteral("theme"),
        QStringLiteral("Override theme for this run (system, light, dark)"),
        QStringLiteral("mode"));
    parser.addOption(themeOption);

    QCommandLineOption titleBarOption(
        QStringLiteral("titlebar"),
        QStringLiteral("Override title bar mode for this run (auto, integrated, system)"),
        QStringLiteral("mode"));
    parser.addOption(titleBarOption);

    QCommandLineOption grabOption(
        QStringLiteral("grab"),
        QStringLiteral("Render the main window, save a PNG screenshot to <file>, and exit"),
        QStringLiteral("file"));
    parser.addOption(grabOption);

    QCommandLineOption sizeOption(
        QStringLiteral("size"),
        QStringLiteral("Initial window size as WxH (e.g. 1360x840)"),
        QStringLiteral("WxH"));
    parser.addOption(sizeOption);

    QCommandLineOption delayOption(
        QStringLiteral("delay"),
        QStringLiteral("Milliseconds to wait before capturing with --grab (default 400)"),
        QStringLiteral("ms"));
    parser.addOption(delayOption);

    parser.process(app);

    if (parser.isSet(configDirOption)) {
        cove::Config::setOverrideDir(parser.value(configDirOption));
    }

    if (parser.isSet(debugOption)) {
        qSetMessagePattern(QStringLiteral("[%{time}] %{type}: %{message} (%{file}:%{line})"));
    } else {
        qInstallMessageHandler([](QtMsgType type, const QMessageLogContext&, const QString& msg) {
            if (type == QtDebugMsg)
                return;
            std::fprintf(stderr, "%s\n", qPrintable(msg));
        });
    }

    std::optional<cove::ThemeMode> themeOverride;
    if (parser.isSet(themeOption)) {
        const QString v = parser.value(themeOption).toLower();
        if (v == QLatin1String("light"))
            themeOverride = cove::ThemeMode::Light;
        else if (v == QLatin1String("dark"))
            themeOverride = cove::ThemeMode::Dark;
        else if (v == QLatin1String("system") || v == QLatin1String("auto"))
            themeOverride = cove::ThemeMode::System;
    }

    std::optional<cove::TitleBarMode> titleBarOverride;
    if (parser.isSet(titleBarOption)) {
        const QString v = parser.value(titleBarOption).toLower();
        if (v == QLatin1String("integrated"))
            titleBarOverride = cove::TitleBarMode::Integrated;
        else if (v == QLatin1String("system"))
            titleBarOverride = cove::TitleBarMode::System;
        else if (v == QLatin1String("auto"))
            titleBarOverride = cove::TitleBarMode::Auto;
    }

    app.initialize(themeOverride, titleBarOverride);

    QPointer<cove::MainWindow> mw(app.mainWindow());

    if (parser.isSet(sizeOption) && mw) {
        const QStringList parts = parser.value(sizeOption).toLower().split(QLatin1Char('x'));
        if (parts.size() == 2) {
            bool wOk = false, hOk = false;
            const int w = parts[0].toInt(&wOk);
            const int h = parts[1].toInt(&hOk);
            if (wOk && hOk && w >= 640 && h >= 480) {
                mw->resize(w, h);
            }
        }
    }

    if (parser.isSet(connectOption) && mw) {
        const QString url = parser.value(connectOption);
        QTimer::singleShot(0, mw, [mw, url]() {
            if (mw) mw->connectUrl(url);
        });
    }

    if (parser.isSet(bookmarkOption) && mw) {
        const QString bookmarkName = parser.value(bookmarkOption);
        QTimer::singleShot(0, mw, [mw, bookmarkName]() {
            if (mw) mw->connectBookmarkByName(bookmarkName);
        });
    }

    if (mw && !parser.isSet(connectOption) && !parser.isSet(bookmarkOption) && !parser.isSet(grabOption)) {
        mw->restoreLastSession();
    }

    if (parser.isSet(grabOption) && mw) {
        const QString outFile = parser.value(grabOption);
        const QString grabTarget = qEnvironmentVariable("COVE_GRAB_TARGET");
        const QString grabTransfers = qEnvironmentVariable("COVE_GRAB_TRANSFERS");
        bool delayOk = false;
        const int grabDelay = parser.isSet(delayOption)
            ? qMax(100, parser.value(delayOption).toInt(&delayOk))
            : 400;

        if (!grabTransfers.isEmpty()) {
            QTimer::singleShot(600, mw, [mw, grabTransfers]() {
                if (!mw || !mw->remoteTabs())
                    return;
                const cove::ConnectionId id = mw->remoteTabs()->activeConnectionId();
                auto handler = cove::ConnectionManager::instance().getHandler(id);
                if (!handler)
                    return;
                mw->setTransferDrawerExpanded(true);
                const QStringList specs = grabTransfers.split(QLatin1Char(';'), Qt::SkipEmptyParts);
                for (const QString& spec : specs) {
                    const QStringList fields = spec.split(QLatin1Char('|'));
                    if (fields.size() != 3)
                        continue;
                    if (fields[0] == QLatin1String("download")) {
                        cove::TransferManager::instance().queueDownload(handler, fields[1], fields[2]);
                    } else if (fields[0] == QLatin1String("upload")) {
                        cove::TransferManager::instance().queueUpload(handler, fields[1], fields[2]);
                    }
                }
            });
        }

        QTimer::singleShot(grabDelay, &app, [mw, outFile, grabTarget]() {
            if (!mw) {
                QApplication::quit();
                return;
            }
            if (grabTarget == QLatin1String("menu") && mw->appMenu()) {
                QMenu* menu = mw->appMenu();
                menu->popup(mw->mapToGlobal(QPoint(40, 44)));
                if (!menu->actions().isEmpty()) {
                    menu->setActiveAction(menu->actions().constFirst());
                }
                QTimer::singleShot(120, menu, [menu, outFile]() {
                    menu->grab().save(outFile);
                    menu->close();
                    QApplication::quit();
                });
                return;
            }
            if (grabTarget.startsWith(QStringLiteral("bookmark"))) {
                auto* dlg = new cove::BookmarkDialog(mw);
                if (grabTarget == QLatin1String("bookmark:s3")) {
                    cove::Bookmark bm;
                    bm.setName(QStringLiteral("Production Backups"));
                    bm.setProtocol(cove::Protocol::S3);
                    bm.setHost(QStringLiteral("s3.us-east-1.amazonaws.com"));
                    bm.setPort(443);
                    bm.setS3Region(QStringLiteral("us-east-1"));
                    dlg->setBookmark(bm);
                    dlg->setWindowTitle(QStringLiteral("New Bookmark"));
                } else if (grabTarget == QLatin1String("bookmark:local")) {
                    dlg->setBookmark(cove::Bookmark::localFolder(QDir::homePath(), QStringLiteral("Home")));
                    dlg->setWindowTitle(QStringLiteral("New Bookmark"));
                }
                dlg->show();
                QTimer::singleShot(150, dlg, [dlg, outFile]() {
                    dlg->grab().save(outFile);
                    dlg->close();
                    dlg->deleteLater();
                    QApplication::quit();
                });
                return;
            }
            if (grabTarget.startsWith(QStringLiteral("connect"))) {
                auto* dlg = new cove::ConnectionDialog(mw);
                if (grabTarget == QLatin1String("connect:s3")) {
                    cove::ConnectionParams p;
                    p.protocol = cove::Protocol::S3;
                    p.host = QStringLiteral("localhost");
                    p.port = 65535;
                    p.s3Region = QStringLiteral("us-east-1");
                    dlg->setConnectionParams(p);
                }
                dlg->show();
                QTimer::singleShot(150, dlg, [dlg, outFile]() {
                    dlg->grab().save(outFile);
                    dlg->close();
                    dlg->deleteLater();
                    QApplication::quit();
                });
                return;
            }
            if (grabTarget.startsWith(QStringLiteral("settings"))) {
                int page = 0;
                if (grabTarget.contains(QLatin1Char(':')))
                    page = grabTarget.section(QLatin1Char(':'), 1, 1).toInt();
                auto* dlg = new cove::SettingsDialog(mw);
                dlg->selectPage(page);
                dlg->show();
                QTimer::singleShot(150, dlg, [dlg, outFile]() {
                    dlg->grab().save(outFile);
                    dlg->close();
                    dlg->deleteLater();
                    QApplication::quit();
                });
                return;
            }
            if (grabTarget == QLatin1String("transfers")) {
                mw->setTransferDrawerExpanded(true);
            }
            mw->grab().save(outFile);
            QApplication::quit();
        });
    }

    return app.exec();
}
