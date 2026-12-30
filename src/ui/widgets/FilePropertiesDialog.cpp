#include "FilePropertiesDialog.hpp"
#include "UnixPermissionsWidget.hpp"
#include "S3AclWidget.hpp"
#include "ui/chrome/Dialogs.hpp"
#include <QVBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QFile>
#ifndef _WIN32
#include <sys/types.h>
#include <pwd.h>
#include <grp.h>
#include <unistd.h>
#endif
#include <cerrno>
#include <cstring>

namespace cove {

FilePropertiesDialog::FilePropertiesDialog(const QList<FileItem>& items, Mode mode,
                                           ProtocolHandlerPtr handler,
                                           QWidget* parent)
    : ChromeDialog(parent,
                   items.size() > 1
                       ? tr("Properties — %1 items").arg(items.size())
                       : (!items.isEmpty() ? tr("Properties — %1").arg(items.first().name()) : tr("Properties")))
    , items_(items)
    , mode_(mode)
    , handler_(std::move(handler))
    , multipleSelection_(items.size() > 1) {
    if (!items_.isEmpty()) {
        originalPermissions_ = items_.first().permissions();
        originalOwner_ = items_.first().owner();
        originalGroup_ = items_.first().group();
    }

    setMinimumWidth(440);
    setupUi();
}

void FilePropertiesDialog::setupUi() {
    auto* layout = body();

    tabWidget_ = new QTabWidget(this);
    tabWidget_->setDocumentMode(true);
    setupGeneralTab();
    setupPermissionsTab();
    setupAclTab();
    layout->addWidget(tabWidget_);

    // Buttons
    buttonBox_ = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Apply, this);
    buttonBox_->button(QDialogButtonBox::Ok)->setObjectName(QStringLiteral("primary"));
    layout->addWidget(buttonBox_);

    connect(buttonBox_, &QDialogButtonBox::accepted, this, [this]() {
        if (onApply()) {
            accept();
        }
    });
    connect(buttonBox_, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttonBox_->button(QDialogButtonBox::Apply), &QPushButton::clicked,
            this, &FilePropertiesDialog::onApply);
}

void FilePropertiesDialog::setupGeneralTab() {
    auto* widget = new QWidget;
    auto* form = new QFormLayout(widget);

    if (multipleSelection_) {
        form->addRow(tr("Selection:"), new QLabel(tr("%1 items selected").arg(items_.size())));

        // Show total size for files
        FileSize totalSize = 0;
        int fileCount = 0, dirCount = 0;
        for (const FileItem& item : items_) {
            if (item.isFile()) {
                totalSize += item.size();
                fileCount++;
            } else if (item.isDirectory()) {
                dirCount++;
            }
        }

        QStringList parts;
        if (fileCount > 0) parts << tr("%1 files").arg(fileCount);
        if (dirCount > 0) parts << tr("%1 folders").arg(dirCount);
        form->addRow(tr("Contains:"), new QLabel(parts.join(", ")));

        if (totalSize > 0) {
            // Use first item's sizeString format as reference
            FileItem sizeRef;
            sizeRef.setSize(totalSize);
            form->addRow(tr("Total Size:"), new QLabel(sizeRef.sizeString()));
        }
    } else if (!items_.isEmpty()) {
        const FileItem& item = items_.first();
        form->addRow(tr("Name:"), new QLabel(item.name()));
        form->addRow(tr("Path:"), new QLabel(item.path()));

        QString typeStr;
        switch (item.type()) {
            case FileType::File: typeStr = tr("File"); break;
            case FileType::Directory: typeStr = tr("Directory"); break;
            case FileType::Symlink: typeStr = tr("Symbolic Link"); break;
            case FileType::Unknown: typeStr = tr("Unknown"); break;
        }
        form->addRow(tr("Type:"), new QLabel(typeStr));

        if (item.isFile()) {
            form->addRow(tr("Size:"), new QLabel(item.sizeString()));
        }

        if (item.modifiedTime().isValid()) {
            form->addRow(tr("Modified:"), new QLabel(
                item.modifiedTime().toString("yyyy-MM-dd hh:mm:ss")));
        }

        if (!item.owner().isEmpty()) {
            form->addRow(tr("Owner:"), new QLabel(item.owner()));
        }
        if (!item.group().isEmpty()) {
            form->addRow(tr("Group:"), new QLabel(item.group()));
        }

        if (item.isSymlink() && !item.linkTarget().isEmpty()) {
            form->addRow(tr("Link Target:"), new QLabel(item.linkTarget()));
        }
    }

    tabWidget_->addTab(widget, tr("General"));
}

