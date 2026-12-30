#include "ui/widgets/SettingsDialog.hpp"

#include "core/config/Config.hpp"
#include "ui/theme/IconProvider.hpp"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStackedWidget>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

namespace cove {

namespace {

QWidget* wrapScrollPage(const QString& title, const QString& subtitle,
                        QVBoxLayout*& outContentLayout, QWidget* parent) {
    auto* scroll = new QScrollArea(parent);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->viewport()->setAutoFillBackground(false);

    auto* container = new QWidget(scroll);
    container->setAutoFillBackground(false);
    auto* layout = new QVBoxLayout(container);
    layout->setContentsMargins(24, 18, 24, 18);
    layout->setSpacing(12);

    auto* headCol = new QVBoxLayout;
    headCol->setContentsMargins(0, 0, 0, 4);
    headCol->setSpacing(2);

    auto* titleLbl = new QLabel(title, container);
    titleLbl->setObjectName(QStringLiteral("settingsPageTitle"));
    auto* subLbl = new QLabel(subtitle, container);
    subLbl->setObjectName(QStringLiteral("settingsPageSubtitle"));
    subLbl->setWordWrap(true);

    headCol->addWidget(titleLbl);
    headCol->addWidget(subLbl);
    layout->addLayout(headCol);

    scroll->setWidget(container);
    outContentLayout = layout;
    return scroll;
}

QLabel* makeSectionLabel(const QString& text, QWidget* parent) {
    auto* lbl = new QLabel(text.toUpper(), parent);
    lbl->setObjectName(QStringLiteral("sectionTitle"));
    lbl->setContentsMargins(2, 4, 0, 0);
    return lbl;
}

QFrame* createSettingsCard(QVBoxLayout*& outCardLayout, QWidget* parent) {
    auto* card = new QFrame(parent);
    card->setObjectName(QStringLiteral("settingsCard"));
    outCardLayout = new QVBoxLayout(card);
    outCardLayout->setContentsMargins(0, 0, 0, 0);
    outCardLayout->setSpacing(0);
    return card;
}

void addDividerIfNeeded(QVBoxLayout* cardLayout, QWidget* parent) {
    if (cardLayout->count() > 0) {
        auto* div = new QFrame(parent);
        div->setObjectName(QStringLiteral("settingsDivider"));
        cardLayout->addWidget(div);
    }
}

QLabel* addControlRow(QVBoxLayout* cardLayout, const QString& title,
                      const QString& hint, QWidget* control, QWidget* card) {
    addDividerIfNeeded(cardLayout, card);

    auto* rowWidget = new QWidget(card);
    auto* row = new QHBoxLayout(rowWidget);
    row->setContentsMargins(14, 10, 14, 10);
    row->setSpacing(14);

    auto* textCol = new QVBoxLayout;
    textCol->setContentsMargins(0, 0, 0, 0);
    textCol->setSpacing(2);

    auto* titleLbl = new QLabel(title, rowWidget);
    titleLbl->setObjectName(QStringLiteral("settingsRowTitle"));
    textCol->addWidget(titleLbl);

    QLabel* hintLbl = nullptr;
    if (!hint.isEmpty()) {
        hintLbl = new QLabel(hint, rowWidget);
        hintLbl->setObjectName(QStringLiteral("settingsRowHint"));
        hintLbl->setWordWrap(true);
        textCol->addWidget(hintLbl);
    }

    row->addLayout(textCol, 1);
    row->addWidget(control, 0, Qt::AlignVCenter);
    cardLayout->addWidget(rowWidget);
    return hintLbl;
}

void addStackedControlRow(QVBoxLayout* cardLayout, const QString& title,
                          const QString& hint, QWidget* control, QWidget* card) {
    addDividerIfNeeded(cardLayout, card);

    auto* rowWidget = new QWidget(card);
    auto* col = new QVBoxLayout(rowWidget);
    col->setContentsMargins(14, 11, 14, 12);
    col->setSpacing(6);

    auto* titleLbl = new QLabel(title, rowWidget);
    titleLbl->setObjectName(QStringLiteral("settingsRowTitle"));
    col->addWidget(titleLbl);

    if (!hint.isEmpty()) {
        auto* hintLbl = new QLabel(hint, rowWidget);
        hintLbl->setObjectName(QStringLiteral("settingsRowHint"));
        hintLbl->setWordWrap(true);
        col->addWidget(hintLbl);
    }

    col->addWidget(control);
    cardLayout->addWidget(rowWidget);
}

QCheckBox* addToggleRow(QVBoxLayout* cardLayout, const QString& title,
                        const QString& hint, QWidget* card) {
    auto* check = new QCheckBox(card);
    check->setObjectName(QStringLiteral("rowCheck"));
    check->setCursor(Qt::PointingHandCursor);
    addControlRow(cardLayout, title, hint, check, card);
    return check;
}

} // namespace

SettingsDialog::SettingsDialog(QWidget* parent)
    : ChromeDialog(parent, tr("Settings"))
{
    setupUi();
    loadFromConfig();
    setMinimumSize(680, 520);
    resize(740, 610);
}

void SettingsDialog::setupUi() {
    QVBoxLayout* root = body();
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // Main horizontal split: Left category rail + Right stacked pages
    auto* splitRow = new QHBoxLayout;
    splitRow->setContentsMargins(0, 0, 0, 0);
    splitRow->setSpacing(0);

    auto* navRail = new QWidget(this);
    navRail->setObjectName(QStringLiteral("settingsNavRail"));
    navRail->setAttribute(Qt::WA_StyledBackground, true);
    navRail->setFixedWidth(182);

    auto* navLayout = new QVBoxLayout(navRail);
    navLayout->setContentsMargins(10, 14, 10, 12);
    navLayout->setSpacing(4);

    navGroup_ = new QButtonGroup(this);
    navGroup_->setExclusive(true);

    auto addNavItem = [&](int id, const QString& iconName, const QString& label) {
        auto* btn = new QPushButton(icons::themed(iconName), QStringLiteral("  ") + label, navRail);
        btn->setObjectName(QStringLiteral("settingsNavBtn"));
        btn->setIconSize(QSize(16, 16));
        btn->setCheckable(true);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFocusPolicy(Qt::NoFocus);
        navGroup_->addButton(btn, id);
        navLayout->addWidget(btn);
    };

    addNavItem(AppearancePage, QStringLiteral("split-pane"), tr("Appearance"));
    addNavItem(BrowsingPage, QStringLiteral("folder-outline"), tr("Browsing"));
    addNavItem(TransfersPage, QStringLiteral("download"), tr("Transfers"));
    addNavItem(ConnectionsPage, QStringLiteral("connect"), tr("Connections"));

    navLayout->addStretch(1);

    auto* versionLbl = new QLabel(
        QStringLiteral("Cove %1").arg(QCoreApplication::applicationVersion()), navRail);
    versionLbl->setObjectName(QStringLiteral("faintLabel"));
    versionLbl->setContentsMargins(10, 0, 0, 0);
    navLayout->addWidget(versionLbl);

    pages_ = new QStackedWidget(this);
    pages_->addWidget(buildAppearancePage());
    pages_->addWidget(buildBrowsingPage());
    pages_->addWidget(buildTransfersPage());
    pages_->addWidget(buildConnectionsPage());

    connect(navGroup_, &QButtonGroup::idClicked, pages_, &QStackedWidget::setCurrentIndex);
    selectPage(AppearancePage);

    splitRow->addWidget(navRail);
    splitRow->addWidget(pages_, 1);
    root->addLayout(splitRow, 1);

    // Bottom footer bar
    auto* footer = new QFrame(this);
    footer->setObjectName(QStringLiteral("settingsFooter"));
    auto* footerLayout = new QHBoxLayout(footer);
    footerLayout->setContentsMargins(16, 11, 16, 11);
    footerLayout->setSpacing(8);

    auto* defaultsBtn = new QPushButton(tr("Restore Defaults"), footer);
    defaultsBtn->setObjectName(QStringLiteral("ghost"));
    defaultsBtn->setCursor(Qt::PointingHandCursor);
    connect(defaultsBtn, &QPushButton::clicked, this, &SettingsDialog::loadDefaults);

    auto* cancelBtn = new QPushButton(tr("Cancel"), footer);
    cancelBtn->setCursor(Qt::PointingHandCursor);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);

