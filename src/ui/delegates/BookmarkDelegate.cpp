#include "ui/delegates/BookmarkDelegate.hpp"

#include "core/Types.hpp"
#include "core/models/Bookmark.hpp"
#include "core/utils/ThemeManager.hpp"
#include "ui/models/BookmarkModel.hpp"
#include "ui/theme/IconProvider.hpp"

#include <QPainter>

namespace cove {

namespace {
constexpr int kInsetX = 6;
constexpr int kInsetY = 2;
constexpr int kPadX = 8;
constexpr int kIconSize = 16;
constexpr int kBookmarkItemHeight = 48;
constexpr int kFolderItemHeight = 30;
} // namespace

BookmarkDelegate::BookmarkDelegate(QObject* parent)
    : QStyledItemDelegate(parent)
{
}

BookmarkDelegate::~BookmarkDelegate() = default;

void BookmarkDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option,
                             const QModelIndex& index) const {
    const bool isFolder = index.data(BookmarkModel::IsFolderRole).toBool();
    if (isFolder)
        drawFolderItem(painter, option, index);
    else
        drawBookmarkItem(painter, option, index);
}

QSize BookmarkDelegate::sizeHint(const QStyleOptionViewItem& option,
                                 const QModelIndex& index) const {
    const bool isFolder = index.data(BookmarkModel::IsFolderRole).toBool();
    QSize size = QStyledItemDelegate::sizeHint(option, index);
    size.setHeight(isFolder ? kFolderItemHeight : kBookmarkItemHeight);
    return size;
}

void BookmarkDelegate::drawBookmarkItem(QPainter* painter, const QStyleOptionViewItem& option,
                                        const QModelIndex& index) const {
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);

    const ThemeTokens& t = ThemeManager::instance().tokens();
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);

    const QRect pillRect = opt.rect.adjusted(kInsetX, kInsetY, -kInsetX, -kInsetY);
    if (opt.state & QStyle::State_Selected) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(t.selection);
        painter->drawRoundedRect(pillRect, 6, 6);
    } else if (opt.state & QStyle::State_MouseOver) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(t.hover);
        painter->drawRoundedRect(pillRect, 6, 6);
    }

    const QVariant bookmarkData = index.data(BookmarkModel::BookmarkRole);
    if (!bookmarkData.isValid()) {
        painter->restore();
        return;
    }

    const Bookmark bookmark = bookmarkData.value<Bookmark>();
    const bool isLocal = bookmark.isLocalFolder();
    const QString endpointKey = QStringLiteral("%1|%2|%3")
        .arg(static_cast<int>(bookmark.protocol()))
        .arg(bookmark.host().toLower())
        .arg(bookmark.port());
    const bool connected = !isLocal && activeEndpoints_.contains(endpointKey);

    // Leading icon or live green status dot
    const QRect iconRect(pillRect.left() + kPadX,
                         pillRect.top() + (pillRect.height() - kIconSize) / 2,
                         kIconSize, kIconSize);
    icons::themed(isLocal ? QStringLiteral("folder-outline") : QStringLiteral("server"), !connected)
        .paint(painter, iconRect, Qt::AlignCenter);
    if (connected) {
        painter->setPen(QPen(t.window, 1.5));
        painter->setBrush(t.success);
        painter->drawEllipse(QRectF(iconRect.right() - 5, iconRect.bottom() - 5, 7, 7));
    }

    // Right-aligned compact protocol badge (neutral "LOCAL" for folders on this computer)
    const QString protoText = isLocal ? tr("LOCAL") : protocolToString(bookmark.protocol()).toUpper();
    QFont badgeFont = opt.font;
    badgeFont.setWeight(QFont::Bold);
    if (opt.font.pointSizeF() > 0.0)
        badgeFont.setPointSizeF(std::max(7.5, opt.font.pointSizeF() - 2.0));
    else if (opt.font.pixelSize() > 0)
        badgeFont.setPixelSize(std::max(9, opt.font.pixelSize() - 2));
    const QFontMetrics badgeFm(badgeFont);
    const int badgeW = badgeFm.horizontalAdvance(protoText) + 10;
    const int badgeH = badgeFm.height() + 3;
    const QRect badgeRect(pillRect.right() - kPadX - badgeW,
                          pillRect.top() + 7,
                          badgeW, badgeH);

    const QColor protoColor = isLocal ? t.textDim
                                      : ThemeManager::protocolColor(bookmark.protocol(), t.dark);
    QColor badgeBg = protoColor;
    badgeBg.setAlpha(t.dark ? 44 : 26);
    painter->setPen(Qt::NoPen);
    painter->setBrush(badgeBg);
    painter->drawRoundedRect(badgeRect, 4, 4);
    painter->setFont(badgeFont);
    painter->setPen(protoColor);
    painter->drawText(badgeRect, Qt::AlignCenter, protoText);

    // Line 1: bookmark name
    QFont nameFont = opt.font;
    nameFont.setWeight(QFont::DemiBold);
    const QFontMetrics nameFm(nameFont);

    const int textLeft = iconRect.right() + 8;
    const QRect nameRect(textLeft, pillRect.top() + 5,
                         std::max(10, badgeRect.left() - textLeft - 6),
                         nameFm.height());
    const QString name = isLocal ? bookmark.displayName()
                                 : (bookmark.name().isEmpty() ? bookmark.host() : bookmark.name());
    painter->setFont(nameFont);
    painter->setPen(t.text);
    painter->drawText(nameRect, Qt::AlignVCenter | Qt::AlignLeft,
                      nameFm.elidedText(name, Qt::ElideRight, nameRect.width()));

    // Line 2: user@host, or the folder path for local bookmarks (dimmed)
    QFont detailFont = opt.font;
    if (opt.font.pointSizeF() > 0.0)
        detailFont.setPointSizeF(std::max(8.0, opt.font.pointSizeF() - 1.0));
    else if (opt.font.pixelSize() > 0)
        detailFont.setPixelSize(std::max(10, opt.font.pixelSize() - 1));
    const QFontMetrics detailFm(detailFont);

    QString detail = bookmark.host();
    if (isLocal) {
        detail = bookmark.localPathForDisplay();
    } else if (detail.isEmpty() && bookmark.protocol() == Protocol::S3) {
        detail = bookmark.s3Bucket().isEmpty() ? QStringLiteral("All S3 Buckets") : bookmark.s3Bucket();
    } else {
        if (!bookmark.username().isEmpty())
            detail.prepend(bookmark.username() + QLatin1Char('@'));
        if (bookmark.port() > 0 && bookmark.port() != defaultPort(bookmark.protocol()))
            detail += QLatin1Char(':') + QString::number(bookmark.port());
    }

    const QRect detailRect(textLeft, nameRect.bottom() + 2,
                           std::max(10, pillRect.right() - kPadX - textLeft),
                           detailFm.height());
    painter->setFont(detailFont);
    painter->setPen(t.textDim);
    painter->drawText(detailRect, Qt::AlignVCenter | Qt::AlignLeft,
                      detailFm.elidedText(detail, isLocal ? Qt::ElideMiddle : Qt::ElideRight,
                                          detailRect.width()));

    painter->restore();
}

