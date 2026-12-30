#include "ui/widgets/BookmarkDialog.hpp"

#include "core/config/Config.hpp"
#include "managers/BookmarkManager.hpp"
#include "managers/CredentialManager.hpp"

#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace cove {

BookmarkDialog::BookmarkDialog(QWidget* parent)
    : ChromeDialog(parent, tr("New Bookmark"))
{
    setupUi();
    setupConnections();
    setMinimumWidth(470);
}

BookmarkDialog::~BookmarkDialog() = default;

void BookmarkDialog::setupUi() {
    QVBoxLayout* mainLayout = body();

    errorBanner_ = new QLabel(this);
    errorBanner_->setObjectName(QStringLiteral("errorBanner"));
    errorBanner_->setWordWrap(true);
    errorBanner_->hide();
    mainLayout->addWidget(errorBanner_);

    auto* basicGroup = new QGroupBox(tr("Bookmark"), this);
    auto* basicLayout = new QFormLayout(basicGroup);
    basicLayout->setSpacing(10);

    nameEdit_ = new QLineEdit(basicGroup);
    nameEdit_->setPlaceholderText(tr("Production Web Server"));
    basicLayout->addRow(tr("Name"), nameEdit_);

    folderCombo_ = new QComboBox(basicGroup);
    folderCombo_->addItem(tr("(Top level)"), QString());
    for (const BookmarkFolder& folder : BookmarkManager::instance().folders()) {
        folderCombo_->addItem(folder.name(), folder.id().toString());
    }
    basicLayout->addRow(tr("Folder"), folderCombo_);
    mainLayout->addWidget(basicGroup);

    auto* serverGroup = new QGroupBox(tr("Server"), this);
    auto* serverLayout = new QFormLayout(serverGroup);
    serverLayout->setSpacing(10);

    protocolCombo_ = new QComboBox(serverGroup);
    protocolCombo_->addItem(tr("SFTP"), static_cast<int>(Protocol::SFTP));
    protocolCombo_->addItem(tr("SCP"), static_cast<int>(Protocol::SCP));
    protocolCombo_->addItem(tr("FTP"), static_cast<int>(Protocol::FTP));
    protocolCombo_->addItem(tr("FTPS"), static_cast<int>(Protocol::FTPS));
    protocolCombo_->addItem(tr("S3"), static_cast<int>(Protocol::S3));
    protocolCombo_->addItem(tr("WebDAV"), static_cast<int>(Protocol::WebDAV));
    protocolCombo_->addItem(tr("WebDAVS"), static_cast<int>(Protocol::WebDAVS));
    serverLayout->addRow(tr("Protocol"), protocolCombo_);

    hostEdit_ = new QLineEdit(serverGroup);
    hostEdit_->setPlaceholderText(tr("hostname or IP address"));
    hostLabel_ = new QLabel(tr("Host"), serverGroup);
    serverLayout->addRow(hostLabel_, hostEdit_);

    portSpin_ = new QSpinBox(serverGroup);
    portSpin_->setRange(1, 65535);
    portSpin_->setValue(22);
    serverLayout->addRow(tr("Port"), portSpin_);

    remotePathEdit_ = new QLineEdit(serverGroup);
    remotePathEdit_->setPlaceholderText(tr("/ (optional)"));
    serverLayout->addRow(tr("Remote path"), remotePathEdit_);

    localPathEdit_ = new QLineEdit(serverGroup);
    localPathEdit_->setPlaceholderText(tr("(optional)"));
    serverLayout->addRow(tr("Local path"), localPathEdit_);

    mainLayout->addWidget(serverGroup);

    authGroup_ = new QGroupBox(tr("Authentication"), this);
    auto* authLayout = new QFormLayout(authGroup_);
    authLayout->setSpacing(10);

    usernameEdit_ = new QLineEdit(authGroup_);
    authLayout->addRow(tr("Username"), usernameEdit_);

    authMethodCombo_ = new QComboBox(authGroup_);
    authMethodCombo_->addItem(tr("Password"), static_cast<int>(AuthMethod::Password));
    authMethodCombo_->addItem(tr("Public Key"), static_cast<int>(AuthMethod::PublicKey));
    authMethodCombo_->addItem(tr("SSH Agent"), static_cast<int>(AuthMethod::Agent));
    authLayout->addRow(tr("Method"), authMethodCombo_);

    passwordEdit_ = new QLineEdit(authGroup_);
    passwordEdit_->setEchoMode(QLineEdit::Password);
    passwordLabel_ = new QLabel(tr("Password"), authGroup_);
    authLayout->addRow(passwordLabel_, passwordEdit_);

    keyFileRow_ = new QWidget(authGroup_);
    auto* keyLayout = new QHBoxLayout(keyFileRow_);
    keyLayout->setContentsMargins(0, 0, 0, 0);
    keyLayout->setSpacing(6);
    keyPathEdit_ = new QLineEdit(keyFileRow_);
    if (const QString defaultKey = Config::instance().defaultSshKeyPath(); !defaultKey.isEmpty())
        keyPathEdit_->setText(defaultKey);
    browseKeyButton_ = new QPushButton(tr("Browse…"), keyFileRow_);
    keyLayout->addWidget(keyPathEdit_, 1);
    keyLayout->addWidget(browseKeyButton_);
    authLayout->addRow(tr("Key file"), keyFileRow_);
    connect(browseKeyButton_, &QPushButton::clicked, this, &BookmarkDialog::onBrowseKey);

    savePasswordCheck_ = new QCheckBox(tr("Save password in system keyring"), authGroup_);
    authLayout->addRow(QString(), savePasswordCheck_);

    mainLayout->addWidget(authGroup_);

    s3Group_ = new QGroupBox(tr("S3 Settings"), this);
    auto* s3Layout = new QFormLayout(s3Group_);
    s3Layout->setSpacing(10);

    s3ProviderCombo_ = new QComboBox(s3Group_);
    for (const auto& p : s3Providers()) {
        s3ProviderCombo_->addItem(p.displayName, static_cast<int>(p.provider));
    }
    s3Layout->addRow(tr("Provider"), s3ProviderCombo_);

    bucketEdit_ = new QLineEdit(s3Group_);
    bucketEdit_->setPlaceholderText(tr("(optional — browse all buckets)"));
    s3Layout->addRow(tr("Bucket"), bucketEdit_);

    regionEdit_ = new QLineEdit(s3Group_);
    regionEdit_->setPlaceholderText(tr("us-east-1"));
    s3Layout->addRow(tr("Region"), regionEdit_);

    accessKeyEdit_ = new QLineEdit(s3Group_);
    accessKeyEdit_->setPlaceholderText(tr("AKIA…"));
    s3Layout->addRow(tr("Access key"), accessKeyEdit_);

    secretKeyEdit_ = new QLineEdit(s3Group_);
    secretKeyEdit_->setEchoMode(QLineEdit::Password);
    s3Layout->addRow(tr("Secret key"), secretKeyEdit_);

    saveS3SecretCheck_ = new QCheckBox(tr("Save secret key in system keyring"), s3Group_);
    saveS3SecretCheck_->setChecked(true);
    s3Layout->addRow(QString(), saveS3SecretCheck_);

    mainLayout->addWidget(s3Group_);
    s3Group_->hide();

    buttonBox_ = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
    buttonBox_->button(QDialogButtonBox::Save)->setObjectName(QStringLiteral("primary"));
    mainLayout->addWidget(buttonBox_);

    onProtocolChanged(0);
    onAuthMethodChanged(0);
}