    auto* saveBtn = new QPushButton(tr("Save Settings"), footer);
    saveBtn->setObjectName(QStringLiteral("primary"));
    saveBtn->setDefault(true);
    saveBtn->setCursor(Qt::PointingHandCursor);
    connect(saveBtn, &QPushButton::clicked, this, &QDialog::accept);

    footerLayout->addWidget(defaultsBtn);
    footerLayout->addStretch(1);
    footerLayout->addWidget(cancelBtn);
    footerLayout->addWidget(saveBtn);
    root->addWidget(footer);
}

QWidget* SettingsDialog::buildAppearancePage() {
    QVBoxLayout* content = nullptr;
    QWidget* page = wrapScrollPage(
        tr("Appearance"),
        tr("Customize theme, window chrome, and workspace behavior."),
        content, pages_);

    content->addWidget(makeSectionLabel(tr("Interface"), page));

    QVBoxLayout* card1Layout = nullptr;
    QFrame* card1 = createSettingsCard(card1Layout, page);

    themeCombo_ = new QComboBox(card1);
    themeCombo_->setMinimumWidth(196);
    themeCombo_->addItem(
        ThemeManager::instance().systemPrefersDark() ? tr("Automatic (dark)") : tr("Automatic (light)"),
        static_cast<int>(ThemeMode::System));
    themeCombo_->addItem(tr("Light"), static_cast<int>(ThemeMode::Light));
    themeCombo_->addItem(tr("Dark"), static_cast<int>(ThemeMode::Dark));

    addControlRow(card1Layout,
                  tr("Theme"),
                  tr("Detected system appearance: %1.").arg(ThemeManager::instance().systemDescription()),
                  themeCombo_, card1);

    titleBarCombo_ = new QComboBox(card1);
    titleBarCombo_->setMinimumWidth(196);
    const TitleBarDecision autoTb = decideTitleBar(TitleBarMode::Auto);
    titleBarCombo_->addItem(tr("Cove's own (integrated)"), static_cast<int>(TitleBarMode::Integrated));
    titleBarCombo_->addItem(
        autoTb.integrated ? tr("Automatic (Cove's own)") : tr("Automatic (system)"),
        static_cast<int>(TitleBarMode::Auto));
    titleBarCombo_->addItem(tr("System"), static_cast<int>(TitleBarMode::System));

    addControlRow(card1Layout,
                  tr("Title bar style"),
                  tr("Automatic uses %1.").arg(autoTb.reason),
                  titleBarCombo_, card1);

    content->addWidget(card1);

    content->addWidget(makeSectionLabel(tr("Workspace"), page));

    QVBoxLayout* card2Layout = nullptr;
    QFrame* card2 = createSettingsCard(card2Layout, page);

    saveWindowStateCheck_ = addToggleRow(
        card2Layout,
        tr("Remember window size and layout"),
        tr("Restore window dimensions, splitter sizes, and visible panels on startup."),
        card2);

    restoreLastSessionCheck_ = addToggleRow(
        card2Layout,
        tr("Remember last paths and open sessions"),
        tr("Restore local and remote panel paths and reopen bookmark tabs on startup."),
        card2);

    autoOpenDrawerCheck_ = addToggleRow(
        card2Layout,
        tr("Open transfer drawer automatically"),
        tr("Expand the bottom transfer queue whenever a new upload or download begins."),
        card2);

    content->addWidget(card2);
    content->addStretch(1);
    return page;
}

