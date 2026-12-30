#pragma once

#include "core/S3Acl.hpp"
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QWidget>

class QComboBox;
class QGroupBox;

namespace cove {

class S3AclWidget : public QWidget {
    Q_OBJECT

public:
    explicit S3AclWidget(QWidget* parent = nullptr);

    void setAcl(const S3Acl& acl);
    [[nodiscard]] S3Acl acl() const;

    void setError(const QString& message);
    void setInfo(const QString& message);

Q_SIGNALS:
    void aclChanged();

private Q_SLOTS:
    void onAddGrant();
    void onRemoveGrant();
    void onPresetClicked(S3CannedAcl preset);

private:
    void setupUi();
    void addGrantRow(const S3Grant& grant);
    QComboBox* createGranteeCombo(const S3Grantee& grantee);
    QComboBox* createPermissionCombo(S3Permission permission);

    QLabel* ownerLabel_ = nullptr;
    QTableWidget* grantsTable_ = nullptr;
    QPushButton* addButton_ = nullptr;
    QPushButton* removeButton_ = nullptr;
    QGroupBox* presetGroup_ = nullptr;
    QLabel* errorLabel_ = nullptr;
    QLabel* infoLabel_ = nullptr;

    S3Grantee owner_;
    bool updating_ = false;
};

} // namespace cove