void BookmarkDialog::setupConnections() {
    connect(protocolCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &BookmarkDialog::onProtocolChanged);
    connect(authMethodCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &BookmarkDialog::onAuthMethodChanged);
    connect(s3ProviderCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &BookmarkDialog::onS3ProviderChanged);
    connect(regionEdit_, &QLineEdit::textChanged,
            this, &BookmarkDialog::updateS3Endpoint);
    connect(buttonBox_, &QDialogButtonBox::accepted, this, &BookmarkDialog::validate);
    connect(buttonBox_, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

void BookmarkDialog::onProtocolChanged(int index) {
    const auto protocol = static_cast<Protocol>(protocolCombo_->itemData(index).toInt());
    applyProtocolUi(protocol, true);
}

void BookmarkDialog::applyProtocolUi(Protocol protocol, bool resetDefaults) {
    errorBanner_->hide();
    if (resetDefaults) {
        portSpin_->setValue(defaultPort(protocol));
    }

    const bool isS3 = (protocol == Protocol::S3);
    s3Group_->setVisible(isS3);
    authGroup_->setVisible(!isS3);

    if (isS3) {
        hostLabel_->setText(tr("Endpoint"));
        hostEdit_->setPlaceholderText(tr("s3.amazonaws.com"));
        const auto provider = static_cast<S3Provider>(s3ProviderCombo_->currentData().toInt());
        bool endpointEditable = true;
        for (const auto& info : s3Providers()) {
            if (info.provider == provider) {
                endpointEditable = info.endpointEditable;
                break;
            }
        }
        hostEdit_->setReadOnly(!endpointEditable);
        if (resetDefaults) {
            onS3ProviderChanged(s3ProviderCombo_->currentIndex());
        }
    } else {
        hostLabel_->setText(tr("Host"));
        hostEdit_->setPlaceholderText(tr("hostname or IP address"));
        hostEdit_->setReadOnly(false);
    }

    const bool isSsh = (protocol == Protocol::SFTP || protocol == Protocol::SCP);
    authMethodCombo_->setEnabled(isSsh);
    keyFileRow_->setVisible(isSsh);
    if (auto* formLayout = qobject_cast<QFormLayout*>(authGroup_->layout())) {
        if (QWidget* label = formLayout->labelForField(keyFileRow_))
            label->setVisible(isSsh);
    }
    if (!isSsh) {
        const QSignalBlocker blocker(authMethodCombo_);
        authMethodCombo_->setCurrentIndex(0);
        onAuthMethodChanged(0);
    }

    const int currentWidth = std::max(width(), minimumWidth());
    adjustSize();
    resize(currentWidth, sizeHint().height());
}

void BookmarkDialog::onAuthMethodChanged(int index) {
    const auto method = static_cast<AuthMethod>(authMethodCombo_->itemData(index).toInt());
    const bool isPassword = (method == AuthMethod::Password ||
                             method == AuthMethod::KeyboardInteractive);
    passwordEdit_->setVisible(isPassword);
    passwordLabel_->setVisible(isPassword);
    keyPathEdit_->setEnabled(method == AuthMethod::PublicKey);
    if (browseKeyButton_) {
        browseKeyButton_->setEnabled(method == AuthMethod::PublicKey);
    }
}

void BookmarkDialog::onS3ProviderChanged(int index) {
    const auto provider = static_cast<S3Provider>(s3ProviderCombo_->itemData(index).toInt());
    const auto providers = s3Providers();

    const S3ProviderInfo* info = nullptr;
    for (const auto& p : providers) {
        if (p.provider == provider) {
            info = &p;
            break;
        }
    }
    if (!info)
        return;

    regionEdit_->setPlaceholderText(info->regionPlaceholder);
    hostEdit_->setReadOnly(!info->endpointEditable);
    hostEdit_->setPlaceholderText(info->endpointPlaceholder);
    portSpin_->setValue(info->defaultPort);

    if (!info->endpointPattern.isEmpty()) {
        updateS3Endpoint();
    } else {
        hostEdit_->clear();
    }
}

void BookmarkDialog::updateS3Endpoint() {
    const auto provider = static_cast<S3Provider>(s3ProviderCombo_->currentData().toInt());
    for (const auto& info : s3Providers()) {
        if (info.provider == provider) {
            if (!info.endpointPattern.isEmpty() && (!info.endpointEditable || hostEdit_->text().trimmed().isEmpty())) {
                hostEdit_->setText(buildS3Endpoint(info, regionEdit_->text().trimmed()));
            }
            break;
        }
    }
}

void BookmarkDialog::onBrowseKey() {
    const QString path = QFileDialog::getOpenFileName(this, tr("Select Private Key"),
                                                      QDir::homePath() + QStringLiteral("/.ssh"));
    if (!path.isEmpty())
        keyPathEdit_->setText(path);
}

void BookmarkDialog::showValidationError(const QString& message) {
    errorBanner_->setText(message);
    errorBanner_->show();
    const int currentWidth = std::max(width(), minimumWidth());
    adjustSize();
    resize(currentWidth, sizeHint().height());
}

void BookmarkDialog::validate() {
    errorBanner_->hide();
    const auto protocol = static_cast<Protocol>(protocolCombo_->currentData().toInt());

    if (protocol != Protocol::S3 && hostEdit_->text().trimmed().isEmpty()) {
        showValidationError(tr("Please enter a server hostname or IP address."));
        hostEdit_->setFocus();
        return;
    }

    if (protocol == Protocol::S3) {
        if (accessKeyEdit_->text().trimmed().isEmpty()) {
            showValidationError(tr("Please enter an S3 access key."));
            accessKeyEdit_->setFocus();
            return;
        }
        if (secretKeyEdit_->text().trimmed().isEmpty()) {
            showValidationError(tr("Please enter an S3 secret key."));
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

    const auto proto = static_cast<Protocol>(protocolCombo_->currentData().toInt());
    bm.setName(nameEdit_->text().trimmed());
    bm.setFolderId(folderCombo_->currentData().toString());
    bm.setProtocol(proto);
    bm.setHost(hostEdit_->text().trimmed());
    bm.setPort(portSpin_->value());
    bm.setUsername(usernameEdit_->text());
    bm.setPassword(passwordEdit_->text());
    bm.setAuthMethod(static_cast<AuthMethod>(authMethodCombo_->currentData().toInt()));
    bm.setKeyPath(keyPathEdit_->text());
    bm.setRemotePath(remotePathEdit_->text());
    bm.setLocalPath(localPathEdit_->text());
    bm.setSavePassword(proto == Protocol::S3 ? saveS3SecretCheck_->isChecked()
                                             : savePasswordCheck_->isChecked());
    bm.setS3Bucket(bucketEdit_->text());
    bm.setS3Region(regionEdit_->text());
    bm.setS3AccessKey(accessKeyEdit_->text());
    bm.setS3SecretKey(secretKeyEdit_->text());
    return bm;
}

void BookmarkDialog::setBookmark(const Bookmark& bm) {
    bookmarkId_ = bm.id();
    createdAt_ = bm.createdAt();
    lastUsed_ = bm.lastUsed();
    sortOrder_ = bm.sortOrder();

    const QSignalBlocker blocker1(protocolCombo_);
    const QSignalBlocker blocker2(authMethodCombo_);
    const QSignalBlocker blocker3(s3ProviderCombo_);
    const QSignalBlocker blocker4(regionEdit_);

    nameEdit_->setText(bm.name());

    const int folderIdx = folderCombo_->findData(bm.folderId());
    if (folderIdx >= 0)
        folderCombo_->setCurrentIndex(folderIdx);

    const int protoIndex = protocolCombo_->findData(static_cast<int>(bm.protocol()));
    if (protoIndex >= 0)
        protocolCombo_->setCurrentIndex(protoIndex);

    hostEdit_->setText(bm.host());
    portSpin_->setValue(bm.port());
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
    savePasswordCheck_->setChecked(bm.savePassword());
    saveS3SecretCheck_->setChecked(bm.savePassword());
    bucketEdit_->setText(bm.s3Bucket());
    regionEdit_->setText(bm.s3Region());
    accessKeyEdit_->setText(bm.s3AccessKey());
    secretKeyEdit_->setText(loadedS3Secret);

    if (bm.protocol() == Protocol::S3) {
        const S3Provider detectedProvider = detectS3Provider(bm.host());
        const int providerIndex = s3ProviderCombo_->findData(static_cast<int>(detectedProvider));
        if (providerIndex >= 0)
            s3ProviderCombo_->setCurrentIndex(providerIndex);
    }

    applyProtocolUi(bm.protocol(), false);
    onAuthMethodChanged(authMethodCombo_->currentIndex());
    setWindowTitle(tr("Edit Bookmark"));
}

} // namespace cove