QWidget* SettingsDialog::buildBrowsingPage() {
    QVBoxLayout* content = nullptr;
    QWidget* page = wrapScrollPage(
        tr("Browsing & Files"),
        tr("Configure default directories, file listing options, and safety confirmations."),
        content, pages_);

    content->addWidget(makeSectionLabel(tr("Default Locations"), page));

    QVBoxLayout* card1Layout = nullptr;
    QFrame* card1 = createSettingsCard(card1Layout, page);

    auto* dirRow = new QWidget(card1);
    auto* dirLayout = new QHBoxLayout(dirRow);
    dirLayout->setContentsMargins(0, 0, 0, 0);
    dirLayout->setSpacing(6);
    defaultLocalDirEdit_ = new QLineEdit(dirRow);
    defaultLocalDirEdit_->setPlaceholderText(QStringLiteral("~"));
    auto* browseBtn = new QPushButton(tr("Browse…"), dirRow);
    browseBtn->setCursor(Qt::PointingHandCursor);
    auto* homeBtn = new QPushButton(tr("Home"), dirRow);
    homeBtn->setObjectName(QStringLiteral("ghost"));
    homeBtn->setCursor(Qt::PointingHandCursor);
    dirLayout->addWidget(defaultLocalDirEdit_, 1);
    dirLayout->addWidget(browseBtn);
    dirLayout->addWidget(homeBtn);

    connect(browseBtn, &QPushButton::clicked, this, [this]() {
        const QString start = defaultLocalDirEdit_->text().isEmpty()
            ? QDir::homePath()
            : defaultLocalDirEdit_->text();
        const QString chosen = QFileDialog::getExistingDirectory(
            this, tr("Select Default Local Directory"), start);
        if (!chosen.isEmpty())
            defaultLocalDirEdit_->setText(chosen);
    });
    connect(homeBtn, &QPushButton::clicked, this, [this]() {
        defaultLocalDirEdit_->setText(QDir::homePath());
    });

    addStackedControlRow(card1Layout,
                         tr("Default local directory"),
                         tr("Initial folder opened in the local computer pane when Cove launches."),
                         dirRow, card1);

    content->addWidget(card1);

    content->addWidget(makeSectionLabel(tr("Directory Listing"), page));

    QVBoxLayout* card2Layout = nullptr;
    QFrame* card2 = createSettingsCard(card2Layout, page);

    showHiddenCheck_ = addToggleRow(
        card2Layout,
        tr("Show hidden files and folders"),
        tr("Display dotfiles and hidden system items in both local and remote panes."),
        card2);

    followSymlinksCheck_ = addToggleRow(
        card2Layout,
        tr("Follow remote symbolic links"),
        tr("Resolve symlink target metadata when listing remote SFTP directories."),
        card2);

    content->addWidget(card2);

    content->addWidget(makeSectionLabel(tr("Confirmations"), page));

    QVBoxLayout* card3Layout = nullptr;
    QFrame* card3 = createSettingsCard(card3Layout, page);

    confirmDeleteCheck_ = addToggleRow(
        card3Layout,
        tr("Confirm before deleting"),
        tr("Ask for confirmation before permanently removing local or remote items."),
        card3);

    confirmOverwriteCheck_ = addToggleRow(
        card3Layout,
        tr("Confirm before overwriting files"),
        tr("Prompt before replacing an existing destination file during transfers."),
        card3);

    content->addWidget(card3);
    content->addStretch(1);
    return page;
}

