#include "ui/widgets/ConnectionDialog.hpp"

#include "core/config/Config.hpp"
#include "core/utils/S3Providers.hpp"
#include "core/utils/ThemeManager.hpp"
#include "ui/theme/IconProvider.hpp"

#include <QAbstractButton>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>

namespace cove {

namespace {

constexpr int kControlColumnWidth = 342;

struct ProtocolMeta {
    Protocol protocol;
    const char* navLabel;
    const char* pageTitle;
    const char* pageSubtitle;
    const char* securityNote;
};

const ProtocolMeta kProtocols[] = {
    { Protocol::SFTP, "SFTP",
      "SFTP — SSH File Transfer",
      "Encrypted file transfer over SSH with password, private key, or agent authentication.",
      "Encrypted · SSH" },
    { Protocol::SCP, "SCP",
      "SCP — Secure Copy",
      "Encrypted file copy over SSH using password, private key, or SSH agent.",
      "Encrypted · SSH" },
    { Protocol::FTP, "FTP",
      "FTP — File Transfer Protocol",
      "Classic unencrypted FTP. Prefer FTPS or SFTP whenever the server supports it.",
      "Unencrypted · FTP" },
    { Protocol::FTPS, "FTPS",
      "FTPS — FTP over TLS",
      "Encrypted FTP using explicit TLS (port 21) or implicit TLS (port 990).",
      "Encrypted · TLS" },
    { Protocol::S3, "Amazon S3",
      "Amazon S3 & Compatible",
      "Connect to AWS S3, Cloudflare R2, Backblaze B2, Wasabi, DigitalOcean, Hetzner, MinIO, and more.",
      "Encrypted · HTTPS" },
    { Protocol::WebDAV, "WebDAV",
      "WebDAV — HTTP File Access",
      "Browse and transfer files over unencrypted HTTP WebDAV.",
      "Unencrypted · HTTP" },
    { Protocol::WebDAVS, "WebDAVS",
      "WebDAVS — WebDAV over HTTPS",
      "Browse and transfer files over encrypted HTTPS WebDAV.",
      "Encrypted · HTTPS" },
};

const ProtocolMeta& metaFor(Protocol p) {
    for (const auto& m : kProtocols) {
        if (m.protocol == p)
            return m;
    }
    return kProtocols[0];
}

QLabel* makeSectionLabel(const QString& text, QWidget* parent) {
    auto* lbl = new QLabel(text.toUpper(), parent);
    lbl->setObjectName(QStringLiteral("sectionTitle"));
    lbl->setContentsMargins(2, 4, 0, 0);
    return lbl;
}

QFrame* createCard(QVBoxLayout*& outLayout, QWidget* parent) {
    auto* card = new QFrame(parent);
    card->setObjectName(QStringLiteral("settingsCard"));
    outLayout = new QVBoxLayout(card);
    outLayout->setContentsMargins(0, 0, 0, 0);
    outLayout->setSpacing(0);
    return card;
}

QWidget* addRow(QVBoxLayout* cardLayout, const QString& title, const QString& hint,
                QWidget* control, QWidget* card,
                QLabel** outTitle = nullptr, QLabel** outHint = nullptr) {
    auto* wrapper = new QWidget(card);
    auto* wrapperLayout = new QVBoxLayout(wrapper);
    wrapperLayout->setContentsMargins(0, 0, 0, 0);
    wrapperLayout->setSpacing(0);

    auto* div = new QFrame(wrapper);
    div->setObjectName(QStringLiteral("settingsDivider"));
    div->setProperty("coveRowDivider", true);
    wrapperLayout->addWidget(div);

    auto* row = new QHBoxLayout;
    row->setContentsMargins(14, 9, 14, 9);
    row->setSpacing(14);

    auto* textCol = new QVBoxLayout;
    textCol->setContentsMargins(0, 0, 0, 0);
    textCol->setSpacing(2);

    auto* titleLbl = new QLabel(title, wrapper);
    titleLbl->setObjectName(QStringLiteral("settingsRowTitle"));
    textCol->addWidget(titleLbl);
    if (outTitle)
        *outTitle = titleLbl;

    QLabel* hintLbl = nullptr;
    if (!hint.isEmpty()) {
        hintLbl = new QLabel(hint, wrapper);
        hintLbl->setObjectName(QStringLiteral("settingsRowHint"));
        hintLbl->setWordWrap(true);
        textCol->addWidget(hintLbl);
    }
    if (outHint)
        *outHint = hintLbl;

    row->addLayout(textCol, 1);
    if (control) {
        row->addWidget(control, 0, Qt::AlignVCenter);
    }
    wrapperLayout->addLayout(row);
    cardLayout->addWidget(wrapper);
    return wrapper;
}

QWidget* addToggleRow(QVBoxLayout* cardLayout, const QString& title, const QString& hint,
                      QCheckBox*& outCheck, QWidget* card) {
    outCheck = new QCheckBox(card);
    outCheck->setObjectName(QStringLiteral("rowCheck"));
    outCheck->setCursor(Qt::PointingHandCursor);
    return addRow(cardLayout, title, hint, outCheck, card);
}

} // namespace

ConnectionDialog::ConnectionDialog(QWidget* parent)
    : ChromeDialog(parent, tr("Connect to Server"))
{
    setupUi();
    setupConnections();
    setMinimumSize(720, 560);
    resize(796, 700);
}

ConnectionDialog::~ConnectionDialog() = default;

void ConnectionDialog::setupUi() {
    QVBoxLayout* root = body();
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // Main horizontal split: Left protocol rail + Right scrollable form
    auto* splitRow = new QHBoxLayout;
    splitRow->setContentsMargins(0, 0, 0, 0);
    splitRow->setSpacing(0);

    // --- Left protocol navigation rail ---
    auto* navRail = new QWidget(this);
    navRail->setObjectName(QStringLiteral("settingsNavRail"));
    navRail->setAttribute(Qt::WA_StyledBackground, true);
    navRail->setFixedWidth(182);

    auto* navLayout = new QVBoxLayout(navRail);
    navLayout->setContentsMargins(10, 14, 10, 12);
    navLayout->setSpacing(4);

    auto* protoHeading = new QLabel(tr("PROTOCOL"), navRail);
    protoHeading->setObjectName(QStringLiteral("sectionTitle"));
    protoHeading->setContentsMargins(10, 0, 0, 6);
    navLayout->addWidget(protoHeading);

    protocolGroup_ = new QButtonGroup(this);
    protocolGroup_->setExclusive(true);

    for (const auto& meta : kProtocols) {
        auto* btn = new QPushButton(QStringLiteral("  ") + tr(meta.navLabel), navRail);
        btn->setObjectName(QStringLiteral("settingsNavBtn"));
        btn->setIconSize(QSize(10, 10));
        btn->setCheckable(true);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFocusPolicy(Qt::NoFocus);
        protocolGroup_->addButton(btn, static_cast<int>(meta.protocol));
        navLayout->addWidget(btn);
    }

    navLayout->addStretch(1);

    securitySummaryLabel_ = new QLabel(navRail);
    securitySummaryLabel_->setObjectName(QStringLiteral("faintLabel"));
    securitySummaryLabel_->setContentsMargins(10, 0, 0, 0);
    navLayout->addWidget(securitySummaryLabel_);

    // --- Right scrollable content area ---
    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->viewport()->setAutoFillBackground(false);

    auto* container = new QWidget(scroll);
    container->setAutoFillBackground(false);
    auto* content = new QVBoxLayout(container);
    content->setContentsMargins(24, 16, 24, 16);
    content->setSpacing(10);

    // Page header
    auto* headCol = new QVBoxLayout;
    headCol->setContentsMargins(0, 0, 0, 4);
    headCol->setSpacing(2);

    pageTitleLabel_ = new QLabel(container);
    pageTitleLabel_->setObjectName(QStringLiteral("settingsPageTitle"));
    pageSubtitleLabel_ = new QLabel(container);
    pageSubtitleLabel_->setObjectName(QStringLiteral("settingsPageSubtitle"));
    pageSubtitleLabel_->setWordWrap(true);

    headCol->addWidget(pageTitleLabel_);
    headCol->addWidget(pageSubtitleLabel_);
    content->addLayout(headCol);

    // Validation banner
    errorBanner_ = new QLabel(container);
    errorBanner_->setObjectName(QStringLiteral("errorBanner"));
    errorBanner_->setWordWrap(true);
    errorBanner_->hide();
    content->addWidget(errorBanner_);

    // --- Section 1: Server / Endpoint ---
    serverSectionLabel_ = makeSectionLabel(tr("Server"), container);
    content->addWidget(serverSectionLabel_);

    QVBoxLayout* serverCardLayout = nullptr;
    serverCard_ = createCard(serverCardLayout, container);

    // S3 provider preset row (S3 only)
    s3ProviderCombo_ = new QComboBox(serverCard_);
    s3ProviderCombo_->setFixedWidth(kControlColumnWidth);
    for (const auto& info : s3Providers()) {
        s3ProviderCombo_->addItem(info.displayName, static_cast<int>(info.provider));
    }
    s3ProviderRow_ = addRow(
        serverCardLayout,
        tr("Provider"),
        tr("Preset endpoint and signing region."),
        s3ProviderCombo_, serverCard_);

    // Host / Endpoint + Port row
    auto* hostPortWidget = new QWidget(serverCard_);
    hostPortWidget->setFixedWidth(kControlColumnWidth);
    auto* hostPortLayout = new QHBoxLayout(hostPortWidget);
    hostPortLayout->setContentsMargins(0, 0, 0, 0);
    hostPortLayout->setSpacing(6);

    hostEdit_ = new QLineEdit(hostPortWidget);
    hostEdit_->setPlaceholderText(tr("hostname or IP address"));
    hostEdit_->setClearButtonEnabled(true);

    portSpin_ = new QSpinBox(hostPortWidget);
    portSpin_->setRange(1, 65535);
    portSpin_->setValue(22);
    portSpin_->setFixedWidth(98);

    hostPortLayout->addWidget(hostEdit_, 1);
    hostPortLayout->addWidget(portSpin_);

    addRow(serverCardLayout,
           tr("Host & port"),
           tr("Server hostname or IP address and TCP port."),
           hostPortWidget, serverCard_,
           &hostTitleLabel_, &hostHintLabel_);

    // Remote path row (non-S3)
    remotePathEdit_ = new QLineEdit(serverCard_);
    remotePathEdit_->setFixedWidth(kControlColumnWidth);
    remotePathEdit_->setPlaceholderText(tr("/ (optional)"));
    remotePathEdit_->setClearButtonEnabled(true);
    remotePathRow_ = addRow(
        serverCardLayout,
        tr("Remote path"),
        tr("Optional starting directory on the server."),
        remotePathEdit_, serverCard_);

    // S3 bucket row (S3 only)
    bucketEdit_ = new QLineEdit(serverCard_);
    bucketEdit_->setFixedWidth(kControlColumnWidth);
    bucketEdit_->setPlaceholderText(tr("Leave empty to list all buckets"));
    bucketEdit_->setClearButtonEnabled(true);
    bucketRow_ = addRow(
        serverCardLayout,
        tr("Bucket"),
        tr("Target bucket name, or blank to browse all buckets."),
        bucketEdit_, serverCard_);

    // S3 region row (S3 only — editable combo with provider's common regions)
    regionCombo_ = new QComboBox(serverCard_);
    regionCombo_->setEditable(true);
    regionCombo_->setInsertPolicy(QComboBox::NoInsert);
    regionCombo_->setFixedWidth(kControlColumnWidth);
    if (QLineEdit* edit = regionCombo_->lineEdit()) {
        edit->setPlaceholderText(tr("us-east-1"));
    }
    regionRow_ = addRow(
        serverCardLayout,
        tr("Region"),
        tr("Pick a common region or type a custom signing region."),
        regionCombo_, serverCard_);

    content->addWidget(serverCard_);

    // --- Section 2A: Authentication (non-S3) ---
    authSectionLabel_ = makeSectionLabel(tr("Authentication"), container);
    content->addWidget(authSectionLabel_);

    QVBoxLayout* authCardLayout = nullptr;
    authCard_ = createCard(authCardLayout, container);

    authMethodCombo_ = new QComboBox(authCard_);
    authMethodCombo_->setFixedWidth(kControlColumnWidth);
    authMethodCombo_->addItem(tr("Password"), static_cast<int>(AuthMethod::Password));
    authMethodCombo_->addItem(tr("Public Key"), static_cast<int>(AuthMethod::PublicKey));
    authMethodCombo_->addItem(tr("SSH Agent"), static_cast<int>(AuthMethod::Agent));
    authMethodRow_ = addRow(
        authCardLayout,
        tr("Method"),
        tr("Password, private key file, or running SSH agent."),
        authMethodCombo_, authCard_);

    usernameEdit_ = new QLineEdit(authCard_);
    usernameEdit_->setFixedWidth(kControlColumnWidth);
    usernameEdit_->setPlaceholderText(tr("Username"));
    usernameEdit_->setClearButtonEnabled(true);
    addRow(authCardLayout,
           tr("Username"),
           tr("Account name on the remote server."),
           usernameEdit_, authCard_);

    passwordEdit_ = new QLineEdit(authCard_);
    passwordEdit_->setFixedWidth(kControlColumnWidth);
    passwordEdit_->setEchoMode(QLineEdit::Password);
    passwordEdit_->setPlaceholderText(tr("Password"));
    passwordRow_ = addRow(
        authCardLayout,
        tr("Password"),
        tr("Account password for authentication."),
        passwordEdit_, authCard_);

    auto* keyInputWidget = new QWidget(authCard_);
    keyInputWidget->setFixedWidth(kControlColumnWidth);
    auto* keyLayout = new QHBoxLayout(keyInputWidget);
    keyLayout->setContentsMargins(0, 0, 0, 0);
    keyLayout->setSpacing(6);

    keyPathEdit_ = new QLineEdit(keyInputWidget);
    keyPathEdit_->setPlaceholderText(tr("Path to private key"));
    if (const QString defaultKey = Config::instance().defaultSshKeyPath(); !defaultKey.isEmpty())
        keyPathEdit_->setText(defaultKey);

    browseKeyButton_ = new QPushButton(tr("Browse…"), keyInputWidget);
    browseKeyButton_->setCursor(Qt::PointingHandCursor);

    keyLayout->addWidget(keyPathEdit_, 1);
    keyLayout->addWidget(browseKeyButton_);

    keyFileRow_ = addRow(
        authCardLayout,
        tr("Private key"),
        tr("SSH private key file used to authenticate."),
        keyInputWidget, authCard_);

    agentInfoRow_ = addRow(
        authCardLayout,
        tr("SSH agent"),
        tr("Authentication will use identities currently loaded in your running ssh-agent."),
        nullptr, authCard_);

    content->addWidget(authCard_);

    // --- Section 2B: S3 Credentials ---
    s3SectionLabel_ = makeSectionLabel(tr("Credentials"), container);
    content->addWidget(s3SectionLabel_);

    QVBoxLayout* s3CardLayout = nullptr;
    s3Card_ = createCard(s3CardLayout, container);

    accessKeyEdit_ = new QLineEdit(s3Card_);
    accessKeyEdit_->setFixedWidth(kControlColumnWidth);
    accessKeyEdit_->setPlaceholderText(tr("AKIA…"));
    accessKeyEdit_->setClearButtonEnabled(true);
    addRow(s3CardLayout,
           tr("Access key ID"),
           tr("Account or IAM access key identifier."),
           accessKeyEdit_, s3Card_);

    secretKeyEdit_ = new QLineEdit(s3Card_);
    secretKeyEdit_->setFixedWidth(kControlColumnWidth);
    secretKeyEdit_->setEchoMode(QLineEdit::Password);
    secretKeyEdit_->setPlaceholderText(tr("Secret access key"));
    addRow(s3CardLayout,
           tr("Secret access key"),
           tr("Matching secret key used to sign requests."),
           secretKeyEdit_, s3Card_);

    content->addWidget(s3Card_);

    // --- Section 3: Bookmark & Keyring ---
    content->addWidget(makeSectionLabel(tr("Bookmark"), container));

    QVBoxLayout* bookmarkCardLayout = nullptr;
    bookmarkCard_ = createCard(bookmarkCardLayout, container);

    addToggleRow(
        bookmarkCardLayout,
        tr("Save as bookmark"),
        tr("Add this server to the Bookmarks sidebar for quick access."),
        saveBookmarkCheck_, bookmarkCard_);

    bookmarkNameEdit_ = new QLineEdit(bookmarkCard_);
    bookmarkNameEdit_->setFixedWidth(kControlColumnWidth);
    bookmarkNameEdit_->setPlaceholderText(tr("Optional display name"));
    bookmarkNameEdit_->setClearButtonEnabled(true);
    bookmarkNameRow_ = addRow(
        bookmarkCardLayout,
        tr("Bookmark name"),
        tr("Label shown in the sidebar (defaults to hostname)."),
        bookmarkNameEdit_, bookmarkCard_);

    savePasswordRow_ = addToggleRow(
        bookmarkCardLayout,
        tr("Store credentials in system keyring"),
        tr("Save password or S3 secret key securely in the OS keychain."),
        savePasswordCheck_, bookmarkCard_);

    content->addWidget(bookmarkCard_);
    content->addStretch(1);

    scroll->setWidget(container);

    splitRow->addWidget(navRail);
    splitRow->addWidget(scroll, 1);
    root->addLayout(splitRow, 1);

    // --- Bottom footer bar (matching SettingsDialog) ---
    auto* footer = new QFrame(this);
    footer->setObjectName(QStringLiteral("settingsFooter"));
    auto* footerLayout = new QHBoxLayout(footer);
    footerLayout->setContentsMargins(16, 11, 16, 11);
    footerLayout->setSpacing(8);

    clearButton_ = new QPushButton(tr("Clear"), footer);
    clearButton_->setObjectName(QStringLiteral("ghost"));
    clearButton_->setCursor(Qt::PointingHandCursor);

    cancelButton_ = new QPushButton(tr("Cancel"), footer);
    cancelButton_->setCursor(Qt::PointingHandCursor);

    connectButton_ = new QPushButton(tr("Connect"), footer);
    connectButton_->setObjectName(QStringLiteral("primary"));
    connectButton_->setDefault(true);
    connectButton_->setCursor(Qt::PointingHandCursor);

    footerLayout->addWidget(clearButton_);
    footerLayout->addStretch(1);
    footerLayout->addWidget(cancelButton_);
    footerLayout->addWidget(connectButton_);
    root->addWidget(footer);

    // Initial state
    updateProtocolIcons();
    if (QAbstractButton* sftpBtn = protocolGroup_->button(static_cast<int>(Protocol::SFTP)))
        sftpBtn->setChecked(true);
    onProtocolSelected(static_cast<int>(Protocol::SFTP));
    onSaveBookmarkToggled(false);
    updateCardDividers(s3Card_);
}

void ConnectionDialog::setupConnections() {
    connect(protocolGroup_, &QButtonGroup::idClicked,
            this, &ConnectionDialog::onProtocolSelected);
    connect(authMethodCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ConnectionDialog::onAuthMethodChanged);
    connect(s3ProviderCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ConnectionDialog::onS3ProviderChanged);
    connect(regionCombo_, &QComboBox::currentTextChanged,
            this, &ConnectionDialog::onRegionEdited);
    connect(saveBookmarkCheck_, &QCheckBox::toggled,
            this, &ConnectionDialog::onSaveBookmarkToggled);
    connect(browseKeyButton_, &QPushButton::clicked,
            this, &ConnectionDialog::onBrowseKey);
    connect(clearButton_, &QPushButton::clicked,
            this, &ConnectionDialog::onClearFields);
    connect(cancelButton_, &QPushButton::clicked, this, &QDialog::reject);
    connect(connectButton_, &QPushButton::clicked, this, &ConnectionDialog::validate);
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged,
            this, [this](bool) { updateProtocolIcons(); });
}

