#include "FileItem.hpp"
#include <QFileInfo>
#include <QLocale>

namespace cove {

FileItem::FileItem(QString name, QString path, FileType type, FileSize size)
    : name_(std::move(name))
    , path_(std::move(path))
    , type_(type)
    , size_(size)
{
}

QString FileItem::extension() const {
    if (type_ != FileType::File) {
        return {};
    }
    int dotPos = name_.lastIndexOf('.');
    if (dotPos > 0 && dotPos < name_.length() - 1) {
        return name_.mid(dotPos + 1).toLower();
    }
    return {};
}

QString FileItem::sizeString() const {
    if (type_ == FileType::Directory) {
        return {};
    }

    constexpr FileSize KB = 1024;
    constexpr FileSize MB = KB * 1024;
    constexpr FileSize GB = MB * 1024;
    constexpr FileSize TB = GB * 1024;

    QLocale locale;

    if (size_ >= TB) {
        return locale.toString(static_cast<double>(size_) / TB, 'f', 2) + " TB";
    }
    if (size_ >= GB) {
        return locale.toString(static_cast<double>(size_) / GB, 'f', 2) + " GB";
    }
    if (size_ >= MB) {
        return locale.toString(static_cast<double>(size_) / MB, 'f', 2) + " MB";
    }
    if (size_ >= KB) {
        return locale.toString(static_cast<double>(size_) / KB, 'f', 2) + " KB";
    }
    return locale.toString(size_) + " B";
}

QString FileItem::permissionsString() const {
    return permissions_.toString();
}

bool FileItem::operator==(const FileItem& other) const {
    return path_ == other.path_ && name_ == other.name_;
}

bool FileItem::operator<(const FileItem& other) const {
    if (type_ == FileType::Directory && other.type_ != FileType::Directory) {
        return true;
    }
    if (type_ != FileType::Directory && other.type_ == FileType::Directory) {
        return false;
    }
    return name_.compare(other.name_, Qt::CaseInsensitive) < 0;
}

} // namespace cove
