#include "FileSystemModel.hpp"
#include <QDataStream>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QIcon>
#include <QIODevice>
#include <QLocale>
#include <QMimeData>
#include <QUrl>
#include <algorithm>

namespace cove {

FileSystemModel::FileSystemModel(QObject* parent)
    : QAbstractItemModel(parent)
{
    refreshTimer_.setSingleShot(true);
    refreshTimer_.setInterval(150);
    connect(&refreshTimer_, &QTimer::timeout, this, &FileSystemModel::refresh);

    connect(&watcher_, &QFileSystemWatcher::directoryChanged,
            this, &FileSystemModel::onDirectoryChanged);
}

FileSystemModel::~FileSystemModel() = default;

void FileSystemModel::setRootPath(const QString& path) {
    if (rootPath_ == path) return;

    if (!rootPath_.isEmpty()) {
        watcher_.removePath(rootPath_);
    }

    refreshTimer_.stop();
    rootPath_ = path;

    if (!path.isEmpty() && QDir(path).exists()) {
        watcher_.addPath(path);
    }

    loadDirectory(path);
    Q_EMIT directoryChanged(path);
}

void FileSystemModel::setShowHidden(bool show) {
    if (showHidden_ == show) return;
    showHidden_ = show;
    refresh();
}

void FileSystemModel::refresh() {
    loadDirectory(rootPath_);
}

void FileSystemModel::loadDirectory(const QString& path) {
    beginResetModel();
    items_.clear();

    QDir dir(path);
    if (path.isEmpty() || !dir.exists()) {
        endResetModel();
        return;
    }

    QDir::Filters filters = QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System;
    if (showHidden_) {
        filters |= QDir::Hidden;
    }

    const QFileInfoList entries = dir.entryInfoList(filters, QDir::DirsFirst | QDir::Name);
    items_.reserve(static_cast<size_t>(entries.size()));

    for (const QFileInfo& info : entries) {
        FileItem item;
        item.setName(info.fileName());
        item.setPath(info.absoluteFilePath());

        if (info.isSymLink()) {
            item.setType(info.isDir() ? FileType::Directory : FileType::Symlink);
            item.setLinkTarget(info.symLinkTarget());
        } else if (info.isDir()) {
            item.setType(FileType::Directory);
        } else {
            item.setType(FileType::File);
        }

        item.setSize(std::max<FileSize>(0, info.size()));
        item.setModifiedTime(info.lastModified());
        item.setAccessedTime(info.lastRead());
        item.setOwner(info.owner());
        item.setGroup(info.group());

        QFile::Permissions perms = info.permissions();
        Permissions p;
        p.ownerRead = perms & QFile::ReadOwner;
        p.ownerWrite = perms & QFile::WriteOwner;
        p.ownerExecute = perms & QFile::ExeOwner;
        p.groupRead = perms & QFile::ReadGroup;
        p.groupWrite = perms & QFile::WriteGroup;
        p.groupExecute = perms & QFile::ExeGroup;
        p.otherRead = perms & QFile::ReadOther;
        p.otherWrite = perms & QFile::WriteOther;
        p.otherExecute = perms & QFile::ExeOther;
        item.setPermissions(p);

        items_.push_back(std::move(item));
    }

    endResetModel();
}

FileItem FileSystemModel::fileItem(const QModelIndex& index) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= static_cast<int>(items_.size())) {
        return {};
    }
    return items_[static_cast<size_t>(index.row())];
}

QModelIndex FileSystemModel::indexForPath(const QString& path) const {
    for (size_t i = 0; i < items_.size(); ++i) {
        if (items_[i].path() == path) {
            return createIndex(static_cast<int>(i), 0);
        }
    }
    return {};
}

QModelIndex FileSystemModel::index(int row, int column, const QModelIndex& parent) const {
    if (parent.isValid() || row < 0 || row >= static_cast<int>(items_.size()) ||
        column < 0 || column >= 4) {
        return {};
    }
    return createIndex(row, column);
}

QModelIndex FileSystemModel::parent(const QModelIndex&) const {
    return {};
}

int FileSystemModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return static_cast<int>(items_.size());
}

int FileSystemModel::columnCount(const QModelIndex&) const {
    return 4;
}