void FilePropertiesDialog::setupPermissionsTab() {
    // Show Unix permissions tab for local files, or remote protocols that support it
    bool showPerms = (mode_ == Local);
    if (mode_ == Remote && handler_) {
        Protocol proto = handler_->protocol();
        showPerms = (proto == Protocol::SFTP || proto == Protocol::SCP ||
                     proto == Protocol::FTP || proto == Protocol::FTPS);
    }

    if (!showPerms || items_.isEmpty()) return;

    permissionsWidget_ = new UnixPermissionsWidget;
    permissionsWidget_->setPermissions(items_.first().permissions());

    if (!multipleSelection_) {
        permissionsWidget_->setOwnerInfo(items_.first().owner(), items_.first().group());
    }

    // Read-only if remote handler doesn't support permissions
    if (mode_ == Remote && handler_ && !handler_->supportsPermissions()) {
        permsReadOnly_ = true;
        permissionsWidget_->setReadOnly(true);
    }

    // Enable owner/group editing for local and SSH-based protocols
    if (mode_ == Local) {
#ifndef _WIN32
        ownerEditable_ = !permsReadOnly_;
        permissionsWidget_->setOwnerEditable(ownerEditable_);
#endif
    } else if (handler_) {
        Protocol proto = handler_->protocol();
        if (proto == Protocol::SFTP || proto == Protocol::SCP) {
            ownerEditable_ = !permsReadOnly_;
            permissionsWidget_->setOwnerEditable(ownerEditable_);
        }
    }

    connect(permissionsWidget_, &UnixPermissionsWidget::permissionsChanged, this, [this]() {
        permsModified_ = true;
    });
    connect(permissionsWidget_, &UnixPermissionsWidget::ownerChanged, this, [this]() {
        ownerModified_ = true;
    });

    tabWidget_->addTab(permissionsWidget_, tr("Permissions"));
}

void FilePropertiesDialog::setupAclTab() {
    if (mode_ != Remote || !handler_ || !handler_->supportsAcl()) return;
    if (items_.isEmpty()) return;

    // Don't show ACL tab for directories on S3 (common prefixes, not real objects)
    // For multi-selection, skip if any item is a directory
    for (const FileItem& item : items_) {
        if (item.isDirectory()) return;
    }

    aclWidget_ = new S3AclWidget;

    // Load ACL from the first item as a starting point
    auto result = handler_->getAcl(items_.first().path());
    if (result.isOk()) {
        originalAcl_ = result.value();
        aclLoaded_ = true;
        aclWidget_->setAcl(originalAcl_);
    } else {
        aclLoaded_ = false;
        aclWidget_->setError(tr("Failed to load ACL: %1").arg(result.error().message));
    }

    if (multipleSelection_) {
        aclWidget_->setInfo(tr("Changes will be applied to all %1 selected items.")
                               .arg(items_.size()));
    }

    connect(aclWidget_, &S3AclWidget::aclChanged, this, [this]() {
        aclModified_ = true;
    });

    tabWidget_->addTab(aclWidget_, tr("Access Control"));
}

bool FilePropertiesDialog::onApply() {
    bool allOk = true;
    if (permissionsWidget_) {
        if (!applyPermissions()) allOk = false;
        if (!applyOwnership()) allOk = false;
    }
    if (aclWidget_) {
        if (!applyAcl()) allOk = false;
    }
    return allOk;
}

bool FilePropertiesDialog::setLocalPermissions(const QString& path, const Permissions& perms) {
    QFile::Permissions qtPerms;
    if (perms.ownerRead) qtPerms |= QFile::ReadOwner;
    if (perms.ownerWrite) qtPerms |= QFile::WriteOwner;
    if (perms.ownerExecute) qtPerms |= QFile::ExeOwner;
    if (perms.groupRead) qtPerms |= QFile::ReadGroup;
    if (perms.groupWrite) qtPerms |= QFile::WriteGroup;
    if (perms.groupExecute) qtPerms |= QFile::ExeGroup;
    if (perms.otherRead) qtPerms |= QFile::ReadOther;
    if (perms.otherWrite) qtPerms |= QFile::WriteOther;
    if (perms.otherExecute) qtPerms |= QFile::ExeOther;
    return QFile::setPermissions(path, qtPerms);
}

