#pragma once

#include "core/Types.hpp"
#include <QWidget>
#include <QCheckBox>
#include <QLineEdit>
#include <QLabel>

namespace cove {

class UnixPermissionsWidget : public QWidget {
    Q_OBJECT

public:
    explicit UnixPermissionsWidget(QWidget* parent = nullptr);

    void setPermissions(const Permissions& perms);
    [[nodiscard]] Permissions permissions() const;

    void setOwnerInfo(const QString& owner, const QString& group);
    [[nodiscard]] QString owner() const;
    [[nodiscard]] QString group() const;

    void setReadOnly(bool readOnly);
    void setOwnerEditable(bool editable);

Q_SIGNALS:
    void permissionsChanged();
    void ownerChanged();

private Q_SLOTS:
    void onCheckboxChanged();
    void onOctalEdited();
    void onOctalEditingFinished();

private:
    void setupUi();
    void setupConnections();
    void updateFromCheckboxes();
    void updateFromOctal();

    QCheckBox* ownerRead_;
    QCheckBox* ownerWrite_;
    QCheckBox* ownerExecute_;
    QCheckBox* groupRead_;
    QCheckBox* groupWrite_;
    QCheckBox* groupExecute_;
    QCheckBox* otherRead_;
    QCheckBox* otherWrite_;
    QCheckBox* otherExecute_;

    QLineEdit* octalEdit_;
    QLabel* symbolicLabel_;
    QLineEdit* ownerEdit_;
    QLineEdit* groupEdit_;

    bool updating_ = false;
    bool readOnly_ = false;
    bool ownerEditable_ = false;
};

} // namespace cove
