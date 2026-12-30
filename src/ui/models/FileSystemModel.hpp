#pragma once

#include "core/models/FileItem.hpp"
#include <QAbstractItemModel>
#include <QDir>
#include <QFileSystemWatcher>
#include <QTimer>
#include <vector>

namespace cove {

class FileSystemModel : public QAbstractItemModel {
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

    explicit FileSystemModel(QObject* parent = nullptr);
    ~FileSystemModel() override;

    void setRootPath(const QString& path);
    [[nodiscard]] QString rootPath() const { return rootPath_; }

    void setShowHidden(bool show);
    [[nodiscard]] bool showHidden() const { return showHidden_; }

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
    void fileDoubleClicked(const FileItem& item);
    void errorOccurred(const QString& error);
    void downloadRequested(const QStringList& remotePaths, const QString& localDir);
    void downloadItemsRequested(const std::vector<FileItem>& items, const QString& localDir);

private Q_SLOTS:
    void onDirectoryChanged(const QString& path);

private:
    void loadDirectory(const QString& path);
    QIcon iconForFile(const FileItem& item) const;

    QString rootPath_;
    std::vector<FileItem> items_;
    QFileSystemWatcher watcher_;
    QTimer refreshTimer_;
    bool showHidden_ = false;
};

} // namespace cove
