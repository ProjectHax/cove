#pragma once

#include "core/models/FileItem.hpp"
#include "protocol/IProtocolHandler.hpp"
#include "ui/chrome/WindowChrome.hpp"
#include <QDialogButtonBox>
#include <QTabWidget>

namespace cove {

class UnixPermissionsWidget;
class S3AclWidget;

class FilePropertiesDialog : public ChromeDialog {
    Q_OBJECT

public:
    enum Mode { Local, Remote };

    FilePropertiesDialog(const QList<FileItem>& items, Mode mode,
                         ProtocolHandlerPtr handler = nullptr,
                         QWidget* parent = nullptr);

private Q_SLOTS:
    bool onApply();

private:
    void setupUi();
    void setupGeneralTab();
    void setupPermissionsTab();
    void setupAclTab();
    bool applyPermissions();
    bool applyOwnership();
    bool applyAcl();
    bool setLocalPermissions(const QString& path, const Permissions& perms);

    QList<FileItem> items_;
    Mode mode_;
    ProtocolHandlerPtr handler_;

    QTabWidget* tabWidget_;
    QDialogButtonBox* buttonBox_;
    UnixPermissionsWidget* permissionsWidget_ = nullptr;
    S3AclWidget* aclWidget_ = nullptr;

    Permissions originalPermissions_;
    QString originalOwner_;
    QString originalGroup_;
    S3Acl originalAcl_;
    bool multipleSelection_ = false;
    bool permsReadOnly_ = false;
    bool ownerEditable_ = false;
    bool permsModified_ = false;
    bool ownerModified_ = false;
    bool aclLoaded_ = false;
    bool aclModified_ = false;
};

} // namespace cove
