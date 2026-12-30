#include "UnixPermissionsWidget.hpp"
#include <QFontDatabase>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QRegularExpressionValidator>

namespace cove {

UnixPermissionsWidget::UnixPermissionsWidget(QWidget* parent)
    : QWidget(parent) {
    setupUi();
    setupConnections();
}

void UnixPermissionsWidget::setupUi() {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    // Permission checkboxes
    auto* permsGroup = new QGroupBox(tr("Permissions"));
    auto* grid = new QGridLayout(permsGroup);

    // Header labels
    grid->addWidget(new QLabel(tr("Read")), 0, 1, Qt::AlignCenter);
    grid->addWidget(new QLabel(tr("Write")), 0, 2, Qt::AlignCenter);
    grid->addWidget(new QLabel(tr("Execute")), 0, 3, Qt::AlignCenter);

    // Owner row
    grid->addWidget(new QLabel(tr("Owner:")), 1, 0);
    ownerRead_ = new QCheckBox;
    ownerWrite_ = new QCheckBox;
    ownerExecute_ = new QCheckBox;
    grid->addWidget(ownerRead_, 1, 1, Qt::AlignCenter);
    grid->addWidget(ownerWrite_, 1, 2, Qt::AlignCenter);
    grid->addWidget(ownerExecute_, 1, 3, Qt::AlignCenter);

    // Group row
    grid->addWidget(new QLabel(tr("Group:")), 2, 0);
    groupRead_ = new QCheckBox;
    groupWrite_ = new QCheckBox;
    groupExecute_ = new QCheckBox;
    grid->addWidget(groupRead_, 2, 1, Qt::AlignCenter);
    grid->addWidget(groupWrite_, 2, 2, Qt::AlignCenter);
    grid->addWidget(groupExecute_, 2, 3, Qt::AlignCenter);

    // Other row
    grid->addWidget(new QLabel(tr("Other:")), 3, 0);
    otherRead_ = new QCheckBox;
    otherWrite_ = new QCheckBox;
    otherExecute_ = new QCheckBox;
    grid->addWidget(otherRead_, 3, 1, Qt::AlignCenter);
    grid->addWidget(otherWrite_, 3, 2, Qt::AlignCenter);
    grid->addWidget(otherExecute_, 3, 3, Qt::AlignCenter);

    layout->addWidget(permsGroup);

    // Octal and symbolic display
    auto* displayLayout = new QHBoxLayout;

    displayLayout->addWidget(new QLabel(tr("Octal:")));
    octalEdit_ = new QLineEdit;
    octalEdit_->setMaximumWidth(60);
    octalEdit_->setValidator(new QRegularExpressionValidator(
        QRegularExpression("[0-7]{3}"), octalEdit_));
    displayLayout->addWidget(octalEdit_);

    displayLayout->addSpacing(16);
    displayLayout->addWidget(new QLabel(tr("Symbolic:")));
    symbolicLabel_ = new QLabel;
    symbolicLabel_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    displayLayout->addWidget(symbolicLabel_);
    displayLayout->addStretch();

    layout->addLayout(displayLayout);

    // Owner/group info
    auto* infoLayout = new QFormLayout;
    ownerEdit_ = new QLineEdit;
    ownerEdit_->setReadOnly(true);
    groupEdit_ = new QLineEdit;
    groupEdit_->setReadOnly(true);
    infoLayout->addRow(tr("Owner:"), ownerEdit_);
    infoLayout->addRow(tr("Group:"), groupEdit_);
    layout->addLayout(infoLayout);
}

void UnixPermissionsWidget::setupConnections() {
    auto connectCheckbox = [this](QCheckBox* cb) {
        connect(cb, &QCheckBox::toggled, this, &UnixPermissionsWidget::onCheckboxChanged);
    };

    connectCheckbox(ownerRead_);
    connectCheckbox(ownerWrite_);
    connectCheckbox(ownerExecute_);
    connectCheckbox(groupRead_);
    connectCheckbox(groupWrite_);
    connectCheckbox(groupExecute_);
    connectCheckbox(otherRead_);
    connectCheckbox(otherWrite_);
    connectCheckbox(otherExecute_);

    connect(octalEdit_, &QLineEdit::textEdited, this, &UnixPermissionsWidget::onOctalEdited);
    connect(octalEdit_, &QLineEdit::editingFinished, this, &UnixPermissionsWidget::onOctalEditingFinished);
    connect(ownerEdit_, &QLineEdit::textEdited, this, [this](const QString&) {
        if (!updating_) Q_EMIT ownerChanged();
    });
    connect(groupEdit_, &QLineEdit::textEdited, this, [this](const QString&) {
        if (!updating_) Q_EMIT ownerChanged();
    });
}

void UnixPermissionsWidget::setPermissions(const Permissions& perms) {
    updating_ = true;

    ownerRead_->setChecked(perms.ownerRead);
    ownerWrite_->setChecked(perms.ownerWrite);
    ownerExecute_->setChecked(perms.ownerExecute);
    groupRead_->setChecked(perms.groupRead);
    groupWrite_->setChecked(perms.groupWrite);
    groupExecute_->setChecked(perms.groupExecute);
    otherRead_->setChecked(perms.otherRead);
    otherWrite_->setChecked(perms.otherWrite);
    otherExecute_->setChecked(perms.otherExecute);

    octalEdit_->setText(QString("%1").arg(perms.toOctal(), 3, 8, QChar('0')));
    symbolicLabel_->setText(perms.toString());

    updating_ = false;
}

Permissions UnixPermissionsWidget::permissions() const {
    Permissions perms;
    perms.ownerRead = ownerRead_->isChecked();
    perms.ownerWrite = ownerWrite_->isChecked();
    perms.ownerExecute = ownerExecute_->isChecked();
    perms.groupRead = groupRead_->isChecked();
    perms.groupWrite = groupWrite_->isChecked();
    perms.groupExecute = groupExecute_->isChecked();
    perms.otherRead = otherRead_->isChecked();
    perms.otherWrite = otherWrite_->isChecked();
    perms.otherExecute = otherExecute_->isChecked();
    return perms;
}

void UnixPermissionsWidget::setOwnerInfo(const QString& owner, const QString& group) {
    ownerEdit_->setText(owner);
    groupEdit_->setText(group);
}

QString UnixPermissionsWidget::owner() const {
    return ownerEdit_->text();
}

QString UnixPermissionsWidget::group() const {
    return groupEdit_->text();
}

void UnixPermissionsWidget::setOwnerEditable(bool editable) {
    ownerEditable_ = editable;
    const bool allowEdit = editable && !readOnly_;
    ownerEdit_->setReadOnly(!allowEdit);
    groupEdit_->setReadOnly(!allowEdit);
}

void UnixPermissionsWidget::setReadOnly(bool readOnly) {
    readOnly_ = readOnly;
    ownerRead_->setEnabled(!readOnly);
    ownerWrite_->setEnabled(!readOnly);
    ownerExecute_->setEnabled(!readOnly);
    groupRead_->setEnabled(!readOnly);
    groupWrite_->setEnabled(!readOnly);
    groupExecute_->setEnabled(!readOnly);
    otherRead_->setEnabled(!readOnly);
    otherWrite_->setEnabled(!readOnly);
    otherExecute_->setEnabled(!readOnly);
    octalEdit_->setReadOnly(readOnly);
    const bool allowOwner = ownerEditable_ && !readOnly;
    ownerEdit_->setReadOnly(!allowOwner);
    groupEdit_->setReadOnly(!allowOwner);
}

void UnixPermissionsWidget::onCheckboxChanged() {
    if (updating_) return;
    updating_ = true;
    updateFromCheckboxes();
    updating_ = false;
    Q_EMIT permissionsChanged();
}

void UnixPermissionsWidget::onOctalEdited() {
    if (updating_) return;
    if (octalEdit_->text().length() != 3) return;

    updating_ = true;
    updateFromOctal();
    updating_ = false;
    Q_EMIT permissionsChanged();
}

void UnixPermissionsWidget::onOctalEditingFinished() {
    if (updating_) return;
    if (octalEdit_->text().length() != 3) {
        updating_ = true;
        updateFromCheckboxes();
        updating_ = false;
    }
}

void UnixPermissionsWidget::updateFromCheckboxes() {
    Permissions perms = permissions();
    octalEdit_->setText(QString("%1").arg(perms.toOctal(), 3, 8, QChar('0')));
    symbolicLabel_->setText(perms.toString());
}

void UnixPermissionsWidget::updateFromOctal() {
    bool ok;
    int mode = octalEdit_->text().toInt(&ok, 8);
    if (!ok) return;

    Permissions perms = Permissions::fromOctal(mode);

    ownerRead_->setChecked(perms.ownerRead);
    ownerWrite_->setChecked(perms.ownerWrite);
    ownerExecute_->setChecked(perms.ownerExecute);
    groupRead_->setChecked(perms.groupRead);
    groupWrite_->setChecked(perms.groupWrite);
    groupExecute_->setChecked(perms.groupExecute);
    otherRead_->setChecked(perms.otherRead);
    otherWrite_->setChecked(perms.otherWrite);
    otherExecute_->setChecked(perms.otherExecute);

    symbolicLabel_->setText(perms.toString());
}

} // namespace cove
