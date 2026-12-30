#include "ui/delegates/TransferItemDelegate.hpp"

#include "core/utils/ThemeManager.hpp"
#include "ui/models/TransferQueueModel.hpp"

#include <QPainter>
#include <algorithm>

namespace cove {

TransferItemDelegate::TransferItemDelegate(QObject* parent)
    : QStyledItemDelegate(parent)
{
}

TransferItemDelegate::~TransferItemDelegate() = default;

void TransferItemDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option,
                                 const QModelIndex& index) const {
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);

    const ThemeTokens& t = ThemeManager::instance().tokens();
    painter->save();

    if (opt.state & QStyle::State_Selected) {
        painter->fillRect(opt.rect, t.selection);
    } else if (opt.state & QStyle::State_MouseOver) {
        painter->fillRect(opt.rect, t.hover);
    } else if (opt.features & QStyleOptionViewItem::Alternate) {
        painter->fillRect(opt.rect, t.surfaceAlt);
    } else {
        painter->fillRect(opt.rect, t.surface);
    }

    const int col = index.column();
    if (col == TransferQueueModel::ColumnProgress) {
        const double progress = std::clamp(index.data(TransferQueueModel::ProgressRole).toDouble(), 0.0, 100.0);
        const int status = index.data(TransferQueueModel::StatusRole).toInt();
        const QRect progressRect = opt.rect.adjusted(8, 7, -8, -7);
        drawProgressBar(painter, progressRect, progress, status, opt.palette);
    } else {
        const QRect textRect = opt.rect.adjusted(8, 0, -8, 0);
        QColor fg = t.text;
        int align = Qt::AlignVCenter | Qt::AlignLeft;

        if (col == TransferQueueModel::ColumnSize || col == TransferQueueModel::ColumnSpeed) {
            align = Qt::AlignVCenter | Qt::AlignRight;
            fg = t.textDim;
        } else if (col == TransferQueueModel::ColumnDirection) {
            fg = t.textDim;
        } else if (col == TransferQueueModel::ColumnStatus) {
            const auto st = static_cast<TransferStatus>(index.data(TransferQueueModel::StatusRole).toInt());
            if (st == TransferStatus::Completed)
                fg = t.success;
            else if (st == TransferStatus::Failed)
                fg = t.danger;
            else if (st == TransferStatus::Paused)
                fg = t.warning;
            else if (st == TransferStatus::InProgress)
                fg = t.accent;
            else
                fg = t.textDim;
        }

        painter->setFont(opt.font);
        painter->setPen(fg);
        const QString elided = painter->fontMetrics().elidedText(opt.text, Qt::ElideRight, textRect.width());
        painter->drawText(textRect, align, elided);
    }

    painter->restore();
}

QSize TransferItemDelegate::sizeHint(const QStyleOptionViewItem& option,
                                     const QModelIndex& index) const {
    QSize size = QStyledItemDelegate::sizeHint(option, index);
    size.setHeight(qMax(option.fontMetrics.height() + 10, 30));
    return size;
}

void TransferItemDelegate::drawProgressBar(QPainter* painter, const QRect& rect,
                                           double progress, int status,
                                           const QPalette&) const {
    const ThemeTokens& t = ThemeManager::instance().tokens();
    painter->setRenderHint(QPainter::Antialiasing);

    const qreal radius = std::min<qreal>(rect.height() / 2.0, 5.0);
    painter->setPen(QPen(t.border, 1));
    painter->setBrush(t.surfaceAlt);
    painter->drawRoundedRect(QRectF(rect).adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);

    if (progress > 0.0) {
        QRectF fillRect = QRectF(rect).adjusted(1.5, 1.5, -1.5, -1.5);
        const qreal maxW = std::max<qreal>(0.0, fillRect.width());
        if (maxW > 0.0) {
            const qreal minFill = std::min<qreal>(4.0, maxW);
            fillRect.setWidth(std::clamp(maxW * progress / 100.0, minFill, maxW));

            QColor barColor = t.accent;
            const auto st = static_cast<TransferStatus>(status);
            if (st == TransferStatus::Completed)
                barColor = t.success;
            else if (st == TransferStatus::Failed)
                barColor = t.danger;
            else if (st == TransferStatus::Paused)
                barColor = t.warning;

            painter->setPen(Qt::NoPen);
            painter->setBrush(barColor);
            painter->drawRoundedRect(fillRect, std::max<qreal>(2.0, radius - 1.0), std::max<qreal>(2.0, radius - 1.0));
        }
    }

    QFont f = painter->font();
    if (f.pointSizeF() > 0.0)
        f.setPointSizeF(std::max(8.0, f.pointSizeF() - 1.5));
    else if (f.pixelSize() > 0)
        f.setPixelSize(std::max(10, f.pixelSize() - 2));
    f.setWeight(QFont::DemiBold);
    painter->setFont(f);
    painter->setPen(progress > 52.0 ? t.accentText : t.text);
    painter->drawText(rect, Qt::AlignCenter, QStringLiteral("%1%").arg(progress, 0, 'f', 0));
}

} // namespace cove
