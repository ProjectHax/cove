#include "RemoteFileModel.hpp"
#include "core/config/Config.hpp"
#include <QDataStream>
#include <QFileIconProvider>
#include <QIcon>
#include <QIODevice>
#include <QLocale>
#include <QMimeData>
#include <QUrl>
#include <algorithm>

namespace cove {

RemoteFileModel::RemoteFileModel(QObject* parent)
    : QAbstractItemModel(parent)
{
}

RemoteFileModel::~RemoteFileModel() = default;

void RemoteFileModel::setHandler(ProtocolHandlerPtr handler) {
    if (handler_) {
        disconnect(handler_.get(), nullptr, this, nullptr);
    }

    handler_ = std::move(handler);
    currentPath_.clear();
    hasMore_ = false;
    continuationToken_.clear();

    if (handler_) {
        connect(handler_.get(), &IProtocolHandler::directoryChanged,
                this, &RemoteFileModel::onHandlerDirectoryChanged);
    }

    if (handler_ && handler_->isConnected()) {
        setCurrentPath(handler_->currentPath());
    } else {
        beginResetModel();
        items_.clear();
        endResetModel();
    }
}

void RemoteFileModel::setCurrentPath(const QString& path) {
    if (currentPath_ == path) return;

    currentPath_ = path;
    loadDirectory(path);
    Q_EMIT directoryChanged(path);
}

void RemoteFileModel::setShowHidden(bool show) {
    if (showHidden_ == show) return;
    showHidden_ = show;
    refresh();
}

void RemoteFileModel::refresh() {
    loadDirectory(currentPath_);
}

void RemoteFileModel::loadDirectory(const QString& path) {
    if (!handler_ || !handler_->isConnected()) {
        beginResetModel();
        items_.clear();
        hasMore_ = false;
        continuationToken_.clear();
        endResetModel();
        return;
    }

    loading_ = true;
    Q_EMIT loadingStarted();

    ListOptions options;
    options.includeHidden = showHidden_;
    options.followSymlinks = Config::instance().followSymlinks();

    auto result = handler_->listDirectoryPaged(path, options);
    QString errorMessage;

    beginResetModel();
    items_.clear();

    if (result.isOk()) {
        auto& listResult = result.value();
        items_ = std::move(listResult.items);
        hasMore_ = listResult.hasMore;
        continuationToken_ = listResult.continuationToken;
        std::sort(items_.begin(), items_.end());
    } else {
        hasMore_ = false;
        continuationToken_.clear();
        errorMessage = result.error().message;
    }

    endResetModel();

    loading_ = false;
    if (!errorMessage.isEmpty()) {
        Q_EMIT errorOccurred(errorMessage);
    }
    Q_EMIT loadingFinished();
}

void RemoteFileModel::loadNextPage() {
    if (!hasMore_ || loading_) return;
    if (!handler_ || !handler_->isConnected()) return;

    loading_ = true;
    Q_EMIT loadingStarted();

    ListOptions options;
    options.includeHidden = showHidden_;
    options.followSymlinks = Config::instance().followSymlinks();
    options.continuationToken = continuationToken_;

    auto result = handler_->listDirectoryPaged(currentPath_, options);
    QString errorMessage;

    if (result.isOk()) {
        auto& listResult = result.value();
        hasMore_ = listResult.hasMore;
        continuationToken_ = listResult.continuationToken;

        if (!listResult.items.empty()) {
            int first = static_cast<int>(items_.size());
            int last = first + static_cast<int>(listResult.items.size()) - 1;
            beginInsertRows(QModelIndex(), first, last);
            items_.insert(items_.end(),
                          std::make_move_iterator(listResult.items.begin()),
                          std::make_move_iterator(listResult.items.end()));
            endInsertRows();
        }
    } else {
        hasMore_ = false;
        continuationToken_.clear();
        errorMessage = result.error().message;
    }

    loading_ = false;
    if (!errorMessage.isEmpty()) {
        Q_EMIT errorOccurred(errorMessage);
    }
    Q_EMIT loadingFinished();
}

FileItem RemoteFileModel::fileItem(const QModelIndex& index) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= static_cast<int>(items_.size())) {
        return {};
    }
    return items_[static_cast<size_t>(index.row())];
}

