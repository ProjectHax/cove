#pragma once

#include "core/models/FileItem.hpp"
#include "protocol/IProtocolHandler.hpp"
#include <QAbstractItemModel>
#include <vector>

namespace cove {

class RemoteFileModel : public QAbstractItemModel {
    Q_OBJECT

public:
    enum Roles {
        NameRole = Qt::UserRole + 1,
        PathRole,
        TypeRole,
        SizeRole,
        PermissionsRole,
        ModifiedTimeRole,
        IconRole
    };

    explicit RemoteFileModel(QObject* parent = nullptr);
    ~RemoteFileModel() override;

    void setHandler(ProtocolHandlerPtr handler);
    [[nodiscard]] ProtocolHandlerPtr handler() const { return handler_; }

    void setCurrentPath(const QString& path);
    [[nodiscard]] QString currentPath() const { return currentPath_; }

    void setShowHidden(bool show);
    [[nodiscard]] bool showHidden() const { return showHidden_; }

    [[nodiscard]] bool hasMore() const { return hasMore_; }
    void loadNextPage();

    void refresh();

    [[nodiscard]] FileItem fileItem(const QModelIndex& index) const;
    [[nodiscard]] QModelIndex indexForPath(const QString& path) const;

    QModelIndex index(int row, int column, const QModelIndex& parent = {}) const override;
    QModelIndex parent(const QModelIndex& child) const override;
    int rowCount(const QModelIndex& parent = {}) const override;
    int columnCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;

    QStringList mimeTypes() const override;
    QMimeData* mimeData(const QModelIndexList& indexes) const override;
    bool dropMimeData(const QMimeData* data, Qt::DropAction action,
                      int row, int column, const QModelIndex& parent) override;
    Qt::DropActions supportedDropActions() const override;

Q_SIGNALS:
    void directoryChanged(const QString& path);
    void loadingStarted();
    void loadingFinished();
    void errorOccurred(const QString& error);
    void uploadRequested(const QStringList& localPaths, const QString& remoteDir);

private Q_SLOTS:
    void onHandlerDirectoryChanged(const QString& path);

private:
    void loadDirectory(const QString& path);
    QIcon iconForFile(const FileItem& item) const;

    ProtocolHandlerPtr handler_;
    QString currentPath_;
    std::vector<FileItem> items_;
    bool showHidden_ = false;
    bool loading_ = false;
    bool hasMore_ = false;
    QString continuationToken_;
};

} // namespace cove
