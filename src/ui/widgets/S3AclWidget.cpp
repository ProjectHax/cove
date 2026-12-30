#include "S3AclWidget.hpp"
#include "core/utils/ThemeManager.hpp"
#include <QComboBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QVBoxLayout>

namespace cove {

S3AclWidget::S3AclWidget(QWidget* parent)
    : QWidget(parent) {
    setupUi();
}

void S3AclWidget::setupUi() {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    // Owner info
    auto* ownerGroup = new QGroupBox(tr("Owner"), this);
    auto* ownerLayout = new QHBoxLayout(ownerGroup);
    ownerLabel_ = new QLabel(tr("—"), ownerGroup);
    ownerLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    ownerLayout->addWidget(ownerLabel_);
    layout->addWidget(ownerGroup);

    // Separate error banner and informational label
    errorLabel_ = new QLabel(this);
    errorLabel_->setObjectName(QStringLiteral("errorBanner"));
    errorLabel_->setWordWrap(true);
    errorLabel_->hide();
    layout->addWidget(errorLabel_);

    infoLabel_ = new QLabel(this);
    infoLabel_->setObjectName(QStringLiteral("dimLabel"));
    infoLabel_->setWordWrap(true);
    infoLabel_->hide();
    layout->addWidget(infoLabel_);

    // Grants table
    auto* grantsGroup = new QGroupBox(tr("Access Control List"), this);
    auto* grantsLayout = new QVBoxLayout(grantsGroup);

    grantsTable_ = new QTableWidget(0, 2, grantsGroup);
    grantsTable_->setHorizontalHeaderLabels({tr("Grantee"), tr("Permission")});
    grantsTable_->horizontalHeader()->setStretchLastSection(true);
    grantsTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    grantsTable_->verticalHeader()->hide();
    grantsTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    grantsTable_->setSelectionMode(QAbstractItemView::SingleSelection);
    grantsLayout->addWidget(grantsTable_);

    // Add/Remove buttons
    auto* buttonLayout = new QHBoxLayout;
    addButton_ = new QPushButton(tr("Add Grant"), grantsGroup);
    removeButton_ = new QPushButton(tr("Remove Grant"), grantsGroup);
    buttonLayout->addWidget(addButton_);
    buttonLayout->addWidget(removeButton_);
    buttonLayout->addStretch();
    grantsLayout->addLayout(buttonLayout);

    layout->addWidget(grantsGroup);

    // Quick presets
    presetGroup_ = new QGroupBox(tr("Quick Presets"), this);
    auto* presetLayout = new QHBoxLayout(presetGroup_);

    auto addPreset = [this, presetLayout](const QString& label, S3CannedAcl acl) {
        auto* btn = new QPushButton(label, presetGroup_);
        connect(btn, &QPushButton::clicked, this, [this, acl]() { onPresetClicked(acl); });
        presetLayout->addWidget(btn);
    };

    addPreset(tr("Private"), S3CannedAcl::Private);
    addPreset(tr("Public Read"), S3CannedAcl::PublicRead);
    addPreset(tr("Public Read/Write"), S3CannedAcl::PublicReadWrite);
    presetLayout->addStretch();

    layout->addWidget(presetGroup_);

    connect(addButton_, &QPushButton::clicked, this, &S3AclWidget::onAddGrant);
    connect(removeButton_, &QPushButton::clicked, this, &S3AclWidget::onRemoveGrant);
}

void S3AclWidget::setAcl(const S3Acl& acl) {
    updating_ = true;
    owner_ = acl.owner;

    const QString ownerText = acl.owner.displayName.isEmpty()
        ? acl.owner.id
        : QStringLiteral("%1 (%2)").arg(acl.owner.displayName, acl.owner.id);
    ownerLabel_->setText(ownerText.isEmpty() ? tr("—") : ownerText);

    errorLabel_->hide();
    grantsTable_->setEnabled(true);
    addButton_->setEnabled(true);
    removeButton_->setEnabled(true);
    presetGroup_->setEnabled(true);

    grantsTable_->setRowCount(0);
    for (const S3Grant& grant : acl.grants) {
        addGrantRow(grant);
    }

    updating_ = false;
}

S3Acl S3AclWidget::acl() const {
    S3Acl result;
    result.owner = owner_;

    for (int row = 0; row < grantsTable_->rowCount(); ++row) {
        auto* granteeCombo = qobject_cast<QComboBox*>(grantsTable_->cellWidget(row, 0));
        auto* permCombo = qobject_cast<QComboBox*>(grantsTable_->cellWidget(row, 1));

        if (!granteeCombo || !permCombo) {
            continue;
        }

        S3Grant grant;
        const QVariant data = granteeCombo->currentData();
        if (data.canConvert<S3Grantee>()) {
            grant.grantee = data.value<S3Grantee>();
        } else {
            grant.grantee = owner_;
        }

        grant.permission = static_cast<S3Permission>(permCombo->currentData().toInt());
        result.grants.append(grant);
    }

    return result;
}

void S3AclWidget::setError(const QString& message) {
    errorLabel_->setText(message);
    errorLabel_->show();
    grantsTable_->setEnabled(false);
    addButton_->setEnabled(false);
    removeButton_->setEnabled(false);
    presetGroup_->setEnabled(false);
}

void S3AclWidget::setInfo(const QString& message) {
    infoLabel_->setText(message);
    infoLabel_->setVisible(!message.isEmpty());
}

void S3AclWidget::onAddGrant() {
    S3Grant grant;
    grant.grantee = owner_;
    grant.permission = S3Permission::Read;
    addGrantRow(grant);
    Q_EMIT aclChanged();
}

void S3AclWidget::onRemoveGrant() {
    const int row = grantsTable_->currentRow();
    if (row >= 0) {
        grantsTable_->removeRow(row);
        Q_EMIT aclChanged();
    }
}

void S3AclWidget::onPresetClicked(S3CannedAcl preset) {
    updating_ = true;
    grantsTable_->setRowCount(0);

    S3Grant ownerGrant;
    ownerGrant.grantee = owner_;
    ownerGrant.permission = S3Permission::FullControl;
    addGrantRow(ownerGrant);

    switch (preset) {
        case S3CannedAcl::Private:
            break;
        case S3CannedAcl::PublicRead: {
            S3Grant g;
            g.grantee.type = S3GranteeType::Group;
            g.grantee.group = S3Group::AllUsers;
            g.grantee.id = s3GroupUri(S3Group::AllUsers);
            g.permission = S3Permission::Read;
            addGrantRow(g);
            break;
        }
        case S3CannedAcl::PublicReadWrite: {
            S3Grant readGrant;
            readGrant.grantee.type = S3GranteeType::Group;
            readGrant.grantee.group = S3Group::AllUsers;
            readGrant.grantee.id = s3GroupUri(S3Group::AllUsers);
            readGrant.permission = S3Permission::Read;
            addGrantRow(readGrant);

            S3Grant writeGrant;
            writeGrant.grantee.type = S3GranteeType::Group;
            writeGrant.grantee.group = S3Group::AllUsers;
            writeGrant.grantee.id = s3GroupUri(S3Group::AllUsers);
            writeGrant.permission = S3Permission::Write;
            addGrantRow(writeGrant);
            break;
        }
        case S3CannedAcl::AuthenticatedRead: {
            S3Grant g;
            g.grantee.type = S3GranteeType::Group;
            g.grantee.group = S3Group::AuthenticatedUsers;
            g.grantee.id = s3GroupUri(S3Group::AuthenticatedUsers);
            g.permission = S3Permission::Read;
            addGrantRow(g);
            break;
        }
        case S3CannedAcl::BucketOwnerRead:
        case S3CannedAcl::BucketOwnerFullControl:
            break;
    }

    updating_ = false;
    Q_EMIT aclChanged();
}

void S3AclWidget::addGrantRow(const S3Grant& grant) {
    const int row = grantsTable_->rowCount();
    grantsTable_->insertRow(row);

    auto* granteeCombo = createGranteeCombo(grant.grantee);
    auto* permCombo = createPermissionCombo(grant.permission);

    grantsTable_->setCellWidget(row, 0, granteeCombo);
    grantsTable_->setCellWidget(row, 1, permCombo);

    connect(granteeCombo, &QComboBox::currentIndexChanged, this, [this](int) {
        if (!updating_) Q_EMIT aclChanged();
    });
    connect(permCombo, &QComboBox::currentIndexChanged, this, [this](int) {
        if (!updating_) Q_EMIT aclChanged();
    });
}

QComboBox* S3AclWidget::createGranteeCombo(const S3Grantee& grantee) {
    auto* combo = new QComboBox;

    S3Grantee allUsers;
    allUsers.type = S3GranteeType::Group;
    allUsers.group = S3Group::AllUsers;
    allUsers.id = s3GroupUri(S3Group::AllUsers);

    S3Grantee authUsers;
    authUsers.type = S3GranteeType::Group;
    authUsers.group = S3Group::AuthenticatedUsers;
    authUsers.id = s3GroupUri(S3Group::AuthenticatedUsers);

    const QString ownerDisplay = owner_.displayName.isEmpty() ? owner_.id : owner_.displayName;
    combo->addItem(tr("Owner (%1)").arg(ownerDisplay), QVariant::fromValue(owner_));
    combo->addItem(s3GroupDisplayString(S3Group::AllUsers), QVariant::fromValue(allUsers));
    combo->addItem(s3GroupDisplayString(S3Group::AuthenticatedUsers), QVariant::fromValue(authUsers));

    if (grantee.type == S3GranteeType::Group && grantee.group == S3Group::AllUsers) {
        combo->setCurrentIndex(1);
    } else if (grantee.type == S3GranteeType::Group && grantee.group == S3Group::AuthenticatedUsers) {
        combo->setCurrentIndex(2);
    } else if (grantee.type == S3GranteeType::CanonicalUser && grantee.id == owner_.id) {
        combo->setCurrentIndex(0);
    } else {
        // Preserve unknown Group URIs (e.g. LogDelivery), Email grantees, or other CanonicalUsers
        const QString display = s3GranteeDisplayString(grantee);
        combo->addItem(display.isEmpty() ? grantee.id : display, QVariant::fromValue(grantee));
        combo->setCurrentIndex(combo->count() - 1);
    }

    return combo;
}

QComboBox* S3AclWidget::createPermissionCombo(S3Permission permission) {
    auto* combo = new QComboBox;

    combo->addItem(s3PermissionDisplayString(S3Permission::FullControl),
                   static_cast<int>(S3Permission::FullControl));
    combo->addItem(s3PermissionDisplayString(S3Permission::Read),
                   static_cast<int>(S3Permission::Read));
    combo->addItem(s3PermissionDisplayString(S3Permission::Write),
                   static_cast<int>(S3Permission::Write));
    combo->addItem(s3PermissionDisplayString(S3Permission::ReadAcp),
                   static_cast<int>(S3Permission::ReadAcp));
    combo->addItem(s3PermissionDisplayString(S3Permission::WriteAcp),
                   static_cast<int>(S3Permission::WriteAcp));

    for (int i = 0; i < combo->count(); ++i) {
        if (combo->itemData(i).toInt() == static_cast<int>(permission)) {
            combo->setCurrentIndex(i);
            break;
        }
    }

    return combo;
}

} // namespace cove
