#pragma once

#include "core/models/Bookmark.hpp"
#include "core/models/Connection.hpp"
#include "ui/chrome/WindowChrome.hpp"

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QFrame;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QVBoxLayout;

namespace cove {

class ConnectionDialog : public ChromeDialog {
    Q_OBJECT

public:
    explicit ConnectionDialog(QWidget* parent = nullptr);
    ~ConnectionDialog() override;

    [[nodiscard]] ConnectionParams connectionParams() const;
    void setConnectionParams(const ConnectionParams& params);

    [[nodiscard]] bool saveAsBookmark() const;
    [[nodiscard]] Bookmark toBookmark() const;

private Q_SLOTS:
    void onProtocolSelected(int protocolId);
    void onAuthMethodChanged(int index);
    void onS3ProviderChanged(int index);
    void onRegionEdited(const QString& region);
    void onSaveBookmarkToggled(bool checked);
    void onBrowseKey();
    void onClearFields();
    void validate();

private:
    void setupUi();
    void setupConnections();
    void updateProtocolIcons();
    void updateCardDividers(QFrame* card);
    void showValidationError(const QString& message);
    [[nodiscard]] Protocol currentProtocol() const;

    // Left protocol navigation rail
    QButtonGroup* protocolGroup_ = nullptr;
    QLabel* securitySummaryLabel_ = nullptr;

    // Right page header & validation
    QLabel* pageTitleLabel_ = nullptr;
    QLabel* pageSubtitleLabel_ = nullptr;
    QLabel* errorBanner_ = nullptr;

    // Server / Endpoint card
    QLabel* serverSectionLabel_ = nullptr;
    QFrame* serverCard_ = nullptr;
    QWidget* s3ProviderRow_ = nullptr;
    QComboBox* s3ProviderCombo_ = nullptr;
    QLabel* hostTitleLabel_ = nullptr;
    QLabel* hostHintLabel_ = nullptr;
    QLineEdit* hostEdit_ = nullptr;
    QSpinBox* portSpin_ = nullptr;
    QWidget* remotePathRow_ = nullptr;
    QLineEdit* remotePathEdit_ = nullptr;
    QWidget* bucketRow_ = nullptr;
    QLineEdit* bucketEdit_ = nullptr;
    QWidget* regionRow_ = nullptr;
    QComboBox* regionCombo_ = nullptr;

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

    // Bookmark & keyring card
    QFrame* bookmarkCard_ = nullptr;
    QCheckBox* saveBookmarkCheck_ = nullptr;
    QWidget* bookmarkNameRow_ = nullptr;
    QLineEdit* bookmarkNameEdit_ = nullptr;
    QWidget* savePasswordRow_ = nullptr;
    QCheckBox* savePasswordCheck_ = nullptr;

    // Footer buttons
    QPushButton* clearButton_ = nullptr;
    QPushButton* cancelButton_ = nullptr;
    QPushButton* connectButton_ = nullptr;

    Protocol currentProtocol_ = Protocol::SFTP;
    bool updatingFromParams_ = false;
};

} // namespace cove