QModelIndex RemoteFileModel::indexForPath(const QString& path) const {
    for (size_t i = 0; i < items_.size(); ++i) {
        if (items_[i].path() == path) {
            return createIndex(static_cast<int>(i), 0);
        }
    }
    return {};
}

QModelIndex RemoteFileModel::index(int row, int column, const QModelIndex& parent) const {
    if (parent.isValid() || row < 0 || row >= static_cast<int>(items_.size()) ||
        column < 0 || column >= 4) {
        return {};
    }
    return createIndex(row, column);
}

QModelIndex RemoteFileModel::parent(const QModelIndex&) const {
    return {};
}

int RemoteFileModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return static_cast<int>(items_.size());
}

int RemoteFileModel::columnCount(const QModelIndex&) const {
    return 4;
}

QVariant RemoteFileModel::data(const QModelIndex& index, int role) const {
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

QVariant RemoteFileModel::headerData(int section, Qt::Orientation orientation, int role) const {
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

Qt::ItemFlags RemoteFileModel::flags(const QModelIndex& index) const {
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

QStringList RemoteFileModel::mimeTypes() const {
    return {QStringLiteral("text/uri-list"), QStringLiteral("application/x-cove-remote-files")};
}

QMimeData* RemoteFileModel::mimeData(const QModelIndexList& indexes) const {
    auto* mimeData = new QMimeData();
    QList<QUrl> urls;
    QByteArray remoteData;
    QDataStream stream(&remoteData, QIODevice::WriteOnly);

    const ConnectionId connId = handler_ ? handler_->connectionId() : ConnectionId();
    const QString connHost = connId.toString(QUuid::WithoutBraces);

    for (const QModelIndex& index : indexes) {
        if (index.isValid() && index.column() == 0 &&
            index.row() >= 0 && index.row() < static_cast<int>(items_.size())) {
            const FileItem& item = items_[static_cast<size_t>(index.row())];
            QUrl u;
            u.setScheme(QStringLiteral("remote"));
            u.setHost(connHost);
            u.setPath(item.path());
            urls.append(u);
            stream << item.path() << static_cast<int>(item.type()) << static_cast<qint64>(item.size());
        }
    }

    mimeData->setUrls(urls);
    mimeData->setData(QStringLiteral("application/x-cove-remote-files"), remoteData);
    return mimeData;
}

bool RemoteFileModel::dropMimeData(const QMimeData* data, Qt::DropAction action,
                                    int row, int column, const QModelIndex& parent) {
    Q_UNUSED(row)
    Q_UNUSED(column)

    if (action == Qt::IgnoreAction) return true;
    if (!data || !data->hasUrls()) return false;

    QString targetPath = currentPath_;
    if (parent.isValid() && parent.row() >= 0 && parent.row() < static_cast<int>(items_.size())) {
        const FileItem& item = items_[static_cast<size_t>(parent.row())];
        if (item.isDirectory()) {
            targetPath = item.path();
        }
    }

    const QList<QUrl> urls = data->urls();
    QStringList localPaths;

    for (const QUrl& url : urls) {
        if (url.isLocalFile()) {
            localPaths.append(url.toLocalFile());
        }
    }

    if (!localPaths.isEmpty()) {
        Q_EMIT uploadRequested(localPaths, targetPath);
        return true;
    }

    return false;
}

Qt::DropActions RemoteFileModel::supportedDropActions() const {
    return Qt::CopyAction | Qt::MoveAction;
}

void RemoteFileModel::onHandlerDirectoryChanged(const QString& path) {
    if (path == currentPath_) {
        refresh();
    }
}

QIcon RemoteFileModel::iconForFile(const FileItem& item) const {
    static QFileIconProvider iconProvider;

    if (item.isDirectory()) {
        return iconProvider.icon(QFileIconProvider::Folder);
    }

    return iconProvider.icon(QFileIconProvider::File);
}

} // namespace cove
