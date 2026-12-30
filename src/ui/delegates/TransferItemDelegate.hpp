#pragma once

#include "core/models/TransferItem.hpp"
#include <QStyledItemDelegate>

namespace cove {

class TransferItemDelegate : public QStyledItemDelegate {
    Q_OBJECT

public:
    explicit TransferItemDelegate(QObject* parent = nullptr);
    ~TransferItemDelegate() override;

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override;

    QSize sizeHint(const QStyleOptionViewItem& option,
                   const QModelIndex& index) const override;

private:
    void drawProgressBar(QPainter* painter, const QRect& rect, double progress,
                         int status, const QPalette& palette) const;
};

} // namespace cove