void ConnectionDialog::updateProtocolIcons() {
    const bool dark = ThemeManager::instance().isDark();
    for (const auto& meta : kProtocols) {
        if (QAbstractButton* btn = protocolGroup_->button(static_cast<int>(meta.protocol))) {
            btn->setIcon(icons::statusDot(ThemeManager::protocolColor(meta.protocol, dark), 8));
        }
    }
}

void ConnectionDialog::updateCardDividers(QFrame* card) {
    if (!card || !card->layout())
        return;
    bool seenVisible = false;
    auto* layout = card->layout();
    for (int i = 0; i < layout->count(); ++i) {
        QWidget* rowWidget = layout->itemAt(i)->widget();
        if (!rowWidget)
            continue;
        const bool vis = !rowWidget->isHidden();
        if (auto* div = rowWidget->findChild<QFrame*>(QStringLiteral("settingsDivider"))) {
            div->setVisible(vis && seenVisible);
        }
        if (vis)
            seenVisible = true;
    }
}

Protocol ConnectionDialog::currentProtocol() const {
    return currentProtocol_;
}

void ConnectionDialog::onProtocolSelected(int protocolId) {
    errorBanner_->hide();
    currentProtocol_ = static_cast<Protocol>(protocolId);

    const ProtocolMeta& meta = metaFor(currentProtocol_);
    pageTitleLabel_->setText(tr(meta.pageTitle));
    pageSubtitleLabel_->setText(tr(meta.pageSubtitle));
    securitySummaryLabel_->setText(tr(meta.securityNote));

    if (!updatingFromParams_) {
        portSpin_->setValue(defaultPort(currentProtocol_));
    }

    const bool isS3 = (currentProtocol_ == Protocol::S3);
    const bool isSsh = (currentProtocol_ == Protocol::SFTP || currentProtocol_ == Protocol::SCP);

    serverSectionLabel_->setText(isS3 ? tr("STORAGE ENDPOINT") : tr("SERVER"));
    s3ProviderRow_->setVisible(isS3);
    remotePathRow_->setVisible(!isS3);
    bucketRow_->setVisible(isS3);
    regionRow_->setVisible(isS3);

    if (isS3) {
        hostTitleLabel_->setText(tr("Endpoint & port"));
        hostHintLabel_->setText(tr("S3-compatible endpoint hostname and port."));
        if (!updatingFromParams_)
            onS3ProviderChanged(s3ProviderCombo_->currentIndex());
    } else {
        hostTitleLabel_->setText(tr("Host & port"));
        hostHintLabel_->setText(tr("Server hostname or IP address and TCP port."));
        hostEdit_->setPlaceholderText(tr("hostname or IP address"));
    }

    authSectionLabel_->setVisible(!isS3);
    authCard_->setVisible(!isS3);
    s3SectionLabel_->setVisible(isS3);
    s3Card_->setVisible(isS3);

    authMethodRow_->setVisible(isSsh);
    if (!isSsh) {
        authMethodCombo_->setCurrentIndex(0);
    }

    onAuthMethodChanged(authMethodCombo_->currentIndex());
    updateCardDividers(serverCard_);
    updateCardDividers(authCard_);
    updateCardDividers(s3Card_);
}