bool FilePropertiesDialog::applyPermissions() {
    if (!permissionsWidget_ || permsReadOnly_ || !permsModified_) return true;

    Permissions newPerms = permissionsWidget_->permissions();
    if (newPerms == originalPermissions_ && !multipleSelection_) return true;

    QStringList errors;

    for (const FileItem& item : items_) {
        if (mode_ == Local) {
            if (!setLocalPermissions(item.path(), newPerms)) {
                errors << item.name();
            }
        } else if (handler_) {
            auto result = handler_->setPermissions(item.path(), newPerms);
            if (result.isError()) {
                errors << tr("%1: %2").arg(item.name(), result.error().message);
            }
        }
    }

    if (!errors.isEmpty()) {
        Dialogs::warning(this, tr("Error"),
            tr("Failed to set permissions on:\n%1").arg(errors.join("\n")));
        return false;
    }

    originalPermissions_ = newPerms;
    permsModified_ = false;
    return true;
}

bool FilePropertiesDialog::applyOwnership() {
    if (!permissionsWidget_ || !ownerEditable_ || !ownerModified_) return true;

    const QString newOwner = permissionsWidget_->owner().trimmed();
    const QString newGroup = permissionsWidget_->group().trimmed();

    if (newOwner.isEmpty() && newGroup.isEmpty()) {
        return true;
    }
    if (newOwner == originalOwner_ && newGroup == originalGroup_ && !multipleSelection_) {
        return true;
    }

    QStringList errors;

    for (const FileItem& item : items_) {
        if (mode_ == Local) {
#ifndef _WIN32
            // Resolve owner name to uid
            struct passwd* pw = nullptr;
            uid_t uid = static_cast<uid_t>(-1);
            if (!newOwner.isEmpty()) {
                pw = getpwnam(newOwner.toUtf8().constData());
                if (!pw) {
                    errors << tr("%1: unknown user '%2'").arg(item.name(), newOwner);
                    continue;
                }
                uid = pw->pw_uid;
            }

            // Resolve group name to gid
            struct group* gr = nullptr;
            gid_t gid = static_cast<gid_t>(-1);
            if (!newGroup.isEmpty()) {
                gr = getgrnam(newGroup.toUtf8().constData());
                if (!gr) {
                    errors << tr("%1: unknown group '%2'").arg(item.name(), newGroup);
                    continue;
                }
                gid = gr->gr_gid;
            }

            if (::chown(item.path().toUtf8().constData(), uid, gid) != 0) {
                errors << tr("%1: %2").arg(item.name(), QString::fromUtf8(strerror(errno)));
            }
#endif
        } else if (handler_) {
            auto result = handler_->setOwner(item.path(), newOwner, newGroup);
            if (result.isError()) {
                errors << tr("%1: %2").arg(item.name(), result.error().message);
            }
        }
    }

    if (!errors.isEmpty()) {
        Dialogs::warning(this, tr("Error"),
            tr("Failed to change ownership on:\n%1").arg(errors.join("\n")));
        return false;
    }

    originalOwner_ = newOwner;
    originalGroup_ = newGroup;
    ownerModified_ = false;
    return true;
}

bool FilePropertiesDialog::applyAcl() {
    if (!aclWidget_ || !aclLoaded_ || !aclModified_) return true;

    S3Acl newAcl = aclWidget_->acl();
    if (newAcl == originalAcl_ && !multipleSelection_) return true;

    if (!handler_) return false;

    QStringList errors;

    for (const FileItem& item : items_) {
        auto result = handler_->setAcl(item.path(), newAcl);
        if (result.isError()) {
            errors << tr("%1: %2").arg(item.name(), result.error().message);
        }
    }

    if (!errors.isEmpty()) {
        Dialogs::warning(this, tr("Error"),
            tr("Failed to set ACL on:\n%1").arg(errors.join("\n")));
        return false;
    }

    originalAcl_ = newAcl;
    aclModified_ = false;
    return true;
}

} // namespace cove
