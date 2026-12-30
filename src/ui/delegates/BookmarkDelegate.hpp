#pragma once

#include <QSet>
#include <QString>
#include <QStyledItemDelegate>

namespace cove {

class BookmarkDelegate : public QStyledItemDelegate {
    Q_OBJECT

public:
    explicit BookmarkDelegate(QObject* parent = nullptr);
    ~BookmarkDelegate() override;

    // Keys formatted as "proto|host|port" for active connection green dots.
    void setActiveEndpoints(const QSet<QString>& endpoints) { activeEndpoints_ = endpoints; }

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override;
    [[nodiscard]] QSize sizeHint(const QStyleOptionViewItem& option,
                                 const QModelIndex& index) const override;
    void updateEditorGeometry(QWidget* editor, const QStyleOptionViewItem& option,
                              const QModelIndex& index) const override;

private:
    void drawBookmarkItem(QPainter* painter, const QStyleOptionViewItem& option,
                          const QModelIndex& index) const;
    void drawFolderItem(QPainter* painter, const QStyleOptionViewItem& option,
                        const QModelIndex& index) const;

    QSet<QString> activeEndpoints_;
};

} // namespace cove
