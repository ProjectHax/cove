#include "ui/delegates/FileItemDelegate.hpp"

#include "core/Types.hpp"
#include "core/utils/ThemeManager.hpp"
#include "ui/theme/IconProvider.hpp"

#include <QFontDatabase>
#include <QPainter>

namespace cove {

namespace {
constexpr int kTypeRole = Qt::UserRole + 3;
constexpr int kIconSize = 16;
constexpr int kPadX = 8;
} // namespace

FileItemDelegate::FileItemDelegate(QObject* parent)
    : QStyledItemDelegate(parent)
{
}

FileItemDelegate::~FileItemDelegate() = default;

void FileItemDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option,
                             const QModelIndex& index) const {
    drawFileItem(painter, option, index);
}

QSize FileItemDelegate::sizeHint(const QStyleOptionViewItem& option,
                                 const QModelIndex& index) const {
    QSize size = QStyledItemDelegate::sizeHint(option, index);
    size.setHeight(qMax(option.fontMetrics.height() + 10, 28));
    return size;
}

void FileItemDelegate::drawFileItem(QPainter* painter, const QStyleOptionViewItem& option,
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
    if (col == 0) {
        const auto type = static_cast<FileType>(index.data(kTypeRole).toInt());
        const QIcon icon = icons::fileType(type);

        const int iconY = opt.rect.top() + (opt.rect.height() - kIconSize) / 2;
        const QRect iconRect(opt.rect.left() + kPadX, iconY, kIconSize, kIconSize);
        icon.paint(painter, iconRect, Qt::AlignCenter);

        QRect textRect = opt.rect;
        textRect.setLeft(iconRect.right() + 8);
        textRect.setRight(opt.rect.right() - kPadX);

        QFont f = opt.font;
        if (type == FileType::Symlink)
            f.setItalic(true);
        painter->setFont(f);
        painter->setPen(t.text);

        const QString elided = painter->fontMetrics().elidedText(opt.text, Qt::ElideRight, textRect.width());
        painter->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, elided);
    } else {
        QRect textRect = opt.rect.adjusted(kPadX, 0, -kPadX, 0);
        QFont f = opt.font;
        int align = Qt::AlignVCenter | Qt::AlignLeft;
        if (col == 1) {
            align = Qt::AlignVCenter | Qt::AlignRight;
        } else if (col == 2) {
            f = QFontDatabase::systemFont(QFontDatabase::FixedFont);
            if (opt.font.pointSizeF() > 0)
                f.setPointSizeF(std::max(8.0, opt.font.pointSizeF() - 0.5));
        }
        painter->setFont(f);
        painter->setPen((opt.state & QStyle::State_Selected) ? t.text : t.textDim);
        const QString elided = painter->fontMetrics().elidedText(opt.text, Qt::ElideRight, textRect.width());
        painter->drawText(textRect, align, elided);
    }

    painter->restore();
}

} // namespace cove