QWidget* SettingsDialog::buildTransfersPage() {
    QVBoxLayout* content = nullptr;
    QWidget* page = wrapScrollPage(
        tr("Transfers"),
        tr("Control concurrency, throughput limits, and how file metadata is preserved."),
        content, pages_);

    content->addWidget(makeSectionLabel(tr("Performance & Throttling"), page));

    QVBoxLayout* card1Layout = nullptr;
    QFrame* card1 = createSettingsCard(card1Layout, page);

    maxConcurrentSpin_ = new QSpinBox(card1);
    maxConcurrentSpin_->setRange(1, 10);
    maxConcurrentSpin_->setMinimumWidth(96);
    addControlRow(card1Layout,
                  tr("Concurrent transfers"),
                  tr("Maximum simultaneous uploads and downloads running at once."),
                  maxConcurrentSpin_, card1);

    bufferSizeCombo_ = new QComboBox(card1);
    bufferSizeCombo_->setMinimumWidth(164);
    bufferSizeCombo_->addItem(tr("64 KB"), 64 * 1024);
    bufferSizeCombo_->addItem(tr("128 KB"), 128 * 1024);
    bufferSizeCombo_->addItem(tr("256 KB (Default)"), 256 * 1024);
    bufferSizeCombo_->addItem(tr("512 KB"), 512 * 1024);
    bufferSizeCombo_->addItem(tr("1 MB"), 1024 * 1024);
    addControlRow(card1Layout,
                  tr("Transfer buffer size"),
                  tr("Chunk size per worker. Larger buffers can improve throughput on high-latency links."),
                  bufferSizeCombo_, card1);

    bandwidthEnableCheck_ = addToggleRow(
        card1Layout,
        tr("Limit transfer bandwidth"),
        tr("Enforce a shared speed ceiling across all active transfers."),
        card1);

    bandwidthLimitKbpsSpin_ = new QSpinBox(card1);
    bandwidthLimitKbpsSpin_->setRange(10, 1000000);
    bandwidthLimitKbpsSpin_->setSingleStep(128);
    bandwidthLimitKbpsSpin_->setSuffix(tr(" KB/s"));
    bandwidthLimitKbpsSpin_->setMinimumWidth(140);
    bandwidthHintLabel_ = addControlRow(
        card1Layout,
        tr("Bandwidth cap"),
        tr("Maximum combined transfer speed."),
        bandwidthLimitKbpsSpin_, card1);

    connect(bandwidthEnableCheck_, &QCheckBox::toggled, this, [this](bool enabled) {
        bandwidthLimitKbpsSpin_->setEnabled(enabled);
        updateBandwidthHint();
    });
    connect(bandwidthLimitKbpsSpin_, QOverload<int>::of(&QSpinBox::valueChanged),
            this, [this](int) { updateBandwidthHint(); });

    content->addWidget(card1);

    content->addWidget(makeSectionLabel(tr("Metadata & Queue"), page));

    QVBoxLayout* card2Layout = nullptr;
    QFrame* card2 = createSettingsCard(card2Layout, page);

    preserveTimestampsCheck_ = addToggleRow(
        card2Layout,
        tr("Preserve modification timestamps"),
        tr("Keep original file modified timestamps on supported protocols (SFTP)."),
        card2);

    preservePermissionsCheck_ = addToggleRow(
        card2Layout,
        tr("Preserve Unix file permissions"),
        tr("Retain POSIX mode bits when uploading or downloading over SFTP and SCP."),
        card2);

    autoClearCompletedCheck_ = addToggleRow(
        card2Layout,
        tr("Auto-clear completed transfers"),
        tr("Automatically remove finished items from the transfer queue."),
        card2);

    content->addWidget(card2);
    content->addStretch(1);
    return page;
}