QVariant FileSystemModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= static_cast<int>(items_.size())) {
        return {};
    }

    const FileItem& item = items_[static_cast<size_t>(index.row())];

    if (role == Qt::DisplayRole) {
        switch (index.column()) {
            case 0: return item.name();
            case 1: return item.sizeString();
            case 2: return item.permissionsString();
            case 3: return QLocale().toString(item.modifiedTime(), QLocale::ShortFormat);
        }
    } else if (role == Qt::DecorationRole && index.column() == 0) {
        return iconForFile(item);
    } else if (role == NameRole) {
        return item.name();
    } else if (role == PathRole) {
        return item.path();
    } else if (role == TypeRole) {
        return static_cast<int>(item.type());
    } else if (role == SizeRole) {
        return static_cast<qlonglong>(item.size());
    } else if (role == PermissionsRole) {
        return item.permissionsString();
    } else if (role == ModifiedTimeRole) {
        return item.modifiedTime();
    }

    return {};
}

QVariant FileSystemModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
        return {};
    }

    switch (section) {
        case 0: return tr("Name");
        case 1: return tr("Size");
        case 2: return tr("Permissions");
        case 3: return tr("Modified");
    }

    return {};
}

Qt::ItemFlags FileSystemModel::flags(const QModelIndex& index) const {
    Qt::ItemFlags flags = QAbstractItemModel::flags(index);

    if (index.isValid() && index.row() >= 0 && index.row() < static_cast<int>(items_.size())) {
        flags |= Qt::ItemIsDragEnabled;
        const FileItem& item = items_[static_cast<size_t>(index.row())];
        if (item.isDirectory()) {
            flags |= Qt::ItemIsDropEnabled;
        }
    } else if (!index.isValid()) {
        flags |= Qt::ItemIsDropEnabled;
    }

    return flags;
}

QStringList FileSystemModel::mimeTypes() const {
    return {QStringLiteral("text/uri-list"), QStringLiteral("application/x-cove-remote-files")};
}

QMimeData* FileSystemModel::mimeData(const QModelIndexList& indexes) const {
    auto* mimeData = new QMimeData();
    QList<QUrl> urls;

    for (const QModelIndex& index : indexes) {
        if (index.isValid() && index.column() == 0 &&
            index.row() >= 0 && index.row() < static_cast<int>(items_.size())) {
            urls.append(QUrl::fromLocalFile(items_[static_cast<size_t>(index.row())].path()));
        }
    }

    mimeData->setUrls(urls);
    return mimeData;
}

bool FileSystemModel::dropMimeData(const QMimeData* data, Qt::DropAction action,
                                    int row, int column, const QModelIndex& parent) {
    Q_UNUSED(row)
    Q_UNUSED(column)

    if (action == Qt::IgnoreAction) return true;
    if (!data) return false;

    QString targetPath = rootPath_;
    if (parent.isValid() && parent.row() >= 0 && parent.row() < static_cast<int>(items_.size())) {
        const FileItem& item = items_[static_cast<size_t>(parent.row())];
        if (item.isDirectory()) {
            targetPath = item.path();
        }
    }

    if (data->hasFormat(QStringLiteral("application/x-cove-remote-files"))) {
        QByteArray remoteData = data->data(QStringLiteral("application/x-cove-remote-files"));
        QDataStream stream(&remoteData, QIODevice::ReadOnly);

        QStringList remotePaths;
        std::vector<FileItem> droppedItems;
        while (!stream.atEnd()) {
            QString path;
            int typeInt = 0;
            qint64 size = 0;
            stream >> path >> typeInt >> size;
            if (stream.status() != QDataStream::Ok || path.isEmpty()) {
                return false;
            }
            remotePaths.append(path);

            FileItem item;
            item.setPath(path);
            QString cleaned = path;
            while (cleaned.size() > 1 && cleaned.endsWith(QLatin1Char('/'))) {
                cleaned.chop(1);
            }
            item.setName(cleaned.section(QLatin1Char('/'), -1));
            if (typeInt >= static_cast<int>(FileType::File) &&
                typeInt <= static_cast<int>(FileType::Unknown)) {
                item.setType(static_cast<FileType>(typeInt));
            }
            item.setSize(std::max<FileSize>(0, size));
            droppedItems.push_back(std::move(item));
        }

        if (!remotePaths.isEmpty()) {
            Q_EMIT downloadItemsRequested(droppedItems, targetPath);
            Q_EMIT downloadRequested(remotePaths, targetPath);
            return true;
        }
    }

    return false;
}

Qt::DropActions FileSystemModel::supportedDropActions() const {
    return Qt::CopyAction | Qt::MoveAction;
}

void FileSystemModel::onDirectoryChanged(const QString& path) {
    if (path == rootPath_) {
        refreshTimer_.start();
    }
}

QIcon FileSystemModel::iconForFile(const FileItem& item) const {
    static QFileIconProvider iconProvider;

    if (item.isDirectory()) {
        return iconProvider.icon(QFileIconProvider::Folder);
    }

    QFileInfo info(item.path());
    return iconProvider.icon(info);
}

} // namespace cove
