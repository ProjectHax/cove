#pragma once

#include "core/models/Bookmark.hpp"
#include "core/utils/S3Providers.hpp"
#include "ui/chrome/WindowChrome.hpp"

#include <QDateTime>

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QFrame;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;

namespace cove {

class BookmarkDialog : public ChromeDialog {
    Q_OBJECT

public:
    explicit BookmarkDialog(QWidget* parent = nullptr);
    ~BookmarkDialog() override;

    [[nodiscard]] Bookmark bookmark() const;
    void setBookmark(const Bookmark& bookmark);

private Q_SLOTS:
    void onProtocolSelected(int protocolId);
    void onAuthMethodChanged(int index);
    void onS3ProviderChanged(int index);
    void onRegionEdited(const QString& region);
    void onBrowseKey();
    void onBrowseLocalPath();
    void onBrowseLocalFolder();
    void validate();

private:
    void setupUi();
    void setupConnections();
    void updateProtocolIcons();
    void updateCardDividers(QFrame* card);
    void applyProtocolUi(Protocol protocol, bool resetDefaults);
    void applyLocalFolderUi();
    void showValidationError(const QString& message);

    // Left protocol navigation rail
    QButtonGroup* protocolGroup_ = nullptr;
    QLabel* securitySummaryLabel_ = nullptr;

    // Page header & validation
    QLabel* pageTitleLabel_ = nullptr;
    QLabel* pageSubtitleLabel_ = nullptr;
    QLabel* errorBanner_ = nullptr;

    // Bookmark card
    QFrame* bookmarkCard_ = nullptr;
    QLineEdit* nameEdit_ = nullptr;
    QComboBox* folderCombo_ = nullptr;

    // Server / Endpoint card
    QLabel* serverSectionLabel_ = nullptr;
    QFrame* serverCard_ = nullptr;
    QWidget* s3ProviderRow_ = nullptr;
    QComboBox* s3ProviderCombo_ = nullptr;
    QLabel* hostTitleLabel_ = nullptr;
    QLabel* hostHintLabel_ = nullptr;
    QLineEdit* hostEdit_ = nullptr;
    QSpinBox* portSpin_ = nullptr;
    QWidget* s3BucketRegionRow_ = nullptr;
    QLineEdit* bucketEdit_ = nullptr;
    QComboBox* regionCombo_ = nullptr;
    QLineEdit* remotePathEdit_ = nullptr;
    QLineEdit* localPathEdit_ = nullptr;
    QPushButton* browseLocalButton_ = nullptr;

    // Local folder card (local-folder bookmarks only)
    QLabel* localFolderSectionLabel_ = nullptr;
    QFrame* localFolderCard_ = nullptr;
    QLineEdit* localFolderEdit_ = nullptr;
    QPushButton* browseLocalFolderButton_ = nullptr;

    // Authentication card (non-S3)
    QLabel* authSectionLabel_ = nullptr;
    QFrame* authCard_ = nullptr;
    QWidget* authMethodRow_ = nullptr;
    QComboBox* authMethodCombo_ = nullptr;
    QLineEdit* usernameEdit_ = nullptr;
    QWidget* passwordRow_ = nullptr;
    QLineEdit* passwordEdit_ = nullptr;
    QWidget* keyFileRow_ = nullptr;
    QLineEdit* keyPathEdit_ = nullptr;
    QPushButton* browseKeyButton_ = nullptr;
    QWidget* agentInfoRow_ = nullptr;

    // S3 credentials card
    QLabel* s3SectionLabel_ = nullptr;
    QFrame* s3Card_ = nullptr;
    QLineEdit* accessKeyEdit_ = nullptr;
    QLineEdit* secretKeyEdit_ = nullptr;

    // Footer controls
    QCheckBox* saveCredentialCheck_ = nullptr;
    QPushButton* cancelButton_ = nullptr;
    QPushButton* saveButton_ = nullptr;

    bool savePasswordPref_ = false;
    bool saveS3SecretPref_ = true;

    Protocol currentProtocol_ = Protocol::SFTP;
    bool localFolderMode_ = false;
    bool updatingFromBookmark_ = false;

    // Path a local-folder bookmark had when loaded, so an unchanged location
    // that is temporarily unavailable (unmounted drive) can still be saved.
    QString originalLocalFolder_;

    BookmarkId bookmarkId_;
    QDateTime createdAt_;
    QDateTime lastUsed_;
    int sortOrder_ = 0;
};

} // namespace cove