void ConnectionDialog::onAuthMethodChanged(int index) {
    const auto method = static_cast<AuthMethod>(authMethodCombo_->itemData(index).toInt());
    const bool isSsh = (currentProtocol_ == Protocol::SFTP || currentProtocol_ == Protocol::SCP);

    const bool showPassword = !isSsh || method == AuthMethod::Password ||
                              method == AuthMethod::KeyboardInteractive;
    const bool showKeyFile = isSsh && method == AuthMethod::PublicKey;
    const bool showAgentInfo = isSsh && method == AuthMethod::Agent;

    passwordRow_->setVisible(showPassword);
    keyFileRow_->setVisible(showKeyFile);
    agentInfoRow_->setVisible(showAgentInfo);

    updateCardDividers(authCard_);
}

void ConnectionDialog::onS3ProviderChanged(int index) {
    if (currentProtocol_ != Protocol::S3)
        return;

    const auto provider = static_cast<S3Provider>(s3ProviderCombo_->itemData(index).toInt());
    const auto providers = s3Providers();
    const auto it = std::find_if(providers.begin(), providers.end(),
        [provider](const S3ProviderInfo& info) { return info.provider == provider; });
    if (it == providers.end())
        return;

    const QString prevRegion = regionCombo_->currentText().trimmed();
    {
        const QSignalBlocker blocker(regionCombo_);
        regionCombo_->clear();
        for (const QString& r : it->commonRegions) {
            regionCombo_->addItem(r);
        }
        if (QLineEdit* edit = regionCombo_->lineEdit()) {
            edit->setPlaceholderText(it->regionPlaceholder);
        }
        if (!updatingFromParams_) {
            regionCombo_->setCurrentText(it->defaultRegion);
        } else if (!prevRegion.isEmpty()) {
            regionCombo_->setCurrentText(prevRegion);
        }
    }

    hostEdit_->setPlaceholderText(it->endpointPlaceholder);

    if (!updatingFromParams_) {
        portSpin_->setValue(it->defaultPort);
        if (!it->endpointPattern.isEmpty()) {
            const QString region = regionCombo_->currentText().trimmed().isEmpty()
                ? it->defaultRegion
                : regionCombo_->currentText().trimmed();
            hostEdit_->setText(buildS3Endpoint(*it, region));
            hostEdit_->setCursorPosition(0);
        } else {
            hostEdit_->clear();
        }
    }
}

