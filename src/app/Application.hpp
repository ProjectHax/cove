#pragma once

#include "core/Types.hpp"
#include "core/utils/ThemeManager.hpp"

#include <QApplication>
#include <QTranslator>
#include <memory>
#include <optional>

class QSocketNotifier;

namespace cove {

class MainWindow;
class Config;
class BookmarkManager;
class ConnectionManager;
class TransferManager;
class CredentialManager;

class Application : public QApplication {
    Q_OBJECT

public:
    Application(int& argc, char** argv);
    ~Application() override;

    static Application* instance();

    [[nodiscard]] MainWindow* mainWindow() const;
    [[nodiscard]] Config& config();
    [[nodiscard]] BookmarkManager& bookmarkManager();
    [[nodiscard]] ConnectionManager& connectionManager();
    [[nodiscard]] TransferManager& transferManager();
    [[nodiscard]] CredentialManager& credentialManager();

    void initialize(std::optional<ThemeMode> themeOverride = std::nullopt,
                    std::optional<TitleBarMode> titleBarOverride = std::nullopt);
    void shutdown();

Q_SIGNALS:
    void aboutToShutdown();

private:
    void initializeManagers();
    void setupSignalHandlers();
    void cleanupSignalHandlers();
    void onUnixSignal();
    void loadTranslations();

    std::unique_ptr<MainWindow> mainWindow_;
    QTranslator appTranslator_;
    QTranslator qtTranslator_;
    QSocketNotifier* sigNotifier_ = nullptr;
    int sigFd_[2] = {-1, -1};
    bool shuttingDown_ = false;
};

} // namespace cove
