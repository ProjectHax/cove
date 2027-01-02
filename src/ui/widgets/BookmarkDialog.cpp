#include "ui/widgets/BookmarkDialog.hpp"

#include "core/config/Config.hpp"
#include "core/utils/ThemeManager.hpp"
#include "managers/BookmarkManager.hpp"
#include "managers/CredentialManager.hpp"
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

constexpr int kControlColumnWidth = 396;

// Button-group id of the "Local Folder" rail entry (protocol entries use their enum value).
constexpr int kLocalFolderNavId = 1000;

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
    row->setContentsMargins(14, 8, 14, 8);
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

} // namespace

BookmarkDialog::BookmarkDialog(QWidget* parent)
    : ChromeDialog(parent, tr("New Bookmark"))
{
    setupUi();
    setupConnections();
    setMinimumSize(760, 520);
    resize(860, 620);
}

BookmarkDialog::~BookmarkDialog() = default;

void BookmarkDialog::setupUi() {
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
    navRail->setFixedWidth(176);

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

    auto* localHeading = new QLabel(tr("THIS COMPUTER"), navRail);
    localHeading->setObjectName(QStringLiteral("sectionTitle"));
    localHeading->setContentsMargins(10, 10, 0, 6);
    navLayout->addWidget(localHeading);

    auto* localBtn = new QPushButton(QStringLiteral("  ") + tr("Local Folder"), navRail);
    localBtn->setObjectName(QStringLiteral("settingsNavBtn"));
    localBtn->setIconSize(QSize(10, 10));
    localBtn->setCheckable(true);
    localBtn->setCursor(Qt::PointingHandCursor);
    localBtn->setFocusPolicy(Qt::NoFocus);
    protocolGroup_->addButton(localBtn, kLocalFolderNavId);
    navLayout->addWidget(localBtn);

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
    content->setContentsMargins(22, 14, 22, 12);
    content->setSpacing(6);

    // Page header
    auto* headCol = new QVBoxLayout;
    headCol->setContentsMargins(0, 0, 0, 2);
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

    // --- Section 1: Bookmark identity ---
    content->addWidget(makeSectionLabel(tr("Bookmark"), container));

    QVBoxLayout* bookmarkCardLayout = nullptr;
    bookmarkCard_ = createCard(bookmarkCardLayout, container);

    auto* nameFolderWidget = new QWidget(bookmarkCard_);
    nameFolderWidget->setFixedWidth(kControlColumnWidth);
    auto* nameFolderLayout = new QHBoxLayout(nameFolderWidget);
    nameFolderLayout->setContentsMargins(0, 0, 0, 0);
    nameFolderLayout->setSpacing(6);

    nameEdit_ = new QLineEdit(nameFolderWidget);
    nameEdit_->setPlaceholderText(tr("Production Web Server"));
    nameEdit_->setClearButtonEnabled(true);

    folderCombo_ = new QComboBox(nameFolderWidget);
    folderCombo_->setFixedWidth(148);
    folderCombo_->addItem(tr("(Top level)"), QString());
    for (const BookmarkFolder& folder : BookmarkManager::instance().folders()) {
        folderCombo_->addItem(folder.name(), folder.id().toString());
    }

    nameFolderLayout->addWidget(nameEdit_, 1);
    nameFolderLayout->addWidget(folderCombo_);

    addRow(bookmarkCardLayout,
           tr("Name & folder"),
           tr("Sidebar label and folder."),
           nameFolderWidget, bookmarkCard_);

    content->addWidget(bookmarkCard_);

    // --- Section 2: Server / Endpoint ---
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
        tr("Preset endpoint and region."),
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
           tr("Server address and TCP port."),
           hostPortWidget, serverCard_,
           &hostTitleLabel_, &hostHintLabel_);

    // S3 Bucket & Region row (S3 only)
    auto* bucketRegionWidget = new QWidget(serverCard_);
    bucketRegionWidget->setFixedWidth(kControlColumnWidth);
    auto* bucketRegionLayout = new QHBoxLayout(bucketRegionWidget);
    bucketRegionLayout->setContentsMargins(0, 0, 0, 0);
    bucketRegionLayout->setSpacing(6);

    bucketEdit_ = new QLineEdit(bucketRegionWidget);
    bucketEdit_->setPlaceholderText(tr("Bucket (optional)"));
    bucketEdit_->setClearButtonEnabled(true);

    regionCombo_ = new QComboBox(bucketRegionWidget);
    regionCombo_->setEditable(true);
    regionCombo_->setInsertPolicy(QComboBox::NoInsert);
    regionCombo_->setFixedWidth(154);
    if (QLineEdit* edit = regionCombo_->lineEdit()) {
        edit->setPlaceholderText(tr("us-east-1"));
    }

    bucketRegionLayout->addWidget(bucketEdit_, 1);
    bucketRegionLayout->addWidget(regionCombo_);

    s3BucketRegionRow_ = addRow(
        serverCardLayout,
        tr("Bucket & region"),
        tr("Blank bucket lists all buckets."),
        bucketRegionWidget, serverCard_);

    // Remote & Local starting paths row (side-by-side)
    auto* pathsWidget = new QWidget(serverCard_);
    pathsWidget->setFixedWidth(kControlColumnWidth);
    auto* pathsLayout = new QHBoxLayout(pathsWidget);
    pathsLayout->setContentsMargins(0, 0, 0, 0);
    pathsLayout->setSpacing(6);

    remotePathEdit_ = new QLineEdit(pathsWidget);
    remotePathEdit_->setPlaceholderText(tr("Remote: /"));
    remotePathEdit_->setClearButtonEnabled(true);

    localPathEdit_ = new QLineEdit(pathsWidget);
    localPathEdit_->setPlaceholderText(tr("Local folder"));
    localPathEdit_->setClearButtonEnabled(true);

    browseLocalButton_ = new QPushButton(pathsWidget);
    browseLocalButton_->setIcon(icons::themed(QStringLiteral("folder-outline"), true));
    browseLocalButton_->setIconSize(QSize(14, 14));
    browseLocalButton_->setFixedSize(32, 30);
    browseLocalButton_->setStyleSheet(QStringLiteral("padding: 0;"));
    browseLocalButton_->setToolTip(tr("Choose starting local folder"));
    browseLocalButton_->setCursor(Qt::PointingHandCursor);

    pathsLayout->addWidget(remotePathEdit_, 1);
    pathsLayout->addWidget(localPathEdit_, 1);
    pathsLayout->addWidget(browseLocalButton_);

    addRow(serverCardLayout,
           tr("Starting paths"),
           tr("Optional remote and local folders."),
           pathsWidget, serverCard_);

    content->addWidget(serverCard_);

    // --- Section 2B: Local folder (local-folder bookmarks) ---
    localFolderSectionLabel_ = makeSectionLabel(tr("Folder"), container);
    content->addWidget(localFolderSectionLabel_);

    QVBoxLayout* localFolderCardLayout = nullptr;
    localFolderCard_ = createCard(localFolderCardLayout, container);

    auto* localFolderWidget = new QWidget(localFolderCard_);
    localFolderWidget->setFixedWidth(kControlColumnWidth);
    auto* localFolderLayout = new QHBoxLayout(localFolderWidget);
    localFolderLayout->setContentsMargins(0, 0, 0, 0);
    localFolderLayout->setSpacing(6);

    localFolderEdit_ = new QLineEdit(localFolderWidget);
    localFolderEdit_->setPlaceholderText(tr("Path to a folder on this computer"));
    localFolderEdit_->setClearButtonEnabled(true);

    browseLocalFolderButton_ = new QPushButton(tr("Browse…"), localFolderWidget);
    browseLocalFolderButton_->setCursor(Qt::PointingHandCursor);

    localFolderLayout->addWidget(localFolderEdit_, 1);
    localFolderLayout->addWidget(browseLocalFolderButton_);

    addRow(localFolderCardLayout,
           tr("Location"),
           tr("Opens in the local pane."),
           localFolderWidget, localFolderCard_);

    content->addWidget(localFolderCard_);

    // --- Section 3A: Authentication (non-S3) ---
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
        tr("Password, key file, or SSH agent."),
        authMethodCombo_, authCard_);

    usernameEdit_ = new QLineEdit(authCard_);
    usernameEdit_->setFixedWidth(kControlColumnWidth);
    usernameEdit_->setPlaceholderText(tr("Username"));
    usernameEdit_->setClearButtonEnabled(true);
    addRow(authCardLayout,
           tr("Username"),
           tr("Remote account name."),
           usernameEdit_, authCard_);

    passwordEdit_ = new QLineEdit(authCard_);
    passwordEdit_->setFixedWidth(kControlColumnWidth);
    passwordEdit_->setEchoMode(QLineEdit::Password);
    passwordEdit_->setPlaceholderText(tr("Password"));
    passwordRow_ = addRow(
        authCardLayout,
        tr("Password"),
        tr("Account password."),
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
        tr("SSH private key file."),
        keyInputWidget, authCard_);

    agentInfoRow_ = addRow(
        authCardLayout,
        tr("SSH agent"),
        tr("Uses identities loaded in your running ssh-agent."),
        nullptr, authCard_);

    content->addWidget(authCard_);

    // --- Section 3B: S3 Credentials ---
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
           tr("Account or IAM access key."),
           accessKeyEdit_, s3Card_);

    secretKeyEdit_ = new QLineEdit(s3Card_);
    secretKeyEdit_->setFixedWidth(kControlColumnWidth);
    secretKeyEdit_->setEchoMode(QLineEdit::Password);
    secretKeyEdit_->setPlaceholderText(tr("Secret access key"));
    addRow(s3CardLayout,
           tr("Secret access key"),
           tr("Matching signing secret key."),
           secretKeyEdit_, s3Card_);

    content->addWidget(s3Card_);
    content->addStretch(1);

    scroll->setWidget(container);

    splitRow->addWidget(navRail);
    splitRow->addWidget(scroll, 1);
    root->addLayout(splitRow, 1);

    // --- Bottom footer bar (matching ConnectionDialog & SettingsDialog) ---
    auto* footer = new QFrame(this);
    footer->setObjectName(QStringLiteral("settingsFooter"));
    auto* footerLayout = new QHBoxLayout(footer);
    footerLayout->setContentsMargins(16, 10, 16, 10);
    footerLayout->setSpacing(8);

    saveCredentialCheck_ = new QCheckBox(tr("Save password in system keyring"), footer);
    saveCredentialCheck_->setCursor(Qt::PointingHandCursor);

    cancelButton_ = new QPushButton(tr("Cancel"), footer);
    cancelButton_->setCursor(Qt::PointingHandCursor);

    saveButton_ = new QPushButton(tr("Save"), footer);
    saveButton_->setObjectName(QStringLiteral("primary"));
    saveButton_->setDefault(true);
    saveButton_->setCursor(Qt::PointingHandCursor);

    footerLayout->addWidget(saveCredentialCheck_);
    footerLayout->addStretch(1);
    footerLayout->addWidget(cancelButton_);
    footerLayout->addWidget(saveButton_);
    root->addWidget(footer);

    // Initial state
    updateProtocolIcons();
    updateCardDividers(bookmarkCard_);
    updateCardDividers(localFolderCard_);
    updateCardDividers(s3Card_);
    if (QAbstractButton* sftpBtn = protocolGroup_->button(static_cast<int>(Protocol::SFTP)))
        sftpBtn->setChecked(true);
    applyProtocolUi(Protocol::SFTP, true);
}