void ConnectionDialog::onRegionEdited(const QString& region) {
    if (currentProtocol_ != Protocol::S3 || updatingFromParams_)
        return;
    const auto provider = static_cast<S3Provider>(s3ProviderCombo_->currentData().toInt());
    const auto providers = s3Providers();
    const auto it = std::find_if(providers.begin(), providers.end(),
        [provider](const S3ProviderInfo& info) { return info.provider == provider; });
    if (it != providers.end() && it->regionInEndpoint) {
        hostEdit_->setText(buildS3Endpoint(*it, region.trimmed()));
        hostEdit_->setCursorPosition(0);
    }
}

void ConnectionDialog::onSaveBookmarkToggled(bool checked) {
    bookmarkNameRow_->setVisible(checked);
    savePasswordRow_->setVisible(checked);
    if (!checked)
        savePasswordCheck_->setChecked(false);
    updateCardDividers(bookmarkCard_);
}

void ConnectionDialog::onBrowseKey() {
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Select Private Key"), QDir::homePath() + QStringLiteral("/.ssh"));
    if (!path.isEmpty())
        keyPathEdit_->setText(path);
}

void ConnectionDialog::onClearFields() {
    errorBanner_->hide();
    hostEdit_->clear();
    portSpin_->setValue(defaultPort(currentProtocol_));
    remotePathEdit_->clear();
    bucketEdit_->clear();
    regionCombo_->setCurrentText(QString());
    usernameEdit_->clear();
    passwordEdit_->clear();
    keyPathEdit_->setText(Config::instance().defaultSshKeyPath());
    accessKeyEdit_->clear();
    secretKeyEdit_->clear();
    saveBookmarkCheck_->setChecked(false);
    bookmarkNameEdit_->clear();
    savePasswordCheck_->setChecked(false);
    authMethodCombo_->setCurrentIndex(0);
    if (currentProtocol_ == Protocol::S3) {
        s3ProviderCombo_->setCurrentIndex(0);
        onS3ProviderChanged(0);
    }
    hostEdit_->setFocus();
}

