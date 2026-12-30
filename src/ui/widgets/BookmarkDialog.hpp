#pragma once

#include "core/models/Bookmark.hpp"
#include "core/utils/S3Providers.hpp"
#include "ui/chrome/WindowChrome.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>

namespace cove {

class BookmarkDialog : public ChromeDialog {
    Q_OBJECT

public:
    explicit BookmarkDialog(QWidget* parent = nullptr);
    ~BookmarkDialog() override;

    [[nodiscard]] Bookmark bookmark() const;
    void setBookmark(const Bookmark& bookmark);

private Q_SLOTS:
    void onProtocolChanged(int index);
    void onAuthMethodChanged(int index);
    void onS3ProviderChanged(int index);
    void updateS3Endpoint();
    void onBrowseKey();
    void validate();

private:
    void setupUi();
    void setupConnections();
    void applyProtocolUi(Protocol protocol, bool resetDefaults);
    void showValidationError(const QString& message);

    QLabel* errorBanner_ = nullptr;
    QLineEdit* nameEdit_ = nullptr;
    QComboBox* folderCombo_ = nullptr;
    QComboBox* protocolCombo_ = nullptr;
    QLineEdit* hostEdit_ = nullptr;
    QSpinBox* portSpin_ = nullptr;
    QLineEdit* usernameEdit_ = nullptr;
    QLineEdit* passwordEdit_ = nullptr;
    QLabel* passwordLabel_ = nullptr;
    QComboBox* authMethodCombo_ = nullptr;
    QLineEdit* keyPathEdit_ = nullptr;
    QPushButton* browseKeyButton_ = nullptr;
    QWidget* keyFileRow_ = nullptr;
    QLineEdit* remotePathEdit_ = nullptr;
    QLineEdit* localPathEdit_ = nullptr;
    QCheckBox* savePasswordCheck_ = nullptr;
    QCheckBox* saveS3SecretCheck_ = nullptr;
    QComboBox* s3ProviderCombo_ = nullptr;
    QLineEdit* bucketEdit_ = nullptr;
    QLineEdit* regionEdit_ = nullptr;
    QLineEdit* accessKeyEdit_ = nullptr;
    QLineEdit* secretKeyEdit_ = nullptr;
    QGroupBox* authGroup_ = nullptr;
    QGroupBox* s3Group_ = nullptr;
    QLabel* hostLabel_ = nullptr;
    QDialogButtonBox* buttonBox_ = nullptr;

    BookmarkId bookmarkId_;
    QDateTime createdAt_;
    QDateTime lastUsed_;
    int sortOrder_ = 0;
};

} // namespace cove