QWidget* SettingsDialog::buildConnectionsPage() {
    QVBoxLayout* content = nullptr;
    QWidget* page = wrapScrollPage(
        tr("Connections & Security"),
        tr("Configure network timeouts, protocol defaults, and SSH authentication security."),
        content, pages_);

    content->addWidget(makeSectionLabel(tr("Network & Protocol Defaults"), page));

    QVBoxLayout* card1Layout = nullptr;
    QFrame* card1 = createSettingsCard(card1Layout, page);

    timeoutSpin_ = new QSpinBox(card1);
    timeoutSpin_->setRange(5, 300);
    timeoutSpin_->setSuffix(tr(" s"));
    timeoutSpin_->setMinimumWidth(96);
    addControlRow(card1Layout,
                  tr("Connection timeout"),
                  tr("How long to wait before aborting unresponsive server connections."),
                  timeoutSpin_, card1);

    ftpModeCombo_ = new QComboBox(card1);
    ftpModeCombo_->setMinimumWidth(184);
    ftpModeCombo_->addItem(tr("Passive (Recommended)"), true);
    ftpModeCombo_->addItem(tr("Active"), false);
    addControlRow(card1Layout,
                  tr("FTP transfer mode"),
                  tr("Passive mode (EPSV/PASV) is most reliable behind NAT and firewalls."),
                  ftpModeCombo_, card1);

    content->addWidget(card1);

    content->addWidget(makeSectionLabel(tr("SSH & Authentication"), page));

    QVBoxLayout* card2Layout = nullptr;
    QFrame* card2 = createSettingsCard(card2Layout, page);

    verifyHostKeysCheck_ = addToggleRow(
        card2Layout,
        tr("Verify SSH host keys"),
        tr("Check server fingerprints against ~/.ssh/known_hosts and reject changed host keys."),
        card2);

    auto* keyRow = new QWidget(card2);
    auto* keyLayout = new QHBoxLayout(keyRow);
    keyLayout->setContentsMargins(0, 0, 0, 0);
    keyLayout->setSpacing(6);
    defaultSshKeyEdit_ = new QLineEdit(keyRow);
    defaultSshKeyEdit_->setPlaceholderText(QStringLiteral("~/.ssh/id_ed25519"));
    defaultSshKeyEdit_->setClearButtonEnabled(true);
    auto* browseKeyBtn = new QPushButton(tr("Browse…"), keyRow);
    browseKeyBtn->setCursor(Qt::PointingHandCursor);
    keyLayout->addWidget(defaultSshKeyEdit_, 1);
    keyLayout->addWidget(browseKeyBtn);

    connect(browseKeyBtn, &QPushButton::clicked, this, [this]() {
        const QString startDir = QDir::homePath() + QStringLiteral("/.ssh");
        const QString chosen = QFileDialog::getOpenFileName(this, tr("Select Default SSH Private Key"), startDir);
        if (!chosen.isEmpty())
            defaultSshKeyEdit_->setText(chosen);
    });

    addStackedControlRow(card2Layout,
                         tr("Default SSH private key"),
                         tr("Optional key file automatically pre-filled for new public-key connections."),
                         keyRow, card2);

    content->addWidget(card2);

    content->addWidget(makeSectionLabel(tr("Storage"), page));

    QVBoxLayout* card3Layout = nullptr;
    QFrame* card3 = createSettingsCard(card3Layout, page);

    const QString cfgDir = Config::instance().configDir();
    auto* openCfgBtn = new QPushButton(tr("Open Folder"), card3);
    openCfgBtn->setCursor(Qt::PointingHandCursor);
    connect(openCfgBtn, &QPushButton::clicked, this, [cfgDir]() {
        QDesktopServices::openUrl(QUrl::fromLocalFile(cfgDir));
    });
    addControlRow(card3Layout,
                  tr("Configuration directory"),
                  cfgDir,
                  openCfgBtn, card3);

    content->addWidget(card3);
    content->addStretch(1);
    return page;
}