void ConnectionDialog::showValidationError(const QString& message) {
    errorBanner_->setText(message);
    errorBanner_->show();
}

void ConnectionDialog::validate() {
    errorBanner_->hide();

    if (currentProtocol_ != Protocol::S3 && hostEdit_->text().trimmed().isEmpty()) {
        showValidationError(tr("Please enter a server hostname or IP address."));
        hostEdit_->setFocus();
        return;
    }

    if (currentProtocol_ == Protocol::S3) {
        if (accessKeyEdit_->text().trimmed().isEmpty()) {
            showValidationError(tr("Please enter an S3 access key ID."));
            accessKeyEdit_->setFocus();
            return;
        }
        if (secretKeyEdit_->text().trimmed().isEmpty()) {
            showValidationError(tr("Please enter an S3 secret access key."));
            secretKeyEdit_->setFocus();
            return;
        }
    }

    accept();
}

ConnectionParams ConnectionDialog::connectionParams() const {
    ConnectionParams params;
    params.protocol = currentProtocol_;
    params.host = hostEdit_->text().trimmed();
    params.port = portSpin_->value();
    params.username = usernameEdit_->text();
    params.password = passwordEdit_->text();
    params.authMethod = static_cast<AuthMethod>(authMethodCombo_->currentData().toInt());
    params.keyPath = keyPathEdit_->text();
    params.remotePath = remotePathEdit_->text();
    params.s3Bucket = bucketEdit_->text();
    params.s3Region = regionCombo_->currentText().trimmed();
    params.s3AccessKey = accessKeyEdit_->text();
    params.s3SecretKey = secretKeyEdit_->text();
    const auto& cfg = Config::instance();
    params.timeout = cfg.connectionTimeout();
    params.passiveMode = cfg.ftpPassiveMode();
    params.verifyHostKey = cfg.verifyHostKeys();
    return params;
}

