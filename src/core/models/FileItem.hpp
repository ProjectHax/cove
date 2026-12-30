#pragma once

#include "core/Types.hpp"
#include <QString>
#include <QDateTime>
#include <QMetaType>

namespace cove {

class FileItem {
public:
    FileItem() = default;
    FileItem(QString name, QString path, FileType type, FileSize size = 0);

    [[nodiscard]] const QString& name() const { return name_; }
    void setName(const QString& name) { name_ = name; }

    [[nodiscard]] const QString& path() const { return path_; }
    void setPath(const QString& path) { path_ = path; }

    [[nodiscard]] FileType type() const { return type_; }
    void setType(FileType type) { type_ = type; }

    [[nodiscard]] FileSize size() const { return size_; }
    void setSize(FileSize size) { size_ = size; }

    [[nodiscard]] const Permissions& permissions() const { return permissions_; }
    void setPermissions(const Permissions& perms) { permissions_ = perms; }

    [[nodiscard]] const QDateTime& modifiedTime() const { return modifiedTime_; }
    void setModifiedTime(const QDateTime& time) { modifiedTime_ = time; }

    [[nodiscard]] const QDateTime& accessedTime() const { return accessedTime_; }
    void setAccessedTime(const QDateTime& time) { accessedTime_ = time; }

    [[nodiscard]] const QString& owner() const { return owner_; }
    void setOwner(const QString& owner) { owner_ = owner; }

    [[nodiscard]] const QString& group() const { return group_; }
    void setGroup(const QString& group) { group_ = group; }

    [[nodiscard]] const QString& linkTarget() const { return linkTarget_; }
    void setLinkTarget(const QString& target) { linkTarget_ = target; }

    [[nodiscard]] bool isDirectory() const { return type_ == FileType::Directory; }
    [[nodiscard]] bool isFile() const { return type_ == FileType::File; }
    [[nodiscard]] bool isSymlink() const { return type_ == FileType::Symlink; }

    [[nodiscard]] QString extension() const;
    [[nodiscard]] QString sizeString() const;
    [[nodiscard]] QString permissionsString() const;

    bool operator==(const FileItem& other) const;
    bool operator<(const FileItem& other) const;

private:
    QString name_;
    QString path_;
    FileType type_ = FileType::Unknown;
    FileSize size_ = 0;
    Permissions permissions_;
    QDateTime modifiedTime_;
    QDateTime accessedTime_;
    QString owner_;
    QString group_;
    QString linkTarget_;
};

} // namespace cove

Q_DECLARE_METATYPE(cove::FileItem)
