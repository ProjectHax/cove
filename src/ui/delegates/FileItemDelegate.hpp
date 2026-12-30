#pragma once

#include <QStyledItemDelegate>

namespace cove {

class FileItemDelegate : public QStyledItemDelegate {
    Q_OBJECT

public:
    explicit FileItemDelegate(QObject* parent = nullptr);
    ~FileItemDelegate() override;

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override;

    QSize sizeHint(const QStyleOptionViewItem& option,
                   const QModelIndex& index) const override;

private:
    void drawFileItem(QPainter* painter, const QStyleOptionViewItem& option,
                      const QModelIndex& index) const;
};

} // namespace cove
