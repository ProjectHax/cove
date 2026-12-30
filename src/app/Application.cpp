#include "app/Application.hpp"

#include "core/config/Config.hpp"
#include "core/utils/ThemeManager.hpp"
#include "managers/BookmarkManager.hpp"
#include "managers/ConnectionManager.hpp"
#include "managers/CredentialManager.hpp"
#include "managers/TransferManager.hpp"
#include "ui/MainWindow.hpp"
#include "ui/chrome/HeaderFit.hpp"

#include <QIcon>
#include <QLibraryInfo>
#include <QLocale>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <atomic>
#include <csignal>

#ifdef Q_OS_UNIX
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace cove {

namespace {
Application* s_instance = nullptr;
#ifdef Q_OS_UNIX
std::atomic<int> s_sigWriteFd{-1};

void unixSignalHandler(int sig) {
    const int fd = s_sigWriteFd.load(std::memory_order_relaxed);
    if (fd >= 0) {
        const ssize_t ignored = ::write(fd, &sig, sizeof(sig));
        (void)ignored;
    }
}
#endif
} // namespace

Application::Application(int& argc, char** argv)
    : QApplication(argc, argv)
{
    s_instance = this;

    setApplicationName(QStringLiteral("Cove"));
    setApplicationDisplayName(QStringLiteral("Cove"));
    setApplicationVersion(QStringLiteral("0.1.0"));
    setOrganizationName(QStringLiteral("Cove"));
    setOrganizationDomain(QStringLiteral("cove.app"));

    QIcon appIcon;
    appIcon.addFile(QStringLiteral(":/icons/cove-16.png"), QSize(16, 16));
    appIcon.addFile(QStringLiteral(":/icons/cove-24.png"), QSize(24, 24));
    appIcon.addFile(QStringLiteral(":/icons/cove-32.png"), QSize(32, 32));
    appIcon.addFile(QStringLiteral(":/icons/cove-48.png"), QSize(48, 48));
    appIcon.addFile(QStringLiteral(":/icons/cove-64.png"), QSize(64, 64));
    appIcon.addFile(QStringLiteral(":/icons/cove-128.png"), QSize(128, 128));
    appIcon.addFile(QStringLiteral(":/icons/cove-256.png"), QSize(256, 256));
    appIcon.addFile(QStringLiteral(":/icons/cove-512.png"), QSize(512, 512));
    setWindowIcon(appIcon);
}

Application::~Application() {
    shutdown();
    cleanupSignalHandlers();
    s_instance = nullptr;
}

Application* Application::instance() { return s_instance; }
MainWindow* Application::mainWindow() const { return mainWindow_.get(); }
Config& Application::config() { return Config::instance(); }
BookmarkManager& Application::bookmarkManager() { return BookmarkManager::instance(); }
ConnectionManager& Application::connectionManager() { return ConnectionManager::instance(); }
TransferManager& Application::transferManager() { return TransferManager::instance(); }
CredentialManager& Application::credentialManager() { return CredentialManager::instance(); }

void Application::initialize(std::optional<ThemeMode> themeOverride,
                             std::optional<TitleBarMode> titleBarOverride) {
    setupSignalHandlers();
    loadTranslations();
    initializeManagers();

    // Restore saved theme mode (or apply CLI override) before creating widgets
    ThemeManager& theme = ThemeManager::instance();
    const int savedMode = Config::instance().value(ConfigKeys::ThemeMode, 0).toInt();
    const ThemeMode mode = themeOverride.value_or(static_cast<ThemeMode>(qBound(0, savedMode, 2)));
    theme.setThemeMode(mode);
    theme.applyTheme();

    HeaderFitter::install();

    mainWindow_ = std::make_unique<MainWindow>(titleBarOverride);
    mainWindow_->show();
}

void Application::shutdown() {
    if (shuttingDown_) {
        return;
    }
    shuttingDown_ = true;

    Q_EMIT aboutToShutdown();

    TransferManager::instance().cancelAll();
    ConnectionManager::instance().disconnectAll();
}

void Application::initializeManagers() {
    BookmarkManager::instance();
    CredentialManager::instance();
}

void Application::setupSignalHandlers() {
#ifdef Q_OS_UNIX
    if (::socketpair(AF_UNIX, SOCK_STREAM, 0, sigFd_) != 0) {
        return;
    }
    ::fcntl(sigFd_[0], F_SETFL, O_NONBLOCK);
    ::fcntl(sigFd_[1], F_SETFL, O_NONBLOCK);
    ::fcntl(sigFd_[0], F_SETFD, FD_CLOEXEC);
    ::fcntl(sigFd_[1], F_SETFD, FD_CLOEXEC);

    s_sigWriteFd.store(sigFd_[0], std::memory_order_release);

    sigNotifier_ = new QSocketNotifier(sigFd_[1], QSocketNotifier::Read, this);
    connect(sigNotifier_, &QSocketNotifier::activated, this, &Application::onUnixSignal);

    struct sigaction sa{};
    sa.sa_handler = unixSignalHandler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0; // Do not set SA_RESTART so blocking syscalls notice termination promptly
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);
#endif
}

void Application::cleanupSignalHandlers() {
#ifdef Q_OS_UNIX
    s_sigWriteFd.store(-1, std::memory_order_release);
    std::signal(SIGINT, SIG_DFL);
    std::signal(SIGTERM, SIG_DFL);

    if (sigNotifier_) {
        sigNotifier_->setEnabled(false);
        delete sigNotifier_;
        sigNotifier_ = nullptr;
    }
    if (sigFd_[0] >= 0) {
        ::close(sigFd_[0]);
        sigFd_[0] = -1;
    }
    if (sigFd_[1] >= 0) {
        ::close(sigFd_[1]);
        sigFd_[1] = -1;
    }
#endif
}

void Application::onUnixSignal() {
#ifdef Q_OS_UNIX
    if (sigNotifier_) {
        sigNotifier_->setEnabled(false);
    }

    int sig = 0;
    const ssize_t n = ::read(sigFd_[1], &sig, sizeof(sig));
    if (mainWindow_) {
        mainWindow_->close();
    }
    shutdown();
    exit(n == static_cast<ssize_t>(sizeof(sig)) && sig > 0 ? (128 + sig) : 0);
#endif
}

void Application::loadTranslations() {
    const QLocale locale = QLocale::system();

    const QString qtTranslationsPath = QLibraryInfo::path(QLibraryInfo::TranslationsPath);
    if (qtTranslator_.load(locale, QStringLiteral("qtbase"), QStringLiteral("_"), qtTranslationsPath)) {
        installTranslator(&qtTranslator_);
    }

    const QStringList searchPaths = {
        QCoreApplication::applicationDirPath() + QStringLiteral("/../Resources/translations"),
        QCoreApplication::applicationDirPath() + QStringLiteral("/../share/cove/translations"),
        QCoreApplication::applicationDirPath() + QStringLiteral("/translations"),
        QCoreApplication::applicationDirPath() + QStringLiteral("/../translations"),
        QStringLiteral(":/translations"),
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/translations")
    };

    for (const QString& path : searchPaths) {
        if (appTranslator_.load(locale, QStringLiteral("cove"), QStringLiteral("_"), path)) {
            installTranslator(&appTranslator_);
            break;
        }
    }
}

} // namespace cove