void SettingsDialog::selectPage(int index) {
    if (!pages_ || !navGroup_)
        return;
    const int clamped = qBound(0, index, pages_->count() - 1);
    pages_->setCurrentIndex(clamped);
    if (QAbstractButton* btn = navGroup_->button(clamped)) {
        btn->setChecked(true);
    }
}

void SettingsDialog::updateBandwidthHint() {
    if (!bandwidthHintLabel_)
        return;
    if (!bandwidthEnableCheck_->isChecked()) {
        bandwidthHintLabel_->setText(tr("Disabled — transfers run at full link speed."));
        return;
    }
    const int kbps = bandwidthLimitKbpsSpin_->value();
    if (kbps >= 1024) {
        bandwidthHintLabel_->setText(
            tr("Maximum combined speed: %1 MB/s (%2 KB/s).")
                .arg(QLocale().toString(kbps / 1024.0, 'f', 2))
                .arg(kbps));
    } else {
        bandwidthHintLabel_->setText(tr("Maximum combined speed: %1 KB/s.").arg(kbps));
    }
}

void SettingsDialog::loadFromConfig() {
    const Config& cfg = Config::instance();

    const int savedTheme = cfg.value(ConfigKeys::ThemeMode, 0).toInt();
    themeCombo_->setCurrentIndex(std::max(0, themeCombo_->findData(qBound(0, savedTheme, 2))));
    titleBarCombo_->setCurrentIndex(std::max(0, titleBarCombo_->findData(static_cast<int>(cfg.titleBarMode()))));
    saveWindowStateCheck_->setChecked(cfg.saveWindowState());
    restoreLastSessionCheck_->setChecked(cfg.restoreLastSession());
    autoOpenDrawerCheck_->setChecked(cfg.autoOpenTransferDrawer());

    defaultLocalDirEdit_->setText(cfg.defaultLocalDirectory());
    showHiddenCheck_->setChecked(cfg.showHiddenFiles());
    followSymlinksCheck_->setChecked(cfg.followSymlinks());
    confirmDeleteCheck_->setChecked(cfg.confirmDelete());
    confirmOverwriteCheck_->setChecked(cfg.confirmOverwrite());

    maxConcurrentSpin_->setValue(cfg.maxConcurrentTransfers());
    const int bufIdx = bufferSizeCombo_->findData(cfg.transferBufferSize());
    bufferSizeCombo_->setCurrentIndex(bufIdx >= 0 ? bufIdx : 2);
    bandwidthEnableCheck_->setChecked(cfg.bandwidthLimitEnabled());
    const int kbps = std::max(10, cfg.bandwidthLimit() / 1024);
    bandwidthLimitKbpsSpin_->setValue(cfg.bandwidthLimit() > 0 ? kbps : 1024);
    bandwidthLimitKbpsSpin_->setEnabled(cfg.bandwidthLimitEnabled());
    updateBandwidthHint();
    preserveTimestampsCheck_->setChecked(cfg.preserveTimestamps());
    preservePermissionsCheck_->setChecked(cfg.preservePermissions());
    autoClearCompletedCheck_->setChecked(cfg.autoClearCompleted());

    timeoutSpin_->setValue(cfg.connectionTimeout());
    ftpModeCombo_->setCurrentIndex(std::max(0, ftpModeCombo_->findData(cfg.ftpPassiveMode())));
    verifyHostKeysCheck_->setChecked(cfg.verifyHostKeys());
    defaultSshKeyEdit_->setText(cfg.defaultSshKeyPath());
}