void BookmarkDialog::setupConnections() {
    connect(protocolGroup_, &QButtonGroup::idClicked,
            this, &BookmarkDialog::onProtocolSelected);
    connect(authMethodCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &BookmarkDialog::onAuthMethodChanged);
    connect(s3ProviderCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &BookmarkDialog::onS3ProviderChanged);
    connect(regionCombo_, &QComboBox::currentTextChanged,
            this, &BookmarkDialog::onRegionEdited);
    connect(browseKeyButton_, &QPushButton::clicked,
            this, &BookmarkDialog::onBrowseKey);
    connect(browseLocalButton_, &QPushButton::clicked,
            this, &BookmarkDialog::onBrowseLocalPath);
    connect(browseLocalFolderButton_, &QPushButton::clicked,
            this, &BookmarkDialog::onBrowseLocalFolder);
    connect(saveCredentialCheck_, &QCheckBox::toggled, this, [this](bool checked) {
        if (currentProtocol_ == Protocol::S3)
            saveS3SecretPref_ = checked;
        else
            savePasswordPref_ = checked;
    });
    connect(cancelButton_, &QPushButton::clicked, this, &QDialog::reject);
    connect(saveButton_, &QPushButton::clicked, this, &BookmarkDialog::validate);
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged,
            this, [this](bool) {
                updateProtocolIcons();
                if (browseLocalButton_)
                    browseLocalButton_->setIcon(icons::themed(QStringLiteral("folder-outline"), true));
            });
}