void ConnectionDialog::setConnectionParams(const ConnectionParams& params) {
    updatingFromParams_ = true;

    if (QAbstractButton* btn = protocolGroup_->button(static_cast<int>(params.protocol)))
        btn->setChecked(true);
    onProtocolSelected(static_cast<int>(params.protocol));

    if (params.protocol == Protocol::S3) {
        const S3Provider detected = detectS3Provider(params.host);
        const int idx = s3ProviderCombo_->findData(static_cast<int>(detected));
        if (idx >= 0) {
            s3ProviderCombo_->setCurrentIndex(idx);
            onS3ProviderChanged(idx);
        }
    }

    hostEdit_->setText(params.host);
    hostEdit_->setCursorPosition(0);
    portSpin_->setValue(params.port > 0 ? params.port : defaultPort(params.protocol));
    usernameEdit_->setText(params.username);
    passwordEdit_->setText(params.password);

    const int authIndex = authMethodCombo_->findData(static_cast<int>(params.authMethod));
    if (authIndex >= 0)
        authMethodCombo_->setCurrentIndex(authIndex);

    keyPathEdit_->setText(params.keyPath);
    remotePathEdit_->setText(params.remotePath);
    bucketEdit_->setText(params.s3Bucket);
    regionCombo_->setCurrentText(params.s3Region);
    accessKeyEdit_->setText(params.s3AccessKey);
    secretKeyEdit_->setText(params.s3SecretKey);

    updatingFromParams_ = false;
}

bool ConnectionDialog::saveAsBookmark() const {
    return saveBookmarkCheck_->isChecked();
}

Bookmark ConnectionDialog::toBookmark() const {
    const ConnectionParams p = connectionParams();
    Bookmark bm;
    const QString name = bookmarkNameEdit_->text().trimmed();
    bm.setName(name.isEmpty() ? (p.host.isEmpty() ? p.s3Bucket : p.host) : name);
    bm.setProtocol(p.protocol);
    bm.setHost(p.host);
    bm.setPort(p.port);
    bm.setUsername(p.username);
    bm.setPassword(p.password);
    bm.setAuthMethod(p.authMethod);
    bm.setKeyPath(p.keyPath);
    bm.setRemotePath(p.remotePath);
    bm.setS3Bucket(p.s3Bucket);
    bm.setS3Region(p.s3Region);
    bm.setS3AccessKey(p.s3AccessKey);
    bm.setS3SecretKey(p.s3SecretKey);
    bm.setSavePassword(savePasswordCheck_->isChecked());
    return bm;
}

} // namespace cove