void SettingsDialog::loadDefaults() {
    themeCombo_->setCurrentIndex(std::max(0, themeCombo_->findData(static_cast<int>(ThemeMode::System))));
    titleBarCombo_->setCurrentIndex(std::max(0, titleBarCombo_->findData(ConfigDefaults::TitleBarModeDefault)));
    saveWindowStateCheck_->setChecked(ConfigDefaults::SaveWindowState);
    restoreLastSessionCheck_->setChecked(ConfigDefaults::RestoreLastSession);
    autoOpenDrawerCheck_->setChecked(ConfigDefaults::AutoOpenTransferDrawer);

    defaultLocalDirEdit_->setText(QDir::homePath());
    showHiddenCheck_->setChecked(ConfigDefaults::ShowHiddenFiles);
    followSymlinksCheck_->setChecked(ConfigDefaults::FollowSymlinks);
    confirmDeleteCheck_->setChecked(ConfigDefaults::ConfirmDelete);
    confirmOverwriteCheck_->setChecked(ConfigDefaults::ConfirmOverwrite);

    maxConcurrentSpin_->setValue(ConfigDefaults::MaxConcurrentTransfers);
    const int defaultBufIdx = bufferSizeCombo_->findData(ConfigDefaults::TransferBufferSize);
    bufferSizeCombo_->setCurrentIndex(defaultBufIdx >= 0 ? defaultBufIdx : 2);
    bandwidthEnableCheck_->setChecked(ConfigDefaults::BandwidthLimitEnabled);
    bandwidthLimitKbpsSpin_->setValue(1024);
    bandwidthLimitKbpsSpin_->setEnabled(ConfigDefaults::BandwidthLimitEnabled);
    updateBandwidthHint();
    preserveTimestampsCheck_->setChecked(ConfigDefaults::PreserveTimestamps);
    preservePermissionsCheck_->setChecked(ConfigDefaults::PreservePermissions);
    autoClearCompletedCheck_->setChecked(ConfigDefaults::AutoClearCompleted);

    timeoutSpin_->setValue(ConfigDefaults::ConnectionTimeout);
    ftpModeCombo_->setCurrentIndex(std::max(0, ftpModeCombo_->findData(ConfigDefaults::FtpPassiveMode)));
    verifyHostKeysCheck_->setChecked(ConfigDefaults::VerifyHostKeys);
    defaultSshKeyEdit_->clear();
}