void BookmarkDialog::updateProtocolIcons() {
    const bool dark = ThemeManager::instance().isDark();
    for (const auto& meta : kProtocols) {
        if (QAbstractButton* btn = protocolGroup_->button(static_cast<int>(meta.protocol))) {
            btn->setIcon(icons::statusDot(ThemeManager::protocolColor(meta.protocol, dark), 8));
        }
    }
    if (QAbstractButton* localBtn = protocolGroup_->button(kLocalFolderNavId))
        localBtn->setIcon(icons::statusDot(ThemeManager::instance().tokens().textDim, 8));
}

void BookmarkDialog::updateCardDividers(QFrame* card) {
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

void BookmarkDialog::onProtocolSelected(int protocolId) {
    if (protocolId == kLocalFolderNavId) {
        applyLocalFolderUi();
        return;
    }
    applyProtocolUi(static_cast<Protocol>(protocolId), !updatingFromBookmark_);
}

void BookmarkDialog::applyLocalFolderUi() {
    errorBanner_->hide();
    localFolderMode_ = true;

    pageTitleLabel_->setText(tr("Local Folder"));
    pageSubtitleLabel_->setText(
        tr("Bookmark a folder on this computer and jump the local pane straight to it."));
    securitySummaryLabel_->setText(tr("On this computer"));
    nameEdit_->setPlaceholderText(tr("Optional display name"));

    serverSectionLabel_->hide();
    serverCard_->hide();
    authSectionLabel_->hide();
    authCard_->hide();
    s3SectionLabel_->hide();
    s3Card_->hide();
    saveCredentialCheck_->hide();

    localFolderSectionLabel_->show();
    localFolderCard_->show();
}

void BookmarkDialog::applyProtocolUi(Protocol protocol, bool resetDefaults) {
    errorBanner_->hide();
    currentProtocol_ = protocol;
    localFolderMode_ = false;

    nameEdit_->setPlaceholderText(tr("Production Web Server"));
    localFolderSectionLabel_->hide();
    localFolderCard_->hide();
    serverCard_->show();

    const ProtocolMeta& meta = metaFor(currentProtocol_);
    pageTitleLabel_->setText(tr(meta.pageTitle));
    pageSubtitleLabel_->setText(tr(meta.pageSubtitle));
    securitySummaryLabel_->setText(tr(meta.securityNote));

    if (resetDefaults) {
        portSpin_->setValue(defaultPort(currentProtocol_));
    }

    const bool isS3 = (currentProtocol_ == Protocol::S3);
    const bool isSsh = (currentProtocol_ == Protocol::SFTP || currentProtocol_ == Protocol::SCP);

    serverSectionLabel_->setText(isS3 ? tr("STORAGE ENDPOINT") : tr("SERVER"));
    serverSectionLabel_->show();
    s3ProviderRow_->setVisible(isS3);
    s3BucketRegionRow_->setVisible(isS3);

    if (isS3) {
        hostTitleLabel_->setText(tr("Endpoint & port"));
        hostHintLabel_->setText(tr("S3 endpoint host and port."));
        if (resetDefaults) {
            onS3ProviderChanged(s3ProviderCombo_->currentIndex());
        }
    } else {
        hostTitleLabel_->setText(tr("Host & port"));
        hostHintLabel_->setText(tr("Server address and TCP port."));
        hostEdit_->setPlaceholderText(tr("hostname or IP address"));
    }

    authSectionLabel_->setVisible(!isS3);
    authCard_->setVisible(!isS3);
    s3SectionLabel_->setVisible(isS3);
    s3Card_->setVisible(isS3);

    authMethodRow_->setVisible(isSsh);
    if (!isSsh) {
        const QSignalBlocker blocker(authMethodCombo_);
        authMethodCombo_->setCurrentIndex(0);
    }

    onAuthMethodChanged(authMethodCombo_->currentIndex());
    updateCardDividers(serverCard_);
    updateCardDividers(authCard_);
    updateCardDividers(s3Card_);
}

void BookmarkDialog::onAuthMethodChanged(int index) {
    const auto method = static_cast<AuthMethod>(authMethodCombo_->itemData(index).toInt());
    const bool isSsh = (currentProtocol_ == Protocol::SFTP || currentProtocol_ == Protocol::SCP);

    const bool showPassword = !isSsh || method == AuthMethod::Password ||
                              method == AuthMethod::KeyboardInteractive;
    const bool showKeyFile = isSsh && method == AuthMethod::PublicKey;
    const bool showAgentInfo = isSsh && method == AuthMethod::Agent;

    passwordRow_->setVisible(showPassword);
    keyFileRow_->setVisible(showKeyFile);
    agentInfoRow_->setVisible(showAgentInfo);

    if (currentProtocol_ == Protocol::S3) {
        const QSignalBlocker blocker(saveCredentialCheck_);
        saveCredentialCheck_->setText(tr("Save secret key in system keyring"));
        saveCredentialCheck_->setChecked(saveS3SecretPref_);
        saveCredentialCheck_->setVisible(true);
    } else {
        const QSignalBlocker blocker(saveCredentialCheck_);
        saveCredentialCheck_->setText(tr("Save password in system keyring"));
        saveCredentialCheck_->setChecked(savePasswordPref_);
        saveCredentialCheck_->setVisible(showPassword);
    }

    updateCardDividers(authCard_);
}

void BookmarkDialog::onS3ProviderChanged(int index) {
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
        if (!updatingFromBookmark_) {
            regionCombo_->setCurrentText(it->defaultRegion);
        } else if (!prevRegion.isEmpty()) {
            regionCombo_->setCurrentText(prevRegion);
        }
    }

    hostEdit_->setPlaceholderText(it->endpointPlaceholder);

    if (!updatingFromBookmark_) {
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

void BookmarkDialog::onRegionEdited(const QString& region) {
    if (currentProtocol_ != Protocol::S3 || updatingFromBookmark_)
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

void BookmarkDialog::onBrowseKey() {
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Select Private Key"), QDir::homePath() + QStringLiteral("/.ssh"));
    if (!path.isEmpty())
        keyPathEdit_->setText(path);
}

void BookmarkDialog::onBrowseLocalPath() {
    const QString startDir = localPathEdit_->text().trimmed().isEmpty()
        ? QDir::homePath()
        : localPathEdit_->text().trimmed();
    const QString dir = QFileDialog::getExistingDirectory(
        this, tr("Choose Starting Local Folder"), startDir);
    if (!dir.isEmpty())
        localPathEdit_->setText(dir);
}

void BookmarkDialog::onBrowseLocalFolder() {
    const QString current = Bookmark::normalizeLocalPath(localFolderEdit_->text());
    const QString startDir = (!current.isEmpty() && QDir(current).exists()) ? current : QDir::homePath();
    const QString dir = QFileDialog::getExistingDirectory(
        this, tr("Choose Folder to Bookmark"), startDir);
    if (!dir.isEmpty())
        localFolderEdit_->setText(QDir::toNativeSeparators(dir));
}

void BookmarkDialog::showValidationError(const QString& message) {
    errorBanner_->setText(message);
    errorBanner_->show();
}

void BookmarkDialog::validate() {
    errorBanner_->hide();

    if (localFolderMode_) {
        const QString path = Bookmark::normalizeLocalPath(localFolderEdit_->text());
        if (path.isEmpty()) {
            showValidationError(tr("Please choose a folder to bookmark."));
            localFolderEdit_->setFocus();
            return;
        }
        if (!QDir::isAbsolutePath(path)) {
            showValidationError(tr("Please enter the full path to the folder."));
            localFolderEdit_->setFocus();
            return;
        }
        if (!QDir(path).exists() && path != originalLocalFolder_) {
            showValidationError(tr("The folder \"%1\" does not exist.")
                                .arg(QDir::toNativeSeparators(path)));
            localFolderEdit_->setFocus();
            return;
        }
        accept();
        return;
    }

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

Bookmark BookmarkDialog::bookmark() const {
    Bookmark bm;
    if (!bookmarkId_.isNull()) {
        bm.setId(bookmarkId_);
        if (createdAt_.isValid()) bm.setCreatedAt(createdAt_);
        if (lastUsed_.isValid()) bm.setLastUsed(lastUsed_);
        bm.setSortOrder(sortOrder_);
    }

    bm.setName(nameEdit_->text().trimmed());
    bm.setFolderId(folderCombo_->currentData().toString());

    if (localFolderMode_) {
        // Local folders carry no server or credential fields.
        bm.setKind(Bookmark::Kind::LocalFolder);
        bm.setLocalPath(Bookmark::normalizeLocalPath(localFolderEdit_->text()));
        return bm;
    }

    bm.setProtocol(currentProtocol_);
    bm.setHost(hostEdit_->text().trimmed());
    bm.setPort(portSpin_->value());
    bm.setUsername(usernameEdit_->text());
    bm.setPassword(passwordEdit_->text());
    bm.setAuthMethod(static_cast<AuthMethod>(authMethodCombo_->currentData().toInt()));
    bm.setKeyPath(keyPathEdit_->text());
    bm.setRemotePath(remotePathEdit_->text());
    bm.setLocalPath(localPathEdit_->text());
    bm.setSavePassword(currentProtocol_ == Protocol::S3 ? saveS3SecretPref_
                                                        : savePasswordPref_);
    bm.setS3Bucket(bucketEdit_->text());
    bm.setS3Region(regionCombo_->currentText().trimmed());
    bm.setS3AccessKey(accessKeyEdit_->text());
    bm.setS3SecretKey(secretKeyEdit_->text());
    return bm;
}

void BookmarkDialog::setBookmark(const Bookmark& bm) {
    updatingFromBookmark_ = true;

    bookmarkId_ = bm.id();
    createdAt_ = bm.createdAt();
    lastUsed_ = bm.lastUsed();
    sortOrder_ = bm.sortOrder();

    nameEdit_->setText(bm.name());

    const int folderIdx = folderCombo_->findData(bm.folderId());
    if (folderIdx >= 0)
        folderCombo_->setCurrentIndex(folderIdx);

    if (bm.isLocalFolder()) {
        if (QAbstractButton* btn = protocolGroup_->button(kLocalFolderNavId))
            btn->setChecked(true);
        applyLocalFolderUi();
        originalLocalFolder_ = Bookmark::normalizeLocalPath(bm.localPath());
        localFolderEdit_->setText(QDir::toNativeSeparators(bm.localPath()));
        localFolderEdit_->setCursorPosition(0);
        setWindowTitle(tr("Edit Bookmark"));
        updatingFromBookmark_ = false;
        return;
    }

    if (QAbstractButton* btn = protocolGroup_->button(static_cast<int>(bm.protocol())))
        btn->setChecked(true);
    applyProtocolUi(bm.protocol(), false);

    if (bm.protocol() == Protocol::S3) {
        const S3Provider detectedProvider = detectS3Provider(bm.host());
        const int providerIndex = s3ProviderCombo_->findData(static_cast<int>(detectedProvider));
        if (providerIndex >= 0) {
            s3ProviderCombo_->setCurrentIndex(providerIndex);
            onS3ProviderChanged(providerIndex);
        }
    }

    hostEdit_->setText(bm.host());
    hostEdit_->setCursorPosition(0);
    portSpin_->setValue(bm.port() > 0 ? bm.port() : defaultPort(bm.protocol()));
    usernameEdit_->setText(bm.username());

    QString loadedPassword = bm.password();
    QString loadedS3Secret = bm.s3SecretKey();
    if (bm.savePassword()) {
        if (bm.protocol() == Protocol::S3 && loadedS3Secret.isEmpty()) {
            auto secretRes = CredentialManager::instance().getS3Secret(bm.id());
            if (secretRes.isOk())
                loadedS3Secret = secretRes.value();
        } else if (bm.protocol() != Protocol::S3 && loadedPassword.isEmpty()) {
            auto passRes = CredentialManager::instance().getCredential(bm.id());
            if (passRes.isOk())
                loadedPassword = passRes.value();
        }
    }

    passwordEdit_->setText(loadedPassword);

    const int authIndex = authMethodCombo_->findData(static_cast<int>(bm.authMethod()));
    if (authIndex >= 0)
        authMethodCombo_->setCurrentIndex(authIndex);

    keyPathEdit_->setText(bm.keyPath());
    remotePathEdit_->setText(bm.remotePath());
    localPathEdit_->setText(bm.localPath());
    savePasswordPref_ = bm.savePassword();
    saveS3SecretPref_ = bm.savePassword();
    bucketEdit_->setText(bm.s3Bucket());
    regionCombo_->setCurrentText(bm.s3Region());
    accessKeyEdit_->setText(bm.s3AccessKey());
    secretKeyEdit_->setText(loadedS3Secret);

    onAuthMethodChanged(authMethodCombo_->currentIndex());
    setWindowTitle(tr("Edit Bookmark"));

    updatingFromBookmark_ = false;
}

} // namespace cove