void BookmarkDelegate::drawFolderItem(QPainter* painter, const QStyleOptionViewItem& option,
                                      const QModelIndex& index) const {
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);

    const ThemeTokens& t = ThemeManager::instance().tokens();
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);

    const QRect pillRect = opt.rect.adjusted(kInsetX, kInsetY, -kInsetX, -kInsetY);
    if (opt.state & QStyle::State_Selected) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(t.selection);
        painter->drawRoundedRect(pillRect, 6, 6);
    } else if (opt.state & QStyle::State_MouseOver) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(t.hover);
        painter->drawRoundedRect(pillRect, 6, 6);
    }

    const QRect iconRect(pillRect.left() + kPadX,
                         pillRect.top() + (pillRect.height() - kIconSize) / 2,
                         kIconSize, kIconSize);
    icons::fileType(FileType::Directory).paint(painter, iconRect, Qt::AlignCenter);

    QFont f = opt.font;
    f.setWeight(QFont::DemiBold);
    painter->setFont(f);
    painter->setPen(t.textDim);

    const QRect textRect(iconRect.right() + 8, pillRect.top(),
                         std::max(10, pillRect.right() - kPadX - (iconRect.right() + 8)),
                         pillRect.height());
    const QString elided = painter->fontMetrics().elidedText(opt.text, Qt::ElideRight, textRect.width());
    painter->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, elided);

    painter->restore();
}

void BookmarkDelegate::updateEditorGeometry(QWidget* editor, const QStyleOptionViewItem& option,
                                            const QModelIndex&) const {
    QRect editorRect = option.rect.adjusted(kInsetX + kPadX + kIconSize + 6, 4, -kInsetX - 4, -4);
    editor->setGeometry(editorRect);
}

} // namespace cove