ThemeMode SettingsDialog::selectedThemeMode() const {
    return static_cast<ThemeMode>(themeCombo_->currentData().toInt());
}

TitleBarMode SettingsDialog::selectedTitleBarMode() const {
    return static_cast<TitleBarMode>(titleBarCombo_->currentData().toInt());
}

bool SettingsDialog::saveWindowState() const { return saveWindowStateCheck_->isChecked(); }
bool SettingsDialog::restoreLastSession() const { return restoreLastSessionCheck_->isChecked(); }
bool SettingsDialog::autoOpenTransferDrawer() const { return autoOpenDrawerCheck_->isChecked(); }
QString SettingsDialog::defaultLocalDirectory() const { return defaultLocalDirEdit_->text().trimmed(); }
bool SettingsDialog::showHiddenFiles() const { return showHiddenCheck_->isChecked(); }
bool SettingsDialog::followSymlinks() const { return followSymlinksCheck_->isChecked(); }
bool SettingsDialog::confirmDelete() const { return confirmDeleteCheck_->isChecked(); }
bool SettingsDialog::confirmOverwrite() const { return confirmOverwriteCheck_->isChecked(); }
int SettingsDialog::maxConcurrentTransfers() const { return maxConcurrentSpin_->value(); }
int SettingsDialog::transferBufferSize() const { return bufferSizeCombo_->currentData().toInt(); }
bool SettingsDialog::bandwidthLimitEnabled() const { return bandwidthEnableCheck_->isChecked(); }
int SettingsDialog::bandwidthLimitBytesPerSec() const { return bandwidthLimitKbpsSpin_->value() * 1024; }
bool SettingsDialog::preserveTimestamps() const { return preserveTimestampsCheck_->isChecked(); }
bool SettingsDialog::preservePermissions() const { return preservePermissionsCheck_->isChecked(); }
bool SettingsDialog::autoClearCompleted() const { return autoClearCompletedCheck_->isChecked(); }
int SettingsDialog::connectionTimeout() const { return timeoutSpin_->value(); }
bool SettingsDialog::ftpPassiveMode() const { return ftpModeCombo_->currentData().toBool(); }
bool SettingsDialog::verifyHostKeys() const { return verifyHostKeysCheck_->isChecked(); }
QString SettingsDialog::defaultSshKeyPath() const { return defaultSshKeyEdit_->text().trimmed(); }

} // namespace cove
