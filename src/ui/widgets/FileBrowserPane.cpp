#include "ui/widgets/FileBrowserPane.hpp"

#include "core/config/Config.hpp"
#include "core/utils/SafePath.hpp"
#include "core/utils/ThemeManager.hpp"
#include "managers/TransferManager.hpp"
#include "ui/chrome/Dialogs.hpp"
#include "ui/delegates/FileItemDelegate.hpp"
#include "ui/models/FileSortFilterProxyModel.hpp"
#include "ui/models/FileSystemModel.hpp"
#include "ui/models/RemoteFileModel.hpp"
#include "ui/theme/IconProvider.hpp"
#include "ui/widgets/BreadcrumbBar.hpp"
#include "ui/widgets/FilePropertiesDialog.hpp"

#include <QAction>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEasingCurve>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPushButton>
#include <QScrollBar>
#include <QTimer>
#include <QToolButton>
#include <QTreeView>
#include <QUrl>
#include <QVariantAnimation>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <functional>

namespace cove {

namespace {

class FileBrowserTreeView : public QTreeView {
public:
    explicit FileBrowserTreeView(FileBrowserPane::Mode paneMode, QWidget* parent = nullptr)
        : QTreeView(parent)
        , paneMode_(paneMode)
    {
        dropAlphaAnim_ = new QVariantAnimation(this);
        dropAlphaAnim_->setDuration(140);
        dropAlphaAnim_->setEasingCurve(QEasingCurve::OutCubic);
        connect(dropAlphaAnim_, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
            dropAlpha_ = v.toReal();
            viewport()->update();
        });

        dashTimer_ = new QTimer(this);
        dashTimer_->setInterval(33);
        connect(dashTimer_, &QTimer::timeout, this, [this]() {
            dashOffset_ -= 0.75;
            if (dashOffset_ <= -12.0)
                dashOffset_ += 12.0;
            viewport()->update();
        });
    }

    std::function<QString()> emptyTextProvider;
    std::function<bool()> canReceiveDropProvider;
    std::function<QString()> currentDirLabelProvider;
    std::function<FileItem(const QModelIndex&)> itemForIndexProvider;

protected:
    void startDrag(Qt::DropActions /*supportedActions*/) override {
        if (!model() || !selectionModel())
            return;

        QModelIndexList selected = selectionModel()->selectedRows(0);
        if (selected.isEmpty())
            return;

        QMimeData* mime = model()->mimeData(selected);
        if (!mime)
            return;

        const QPixmap dragPix = buildDragPixmap(selected);

        auto* drag = new QDrag(this);
        drag->setMimeData(mime);
        if (!dragPix.isNull()) {
            const qreal dpr = std::max<qreal>(1.0, dragPix.devicePixelRatioF());
            drag->setPixmap(dragPix);
            drag->setHotSpot(QPoint(18, static_cast<int>(std::lround(dragPix.height() / (2.0 * dpr)))));
        }
        drag->exec(Qt::CopyAction, Qt::CopyAction);
    }

    void dragEnterEvent(QDragEnterEvent* event) override {
        if (!canAcceptDrop(event->mimeData(), event->source())) {
            event->ignore();
            return;
        }
        dragActive_ = true;
        summarizeMime(event->mimeData());
        updateHoverFolder(event->position().toPoint());
        startDropAnimation(true);
        event->setDropAction(Qt::CopyAction);
        event->accept();
    }

    void dragMoveEvent(QDragMoveEvent* event) override {
        if (!canAcceptDrop(event->mimeData(), event->source())) {
            event->ignore();
            return;
        }
        if (!dragActive_) {
            dragActive_ = true;
            summarizeMime(event->mimeData());
            startDropAnimation(true);
        }
        updateHoverFolder(event->position().toPoint());
        event->setDropAction(Qt::CopyAction);
        event->accept();
        viewport()->update();
    }

    void dragLeaveEvent(QDragLeaveEvent* event) override {
        Q_UNUSED(event)
        dragActive_ = false;
        hoverFolderIndex_ = QModelIndex();
        hoverFolderName_.clear();
        startDropAnimation(false);
    }

    void dropEvent(QDropEvent* event) override {
        if (!canAcceptDrop(event->mimeData(), event->source()) || !model()) {
            dragActive_ = false;
            hoverFolderIndex_ = QModelIndex();
            hoverFolderName_.clear();
            startDropAnimation(false);
            event->ignore();
            return;
        }

        updateHoverFolder(event->position().toPoint());
        const QModelIndex targetParent = hoverFolderIndex_;

        dragActive_ = false;
        hoverFolderIndex_ = QModelIndex();
        hoverFolderName_.clear();
        dashTimer_->stop();
        dropAlphaAnim_->stop();
        dropAlpha_ = 0.0;
        viewport()->update();

        const bool ok = model()->dropMimeData(event->mimeData(), Qt::CopyAction, -1, -1, targetParent);
        if (ok) {
            event->setDropAction(Qt::CopyAction);
            event->accept();
        } else {
            event->ignore();
        }
    }

    void paintEvent(QPaintEvent* e) override {
        QTreeView::paintEvent(e);

        const ThemeTokens& t = ThemeManager::instance().tokens();
        QPainter p(viewport());

        if (model() && model()->rowCount() == 0 && emptyTextProvider && dropAlpha_ < 0.05) {
            const QString msg = emptyTextProvider();
            if (!msg.isEmpty()) {
                p.setPen(t.textFaint);
                p.drawText(viewport()->rect().adjusted(16, 28, -16, -16),
                           Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, msg);
            }
        }

        if (dropAlpha_ > 0.01) {
            paintDropOverlay(p, t);
        }
    }

private:
    bool canAcceptDrop(const QMimeData* mime, const QObject* source) const {
        if (!mime || source == this)
            return false;
        if (canReceiveDropProvider && !canReceiveDropProvider())
            return false;
        if (paneMode_ == FileBrowserPane::Remote) {
            if (!mime->hasUrls())
                return false;
            for (const QUrl& u : mime->urls()) {
                if (u.isLocalFile())
                    return true;
            }
            return false;
        }
        return mime->hasFormat(QStringLiteral("application/x-cove-remote-files"));
    }

    void summarizeMime(const QMimeData* mime) {
        dragItemCount_ = 0;
        dragSingleName_.clear();
        if (!mime)
            return;

        if (paneMode_ == FileBrowserPane::Remote && mime->hasUrls()) {
            for (const QUrl& u : mime->urls()) {
                if (!u.isLocalFile())
                    continue;
                ++dragItemCount_;
                if (dragItemCount_ == 1)
                    dragSingleName_ = QFileInfo(u.toLocalFile()).fileName();
            }
        } else if (mime->hasFormat(QStringLiteral("application/x-cove-remote-files"))) {
            const QList<QUrl> urls = mime->urls();
            for (const QUrl& u : urls) {
                ++dragItemCount_;
                if (dragItemCount_ == 1) {
                    QString path = u.path();
                    while (path.size() > 1 && path.endsWith(QLatin1Char('/')))
                        path.chop(1);
                    dragSingleName_ = path.section(QLatin1Char('/'), -1);
                }
            }
            if (dragItemCount_ == 0)
                dragItemCount_ = 1;
        }
    }

    void updateHoverFolder(const QPoint& pos) {
        hoverFolderIndex_ = QModelIndex();
        hoverFolderName_.clear();
        if (!itemForIndexProvider)
            return;

        const QModelIndex idx = indexAt(pos);
        if (!idx.isValid())
            return;
        const QModelIndex col0 = idx.sibling(idx.row(), 0);
        const FileItem item = itemForIndexProvider(col0);
        if (item.isDirectory() && !item.name().isEmpty()) {
            hoverFolderIndex_ = col0;
            hoverFolderName_ = item.name();
        }
    }

    void startDropAnimation(bool show) {
        dropAlphaAnim_->stop();
        dropAlphaAnim_->setStartValue(dropAlpha_);
        dropAlphaAnim_->setEndValue(show ? 1.0 : 0.0);
        dropAlphaAnim_->setDuration(show ? 140 : 110);
        dropAlphaAnim_->start();

        if (show) {
            if (!dashTimer_->isActive())
                dashTimer_->start();
        } else {
            dashTimer_->stop();
        }
    }

    QPixmap buildDragPixmap(const QModelIndexList& selected) const {
        const ThemeTokens& t = ThemeManager::instance().tokens();
        const qreal dpr = std::max<qreal>(1.0, devicePixelRatioF());
        const int count = selected.size();

        QString label;
        bool singleIsDir = false;
        if (count == 1 && itemForIndexProvider) {
            const FileItem item = itemForIndexProvider(selected.constFirst());
            label = item.name();
            singleIsDir = item.isDirectory();
        }
        if (label.isEmpty()) {
            label = (count == 1) ? tr("1 item") : tr("%1 items").arg(count);
        }

        QFont textFont = font();
        textFont.setWeight(QFont::Medium);
        const QFontMetrics fm(textFont);
        const QString elided = fm.elidedText(label, Qt::ElideMiddle, 190);

        QFont badgeFont = font();
        badgeFont.setPointSizeF(std::max(8.0, font().pointSizeF() - 1.5));
        badgeFont.setWeight(QFont::DemiBold);
        const QFontMetrics bfm(badgeFont);
        const QString countText = count > 1 ? QString::number(count) : QString();
        const int badgeW = count > 1 ? std::max(20, bfm.horizontalAdvance(countText) + 12) : 0;

        constexpr int kPadX = 10;
        constexpr int kIconSize = 15;
        constexpr int kGap = 7;
        constexpr int kHeight = 32;
        const int textW = fm.horizontalAdvance(elided);
        const int logicalW = kPadX + kIconSize + kGap + textW + (badgeW > 0 ? (kGap + badgeW) : 0) + kPadX;

        QImage img(static_cast<int>(std::ceil((logicalW + 4) * dpr)),
                   static_cast<int>(std::ceil((kHeight + 4) * dpr)),
                   QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        img.setDevicePixelRatio(dpr);

        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);

        const QRectF pillRect(2.0, 2.0, logicalW, kHeight);
        QColor bg = t.surface;
        bg.setAlpha(242);
        p.setBrush(bg);
        p.setPen(QPen(t.accent, 1.5));
        p.drawRoundedRect(pillRect, 8.0, 8.0);

        const QString iconName = (paneMode_ == FileBrowserPane::Local)
            ? QStringLiteral("upload")
            : QStringLiteral("download");
        const QIcon transferIcon = icons::tinted(iconName, t.accent);
        const QRect iconRect(2 + kPadX, 2 + (kHeight - kIconSize) / 2, kIconSize, kIconSize);
        transferIcon.paint(&p, iconRect);

        Q_UNUSED(singleIsDir)
        p.setFont(textFont);
        p.setPen(t.text);
        const QRect textRect(iconRect.right() + 1 + kGap, 2, textW + 2, kHeight);
        p.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, elided);

        if (badgeW > 0) {
            const int badgeH = 18;
            const QRectF badgeRect(textRect.right() + kGap, 2 + (kHeight - badgeH) / 2.0, badgeW, badgeH);
            p.setPen(Qt::NoPen);
            p.setBrush(t.accent);
            p.drawRoundedRect(badgeRect, badgeH / 2.0, badgeH / 2.0);
            p.setFont(badgeFont);
            p.setPen(t.accentText);
            p.drawText(badgeRect, Qt::AlignCenter, countText);
        }

        p.end();
        QPixmap pm = QPixmap::fromImage(img);
        pm.setDevicePixelRatio(dpr);
        return pm;
    }

    void paintDropOverlay(QPainter& p, const ThemeTokens& t) const {
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setOpacity(dropAlpha_);

        const QRect vp = viewport()->rect();

        // Subtle tinted wash across the drop target pane
        QColor wash = t.accent;
        wash.setAlpha(t.dark ? 20 : 14);
        p.fillRect(vp, wash);

        // Highlight specific hovered target folder row if cursor is over one
        if (hoverFolderIndex_.isValid()) {
            const QRect r = visualRect(hoverFolderIndex_);
            if (r.isValid()) {
                QRectF rowRect(8.0, r.top() + 1.0, vp.width() - 16.0, r.height() - 2.0);
                QColor rowFill = t.accent;
                rowFill.setAlpha(t.dark ? 52 : 36);
                p.setBrush(rowFill);
                p.setPen(QPen(t.accent, 1.5));
                p.drawRoundedRect(rowRect, 6.0, 6.0);
            }
        }

        // Animated dashed accent border inset inside the pane
        QPen dashPen(t.accent, 2.0);
        dashPen.setDashPattern({6.0, 6.0});
        dashPen.setDashOffset(dashOffset_);
        p.setPen(dashPen);
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(vp).adjusted(5.0, 5.0, -5.0, -5.0), 8.0, 8.0);

        // Floating transfer pill card
        const bool isUpload = (paneMode_ == FileBrowserPane::Remote);
        QString title;
        if (dragItemCount_ == 1 && !dragSingleName_.isEmpty()) {
            title = isUpload
                ? tr("Upload %1").arg(dragSingleName_)
                : tr("Download %1").arg(dragSingleName_);
        } else {
            const int n = std::max(1, dragItemCount_);
            title = isUpload
                ? tr("Upload %n item(s)", nullptr, n)
                : tr("Download %n item(s)", nullptr, n);
        }

        const QString targetName = !hoverFolderName_.isEmpty()
            ? hoverFolderName_
            : (currentDirLabelProvider ? currentDirLabelProvider() : QStringLiteral("/"));
        const QString subtitle = tr("Drop into %1").arg(targetName);

        QFont titleFont = font();
        titleFont.setWeight(QFont::DemiBold);
        QFont subFont = font();
        subFont.setPointSizeF(std::max(8.5, font().pointSizeF() - 1.0));

        const QFontMetrics tfm(titleFont);
        const QFontMetrics sfm(subFont);
        const int maxTextW = std::max(120, vp.width() - 110);
        const QString elidedTitle = tfm.elidedText(title, Qt::ElideMiddle, maxTextW);
        const QString elidedSub = sfm.elidedText(subtitle, Qt::ElideMiddle, maxTextW);

        const int textColW = std::max(tfm.horizontalAdvance(elidedTitle), sfm.horizontalAdvance(elidedSub));
        constexpr int kBadgeCircle = 34;
        constexpr int kCardPadX = 14;
        constexpr int kCardPadY = 10;
        constexpr int kCardGap = 11;
        const int cardW = std::min(vp.width() - 28, kCardPadX + kBadgeCircle + kCardGap + textColW + kCardPadX);
        const int cardH = std::max(kBadgeCircle, tfm.height() + sfm.height() + 2) + kCardPadY * 2;

        const bool isEmptyList = (!model() || model()->rowCount() == 0);
        const int cardX = (vp.width() - cardW) / 2;
        const int cardY = isEmptyList
            ? std::max(16, (vp.height() - cardH) / 2)
            : std::max(16, vp.height() - cardH - 18);
        const QRectF cardRect(cardX, cardY, cardW, cardH);

        QColor cardBg = t.surface;
        cardBg.setAlpha(242);
        p.setBrush(cardBg);
        p.setPen(QPen(t.accent, 1.5));
        p.drawRoundedRect(cardRect, 10.0, 10.0);

        const QRectF circleRect(cardRect.left() + kCardPadX,
                                cardRect.top() + (cardRect.height() - kBadgeCircle) / 2.0,
                                kBadgeCircle, kBadgeCircle);
        QColor circleBg = t.accent;
        circleBg.setAlpha(t.dark ? 44 : 30);
        p.setPen(Qt::NoPen);
        p.setBrush(circleBg);
        p.drawEllipse(circleRect);

        const QIcon arrowIcon = icons::tinted(
            isUpload ? QStringLiteral("upload") : QStringLiteral("download"), t.accent);
        arrowIcon.paint(&p, circleRect.adjusted(8, 8, -8, -8).toRect());

        const qreal textLeft = circleRect.right() + kCardGap;
        const qreal textAvailW = cardRect.right() - kCardPadX - textLeft;
        const qreal totalTextH = tfm.height() + sfm.height() + 2;
        const qreal textTop = cardRect.top() + (cardRect.height() - totalTextH) / 2.0;

        p.setFont(titleFont);
        p.setPen(t.text);
        p.drawText(QRectF(textLeft, textTop, textAvailW, tfm.height()),
                   Qt::AlignLeft | Qt::AlignVCenter, elidedTitle);

        p.setFont(subFont);
        p.setPen(t.textDim);
        p.drawText(QRectF(textLeft, textTop + tfm.height() + 2, textAvailW, sfm.height()),
                   Qt::AlignLeft | Qt::AlignVCenter, elidedSub);

        p.restore();
    }

    FileBrowserPane::Mode paneMode_;
    QVariantAnimation* dropAlphaAnim_ = nullptr;
    QTimer* dashTimer_ = nullptr;
    qreal dropAlpha_ = 0.0;
    qreal dashOffset_ = 0.0;
    bool dragActive_ = false;
    int dragItemCount_ = 0;
    QString dragSingleName_;
    QModelIndex hoverFolderIndex_;
    QString hoverFolderName_;
};

QToolButton* makeIconButton(const QIcon& icon, const QString& tooltip, QWidget* parent) {
    auto* btn = new QToolButton(parent);
    btn->setObjectName(QStringLiteral("iconBtn"));
    btn->setIcon(icon);
    btn->setIconSize(QSize(15, 15));
    btn->setToolTip(tooltip);
    btn->setFocusPolicy(Qt::NoFocus);
    btn->setCursor(Qt::PointingHandCursor);
    return btn;
}

QString remoteParentPath(const QString& path) {
    QString p = path;
    while (p.size() > 1 && p.endsWith(QLatin1Char('/')))
        p.chop(1);
    const int slash = p.lastIndexOf(QLatin1Char('/'));
    if (slash <= 0)
        return QStringLiteral("/");
    return p.left(slash);
}

} // namespace

QString FileBrowserPane::safeLocalJoin(const QString& localDestDir, const QString& entryName) {
    return cove::safeLocalJoin(localDestDir, entryName);
}

FileBrowserPane::FileBrowserPane(Mode mode, QWidget* parent)
    : QWidget(parent)
    , mode_(mode)
{
    setObjectName(QStringLiteral("paneCard"));
    setAttribute(Qt::WA_StyledBackground, true);

    setupUi();
    setupConnections();

    if (mode_ == Local) {
        setCurrentPath(QDir::homePath());
    }
    updateBadgeStyle();
    updateHistoryButtons();
    updateFooter();
}

FileBrowserPane::~FileBrowserPane() = default;

void FileBrowserPane::setupUi() {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(1, 1, 1, 1);
    layout->setSpacing(0);

    // Row 1: Identity header + navigation controls
    auto* header = new QWidget(this);
    header->setObjectName(QStringLiteral("paneHeader"));
    header->setAttribute(Qt::WA_StyledBackground, true);
    header->setFixedHeight(38);
    auto* hl = new QHBoxLayout(header);
    hl->setContentsMargins(10, 4, 8, 4);
    hl->setSpacing(6);

    badgeLabel_ = new QLabel(mode_ == Local ? tr("LOCAL") : tr("REMOTE"), header);
    badgeLabel_->setAlignment(Qt::AlignCenter);

    titleLabel_ = new QLabel(mode_ == Local ? tr("This Computer") : tr("Not Connected"), header);
    titleLabel_->setObjectName(QStringLiteral("paneTitle"));
    titleLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

    hl->addWidget(badgeLabel_);
    hl->addWidget(titleLabel_, 1);

    backBtn_ = makeIconButton(icons::themed(QStringLiteral("arrow-left")), tr("Back (Alt+Left)"), header);
    forwardBtn_ = makeIconButton(icons::themed(QStringLiteral("arrow-right")), tr("Forward (Alt+Right)"), header);
    upBtn_ = makeIconButton(icons::themed(QStringLiteral("arrow-up")), tr("Parent folder (Alt+Up)"), header);
    homeBtn_ = makeIconButton(icons::themed(QStringLiteral("home")), tr("Home directory"), header);
    refreshBtn_ = makeIconButton(icons::themed(QStringLiteral("refresh")), tr("Refresh (F5)"), header);
    newFolderBtn_ = makeIconButton(icons::themed(QStringLiteral("folder-new")), tr("New folder (Ctrl+Shift+N)"), header);

    hl->addWidget(backBtn_);
    hl->addWidget(forwardBtn_);
    hl->addWidget(upBtn_);
    hl->addWidget(homeBtn_);
    hl->addWidget(refreshBtn_);
    hl->addWidget(newFolderBtn_);

    if (mode_ == Local) {
        bookmarkBtn_ = makeIconButton(icons::themed(QStringLiteral("bookmark")),
                                      tr("Bookmark this folder (Ctrl+Shift+D)"), header);
        hl->addWidget(bookmarkBtn_);
    }

    if (mode_ == Remote) {
        disconnectBtn_ = makeIconButton(icons::themed(QStringLiteral("disconnect"), true), tr("Disconnect session"), header);
        hl->addWidget(disconnectBtn_);
    }

    layout->addWidget(header);

    // Row 2: Breadcrumb path bar + inline filter
    auto* subHeader = new QWidget(this);
    subHeader->setObjectName(QStringLiteral("paneSubHeader"));
    subHeader->setAttribute(Qt::WA_StyledBackground, true);
    subHeader->setFixedHeight(34);
    auto* sl = new QHBoxLayout(subHeader);
    sl->setContentsMargins(8, 3, 8, 3);
    sl->setSpacing(6);

    breadcrumbBar_ = new BreadcrumbBar(mode_ == Local, subHeader);
    breadcrumbBar_->setPlaceholderText(mode_ == Local ? tr("Local path") : tr("Remote path"));

    filterEdit_ = new QLineEdit(subHeader);
    filterEdit_->setObjectName(QStringLiteral("filterEdit"));
    filterEdit_->setPlaceholderText(tr("Filter…"));
    filterEdit_->setClearButtonEnabled(true);
    filterEdit_->setMaximumWidth(170);
    filterEdit_->setMinimumWidth(110);

    sl->addWidget(breadcrumbBar_, 1);
    sl->addWidget(filterEdit_);
    layout->addWidget(subHeader);

    // Main file list
    auto* browserTree = new FileBrowserTreeView(mode_, this);
    browserTree->emptyTextProvider = [this]() {
        const QString f = filterEdit_->text().trimmed();
        return f.isEmpty() ? tr("This folder is empty") : tr("No items match \"%1\"").arg(f);
    };
    browserTree->canReceiveDropProvider = [this]() {
        if (mode_ == Local)
            return true;
        return handler_ && handler_->isConnected();
    };
    browserTree->currentDirLabelProvider = [this]() {
        QString cur = currentPath();
        while (cur.size() > 1 && cur.endsWith(QLatin1Char('/')))
            cur.chop(1);
        const QString base = cur.section(QLatin1Char('/'), -1);
        return base.isEmpty() ? cur : base;
    };
    browserTree->itemForIndexProvider = [this](const QModelIndex& proxyIdx) {
        return fileItemForProxyIndex(proxyIdx);
    };
    treeView_ = browserTree;
    treeView_->setObjectName(QStringLiteral("paneTree"));
    treeView_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    treeView_->setSelectionBehavior(QAbstractItemView::SelectRows);
    treeView_->setDragEnabled(true);
    treeView_->setAcceptDrops(true);
    treeView_->setDropIndicatorShown(false);
    treeView_->setDragDropMode(QAbstractItemView::DragDrop);
    treeView_->setDefaultDropAction(Qt::CopyAction);
    treeView_->setContextMenuPolicy(Qt::CustomContextMenu);
    treeView_->setRootIsDecorated(false);
    treeView_->setUniformRowHeights(true);
    treeView_->setAlternatingRowColors(true);
    treeView_->setSortingEnabled(true);
    treeView_->setMouseTracking(true);
    treeView_->setItemDelegate(new FileItemDelegate(this));

    proxyModel_ = new FileSortFilterProxyModel(this);
    if (mode_ == Local) {
        localModel_ = new FileSystemModel(this);
        proxyModel_->setSourceModel(localModel_);
    } else {
        remoteModel_ = new RemoteFileModel(this);
        proxyModel_->setSourceModel(remoteModel_);
    }
    treeView_->setModel(proxyModel_);
    treeView_->sortByColumn(0, Qt::AscendingOrder);

    auto* hdr = treeView_->header();
    hdr->setStretchLastSection(true);
    hdr->setSectionResizeMode(QHeaderView::Interactive);
    hdr->setHighlightSections(false);
    hdr->setMinimumSectionSize(56);
    hdr->resizeSection(0, 168);  // Name
    hdr->resizeSection(1, 66);   // Size
    hdr->resizeSection(2, 96);   // Permissions

    treeView_->viewport()->installEventFilter(this);
    layout->addWidget(treeView_, 1);

    // Non-blocking remote pagination banner
    loadMoreBanner_ = new QWidget(this);
    loadMoreBanner_->setObjectName(QStringLiteral("loadMoreBanner"));
    loadMoreBanner_->setAttribute(Qt::WA_StyledBackground, true);
    auto* lml = new QHBoxLayout(loadMoreBanner_);
    lml->setContentsMargins(10, 4, 10, 4);
    lml->setSpacing(8);
    loadMoreLabel_ = new QLabel(loadMoreBanner_);
    loadMoreLabel_->setObjectName(QStringLiteral("dimLabel"));
    auto* loadMoreBtn = new QPushButton(tr("Load More"), loadMoreBanner_);
    loadMoreBtn->setCursor(Qt::PointingHandCursor);
    connect(loadMoreBtn, &QPushButton::clicked, this, &FileBrowserPane::onLoadMoreClicked);
    lml->addWidget(loadMoreLabel_, 1);
    lml->addWidget(loadMoreBtn);
    loadMoreBanner_->hide();
    layout->addWidget(loadMoreBanner_);

    // Row 3: Contextual footer
    auto* footer = new QWidget(this);
    footer->setObjectName(QStringLiteral("paneFooter"));
    footer->setAttribute(Qt::WA_StyledBackground, true);
    footer->setFixedHeight(32);
    auto* fl = new QHBoxLayout(footer);
    fl->setContentsMargins(10, 3, 8, 3);
    fl->setSpacing(6);

    footerInfo_ = new QLabel(footer);
    footerInfo_->setObjectName(QStringLiteral("dimLabel"));

    propsBtn_ = new QPushButton(tr("Properties"), footer);
    propsBtn_->setObjectName(QStringLiteral("ghost"));
    propsBtn_->setFocusPolicy(Qt::NoFocus);
    propsBtn_->setCursor(Qt::PointingHandCursor);
    propsBtn_->setEnabled(false);

    transferBtn_ = new QPushButton(
        mode_ == Local ? icons::themed(QStringLiteral("upload")) : icons::themed(QStringLiteral("download")),
        mode_ == Local ? tr("Upload") : tr("Download"),
        footer);
    transferBtn_->setObjectName(QStringLiteral("ghost"));
    transferBtn_->setIconSize(QSize(13, 13));
    transferBtn_->setFocusPolicy(Qt::NoFocus);
    transferBtn_->setCursor(Qt::PointingHandCursor);
    transferBtn_->setEnabled(false);

    fl->addWidget(footerInfo_, 1);
    fl->addWidget(propsBtn_);
    fl->addWidget(transferBtn_);
    layout->addWidget(footer);
}

void FileBrowserPane::setupConnections() {
    connect(backBtn_, &QToolButton::clicked, this, &FileBrowserPane::onGoBack);
    connect(forwardBtn_, &QToolButton::clicked, this, &FileBrowserPane::onGoForward);
    connect(upBtn_, &QToolButton::clicked, this, &FileBrowserPane::onGoUp);
    connect(homeBtn_, &QToolButton::clicked, this, &FileBrowserPane::onGoHome);
    connect(refreshBtn_, &QToolButton::clicked, this, &FileBrowserPane::onRefresh);
    connect(newFolderBtn_, &QToolButton::clicked, this, &FileBrowserPane::onNewFolder);
    if (disconnectBtn_) {
        connect(disconnectBtn_, &QToolButton::clicked, this, &FileBrowserPane::disconnectRequested);
    }
    if (bookmarkBtn_) {
        connect(bookmarkBtn_, &QToolButton::clicked, this, [this]() {
            Q_EMIT bookmarkFolderRequested(currentPath());
        });
    }

    connect(breadcrumbBar_, &BreadcrumbBar::pathActivated, this, [this](const QString& path) {
        navigateTo(path);
    });
    connect(filterEdit_, &QLineEdit::textChanged, this, [this](const QString& text) {
        proxyModel_->setFilterText(text);
        updateFooter();
        treeView_->viewport()->update();
    });

    connect(propsBtn_, &QPushButton::clicked, this, &FileBrowserPane::onProperties);
    connect(transferBtn_, &QPushButton::clicked, this, &FileBrowserPane::onPrimaryTransferClicked);

    connect(treeView_, &QTreeView::activated, this, &FileBrowserPane::onItemActivated);
    connect(treeView_->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &FileBrowserPane::onSelectionChanged);

    connect(proxyModel_, &QAbstractItemModel::modelReset, this, [this]() {
        if (pendingScrollToTop_) {
            scrollToTop();
        }
        updateFooter();
        updateLoadMoreBanner();
        treeView_->viewport()->update();
    });
    connect(proxyModel_, &QAbstractItemModel::rowsInserted, this, [this]() {
        updateFooter();
        updateLoadMoreBanner();
    });
    connect(proxyModel_, &QAbstractItemModel::rowsRemoved, this, [this]() {
        updateFooter();
        updateLoadMoreBanner();
    });

    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this](bool) {
        updateBadgeStyle();
        treeView_->viewport()->update();
    });

    connect(treeView_, &QTreeView::customContextMenuRequested, this, [this](const QPoint& pos) {
        QMenu menu(this);

        const QList<FileItem> selected = selectedItems();
        const bool hasSelection = !selected.isEmpty();

        menu.addAction(icons::themed(QStringLiteral("refresh")), tr("Refresh"), this, &FileBrowserPane::onRefresh);
        menu.addSeparator();

        QAction* openAction = menu.addAction(tr("Open"));
        bool canOpen = hasSelection;
        if (mode_ == Remote && canOpen) {
            canOpen = std::all_of(selected.begin(), selected.end(),
                                  [](const FileItem& item) { return item.isDirectory(); });
        }
        openAction->setEnabled(canOpen);
        connect(openAction, &QAction::triggered, this, [this]() {
            onItemActivated(treeView_->currentIndex());
        });

        if (mode_ == Local && remoteConnected_ && hasSelection) {
            menu.addSeparator();
            menu.addAction(icons::themed(QStringLiteral("upload")), tr("Upload to Active Server"),
                           this, &FileBrowserPane::onPrimaryTransferClicked);
        }

        if (mode_ == Remote && handler_) {
            menu.addSeparator();

            QAction* downloadQuick = menu.addAction(icons::themed(QStringLiteral("download")),
                                                    tr("Download to Local Pane"));
            downloadQuick->setEnabled(hasSelection);
            connect(downloadQuick, &QAction::triggered, this, &FileBrowserPane::onPrimaryTransferClicked);

            QAction* downloadToAction = menu.addAction(tr("Download to…"));
            downloadToAction->setEnabled(hasSelection);
            connect(downloadToAction, &QAction::triggered, this, [this, selected]() {
                const QString destDir = QFileDialog::getExistingDirectory(
                    this, tr("Select Download Location"), QDir::homePath(),
                    QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
                if (!destDir.isEmpty())
                    downloadItemsTo(selected, destDir);
            });

            QAction* downloadDirAction = menu.addAction(tr("Download Current Directory…"));
            connect(downloadDirAction, &QAction::triggered, this, [this]() {
                const QString destDir = QFileDialog::getExistingDirectory(
                    this, tr("Select Download Location"), QDir::homePath(),
                    QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
                if (!destDir.isEmpty())
                    downloadCurrentDirectory(destDir);
            });
        }

        if (mode_ == Local) {
            // Bookmark the single selected folder, or else the folder being browsed.
            QString bookmarkPath = currentPath();
            QString bookmarkLabel = tr("Bookmark This Folder");
            if (selected.size() == 1 && selected.first().isDirectory()) {
                bookmarkPath = selected.first().path();
                QString name = selected.first().name();
                name.replace(QLatin1Char('&'), QLatin1String("&&"));
                bookmarkLabel = tr("Bookmark \"%1\"").arg(name);
            }
            menu.addSeparator();
            QAction* bookmarkAction = menu.addAction(icons::themed(QStringLiteral("bookmark")), bookmarkLabel);
            bookmarkAction->setEnabled(!bookmarkPath.isEmpty());
            connect(bookmarkAction, &QAction::triggered, this, [this, bookmarkPath]() {
                Q_EMIT bookmarkFolderRequested(bookmarkPath);
            });
        }

        menu.addSeparator();
        menu.addAction(icons::themed(QStringLiteral("folder-new")), tr("New Folder…"),
                       this, &FileBrowserPane::onNewFolder);

        QAction* renameAction = menu.addAction(tr("Rename…"));
        renameAction->setEnabled(hasSelection);
        connect(renameAction, &QAction::triggered, this, &FileBrowserPane::onRename);

        QAction* deleteAction = menu.addAction(icons::themed(QStringLiteral("trash")), tr("Delete"));
        deleteAction->setEnabled(hasSelection);
        connect(deleteAction, &QAction::triggered, this, &FileBrowserPane::onDelete);

        menu.addSeparator();
        QAction* propertiesAction = menu.addAction(tr("Properties…"));
        propertiesAction->setEnabled(hasSelection);
        connect(propertiesAction, &QAction::triggered, this, &FileBrowserPane::onProperties);

        menu.exec(treeView_->viewport()->mapToGlobal(pos));
    });

    if (localModel_) {
        connect(localModel_, &FileSystemModel::downloadRequested,
                this, &FileBrowserPane::downloadRequested);
        connect(localModel_, &FileSystemModel::downloadItemsRequested,
                this, [this](const std::vector<FileItem>& items, const QString& localDir) {
                    QList<FileItem> list;
                    list.reserve(static_cast<qsizetype>(items.size()));
                    for (const auto& item : items) {
                        list.append(item);
                    }
                    Q_EMIT downloadItemsRequested(list, localDir);
                });
    }
    if (remoteModel_) {
        connect(remoteModel_, &RemoteFileModel::uploadRequested,
                this, &FileBrowserPane::uploadRequested);
        connect(remoteModel_, &RemoteFileModel::errorOccurred,
                this, [this](const QString& err) {
                    Q_EMIT statusMessage(tr("Remote error: %1").arg(err));
                });
        connect(remoteModel_, &RemoteFileModel::loadingFinished,
                this, [this]() {
                    updateLoadMoreBanner();
                    updateFooter();
                });
    }
}

void FileBrowserPane::setConnectionInfo(const Connection& connection) {
    connectionProtocol_ = connection.protocol();
    hasConnectionInfo_ = true;
    const QString proto = protocolToString(connection.protocol()).toUpper();
    badgeLabel_->setText(proto);
    titleLabel_->setText(connection.displayName());
    const QString endpoint = connection.endpointDisplayName();
    const QString tooltip = (!connection.label().isEmpty() && !endpoint.isEmpty() && endpoint != connection.label())
        ? QStringLiteral("%1 · %2 — %3").arg(proto, connection.label(), endpoint)
        : QStringLiteral("%1 — %2").arg(proto, connection.displayName());
    titleLabel_->setToolTip(tooltip);
    updateBadgeStyle();
}

void FileBrowserPane::setRemoteConnected(bool connected) {
    remoteConnected_ = connected;
    updateFooter();
}

void FileBrowserPane::updateBadgeStyle() {
    const ThemeTokens& t = ThemeManager::instance().tokens();
    QColor fg = t.textDim;
    QColor bg = t.hover;
    if (mode_ == Remote && hasConnectionInfo_) {
        fg = ThemeManager::protocolColor(connectionProtocol_, t.dark);
        bg = fg;
        bg.setAlpha(t.dark ? 45 : 26);
    }
    badgeLabel_->setStyleSheet(QStringLiteral(
        "QLabel { color: %1; background: rgba(%2,%3,%4,%5); border-radius: 4px; "
        "padding: 2px 7px; font-weight: 700; font-size: 10px; }")
        .arg(fg.name())
        .arg(bg.red()).arg(bg.green()).arg(bg.blue()).arg(bg.alphaF(), 0, 'f', 3));
}

void FileBrowserPane::setCurrentPath(const QString& path) {
    navigateTo(path);
}

QString FileBrowserPane::currentPath() const {
    if (mode_ == Local && localModel_)
        return localModel_->rootPath();
    if (mode_ == Remote && remoteModel_)
        return remoteModel_->currentPath();
    return {};
}

void FileBrowserPane::setShowHidden(bool show) {
    showHidden_ = show;
    if (mode_ == Local && localModel_)
        localModel_->setShowHidden(show);
    else if (mode_ == Remote && remoteModel_)
        remoteModel_->setShowHidden(show);
}

void FileBrowserPane::setHandler(ProtocolHandlerPtr handler) {
    pendingScrollToTop_ = true;
    treeView_->clearSelection();
    treeView_->setCurrentIndex(QModelIndex());

    handler_ = std::move(handler);
    if (mode_ == Remote && remoteModel_)
        remoteModel_->setHandler(handler_);

    backHistory_.clear();
    forwardHistory_.clear();
    filterEdit_->clear();
    updateHistoryButtons();

    if (handler_ && handler_->isConnected()) {
        breadcrumbBar_->setPath(handler_->currentPath());
    } else {
        breadcrumbBar_->setPath({});
    }
    scrollToTop();
    QTimer::singleShot(0, this, [this]() {
        if (pendingScrollToTop_) {
            pendingScrollToTop_ = false;
            scrollToTop();
        }
    });
    updateLoadMoreBanner();
    updateFooter();
}

void FileBrowserPane::focusPathBar() {
    breadcrumbBar_->startEditing();
}

void FileBrowserPane::focusFilter() {
    filterEdit_->setFocus();
    filterEdit_->selectAll();
}

void FileBrowserPane::refresh() {
    if (mode_ == Local && localModel_)
        localModel_->refresh();
    else if (mode_ == Remote && remoteModel_)
        remoteModel_->refresh();
    updateLoadMoreBanner();
    updateFooter();
}

void FileBrowserPane::scrollToTop() {
    if (!treeView_)
        return;
    if (proxyModel_ && proxyModel_->rowCount() > 0) {
        treeView_->scrollTo(proxyModel_->index(0, 0), QAbstractItemView::PositionAtTop);
    }
    if (QScrollBar* vbar = treeView_->verticalScrollBar())
        vbar->setValue(0);
    if (QScrollBar* hbar = treeView_->horizontalScrollBar())
        hbar->setValue(0);
    treeView_->scrollToTop();
}

void FileBrowserPane::navigateTo(const QString& path, bool recordHistory) {
    if (path.isEmpty())
        return;

    QString targetPath = path;
    if (mode_ == Local) {
        QDir dir(targetPath);
        if (!dir.exists()) {
            Dialogs::warning(this, tr("Folder Not Found"),
                             tr("The directory \"%1\" does not exist.").arg(targetPath));
            breadcrumbBar_->setPath(currentPath());
            return;
        }
        targetPath = dir.absolutePath();
    }

    const QString previousPath = currentPath();
    if (recordHistory) {
        if (!previousPath.isEmpty() && previousPath != targetPath) {
            backHistory_.append(previousPath);
            forwardHistory_.clear();
        }
    }

    pendingScrollToTop_ = true;
    treeView_->clearSelection();
    treeView_->setCurrentIndex(QModelIndex());

    if (mode_ == Local) {
        if (localModel_)
            localModel_->setRootPath(targetPath);
    } else {
        if (remoteModel_ && handler_)
            remoteModel_->setCurrentPath(targetPath);
    }

    filterEdit_->clear();
    breadcrumbBar_->setPath(targetPath);
    scrollToTop();
    QTimer::singleShot(0, this, [this]() {
        if (pendingScrollToTop_) {
            pendingScrollToTop_ = false;
            scrollToTop();
        }
    });
    updateHistoryButtons();
    updateLoadMoreBanner();
    updateFooter();
    Q_EMIT pathChanged(targetPath);
}

void FileBrowserPane::updateHistoryButtons() {
    backBtn_->setEnabled(!backHistory_.isEmpty());
    forwardBtn_->setEnabled(!forwardHistory_.isEmpty());
}

void FileBrowserPane::updateLoadMoreBanner() {
    const bool show = (mode_ == Remote && remoteModel_ && remoteModel_->hasMore());
    if (show) {
        loadMoreLabel_->setText(tr("%1 items loaded from server").arg(remoteModel_->rowCount()));
    }
    loadMoreBanner_->setVisible(show);
}

void FileBrowserPane::updateFooter() {
    const QList<FileItem> sel = selectedItems();
    const int visibleRows = proxyModel_->rowCount();

    if (!sel.isEmpty()) {
        FileSize totalBytes = 0;
        int files = 0;
        for (const FileItem& item : sel) {
            if (item.isFile()) {
                totalBytes += item.size();
                ++files;
            }
        }
        if (files > 0) {
            FileItem ref;
            ref.setType(FileType::File);
            ref.setSize(totalBytes);
            footerInfo_->setText(tr("%1 selected · %2").arg(sel.size()).arg(ref.sizeString()));
        } else {
            footerInfo_->setText(tr("%1 selected").arg(sel.size()));
        }
    } else if (!filterEdit_->text().trimmed().isEmpty()) {
        footerInfo_->setText(tr("%1 matching items").arg(visibleRows));
    } else {
        footerInfo_->setText(tr("%1 items").arg(visibleRows));
    }

    const bool hasSel = !sel.isEmpty();
    propsBtn_->setEnabled(hasSel);
    if (mode_ == Local) {
        transferBtn_->setEnabled(hasSel && remoteConnected_);
    } else {
        transferBtn_->setEnabled(hasSel && handler_ && handler_->isConnected());
    }
}

FileItem FileBrowserPane::fileItemForProxyIndex(const QModelIndex& proxyIndex) const {
    if (!proxyIndex.isValid())
        return {};
    const QModelIndex src = proxyModel_->mapToSource(proxyIndex);
    if (mode_ == Local && localModel_)
        return localModel_->fileItem(src);
    if (mode_ == Remote && remoteModel_)
        return remoteModel_->fileItem(src);
    return {};
}

void FileBrowserPane::onItemActivated(const QModelIndex& proxyIndex) {
    const FileItem item = fileItemForProxyIndex(proxyIndex);
    if (item.name().isEmpty())
        return;

    if (item.isDirectory()) {
        navigateTo(item.path());
    } else if (mode_ == Remote && item.isSymlink() && handler_) {
        auto st = handler_->stat(item.path());
        if (st.isOk() && st.value().isDirectory()) {
            navigateTo(item.path());
        } else {
            Q_EMIT fileActivated(item);
        }
    } else {
        if (mode_ == Local)
            QDesktopServices::openUrl(QUrl::fromLocalFile(item.path()));
        Q_EMIT fileActivated(item);
    }
}

void FileBrowserPane::onSelectionChanged() {
    updateFooter();
    Q_EMIT selectionChanged(selectedItems());
}

void FileBrowserPane::onGoBack() {
    if (backHistory_.isEmpty())
        return;
    const QString current = currentPath();
    if (!current.isEmpty())
        forwardHistory_.append(current);
    navigateTo(backHistory_.takeLast(), false);
}

void FileBrowserPane::onGoForward() {
    if (forwardHistory_.isEmpty())
        return;
    const QString current = currentPath();
    if (!current.isEmpty())
        backHistory_.append(current);
    navigateTo(forwardHistory_.takeLast(), false);
}

void FileBrowserPane::onGoUp() {
    const QString path = currentPath();
    if (path.isEmpty())
        return;

    if (mode_ == Local) {
        QDir dir(path);
        if (dir.cdUp())
            navigateTo(dir.absolutePath());
    } else {
        const QString parent = remoteParentPath(path);
        if (parent != path)
            navigateTo(parent);
    }
}

void FileBrowserPane::onGoHome() {
    if (mode_ == Local) {
        navigateTo(QDir::homePath());
    } else if (handler_) {
        navigateTo(handler_->homePath());
    }
}

void FileBrowserPane::onRefresh() {
    refresh();
}

void FileBrowserPane::onNewFolder() {
    bool ok = false;
    const QString name = Dialogs::getText(this, tr("New Folder"), tr("Folder name:"), {}, &ok).trimmed();
    if (!ok || name.isEmpty())
        return;

    if (!isValidEntryName(name)) {
        Dialogs::warning(this, tr("Invalid Name"),
                         tr("Folder name cannot be \".\", \"..\", or contain path separators."));
        return;
    }

    QString path = currentPath();
    if (!path.endsWith(QLatin1Char('/')))
        path += QLatin1Char('/');
    path += name;

    if (mode_ == Local) {
        QDir dir;
        if (!dir.mkpath(path)) {
            Dialogs::warning(this, tr("Error"), tr("Failed to create folder \"%1\".").arg(name));
        }
    } else if (handler_) {
        auto result = handler_->createDirectory(path);
        if (!result) {
            Dialogs::warning(this, tr("Error"), result.error().message);
        }
    }

    refresh();
}

void FileBrowserPane::onDelete() {
    const QList<FileItem> items = selectedItems();
    if (items.isEmpty())
        return;

    if (Config::instance().confirmDelete()) {
        const QString message = items.size() == 1
            ? tr("Delete \"%1\"? This cannot be undone.").arg(items[0].name())
            : tr("Delete %1 selected items? This cannot be undone.").arg(items.size());

        if (!Dialogs::question(this, tr("Confirm Delete"), message, tr("Delete"), tr("Cancel")))
            return;
    }

    QStringList failures;
    for (const FileItem& item : items) {
        if (mode_ == Local) {
            const bool removed = item.isDirectory()
                ? QDir(item.path()).removeRecursively()
                : QFile::remove(item.path());
            if (!removed) {
                failures.append(item.name());
            }
        } else if (handler_) {
            auto res = item.isDirectory()
                ? handler_->removeDirectory(item.path())
                : handler_->deleteFile(item.path());
            if (!res) {
                failures.append(QStringLiteral("%1: %2").arg(item.name(), res.error().message));
            }
        }
    }

    if (!failures.isEmpty()) {
        Dialogs::warning(this, tr("Delete Failed"),
                         tr("Could not delete:\n%1").arg(failures.join(QLatin1Char('\n'))));
    }

    refresh();
}

void FileBrowserPane::onRename() {
    const QModelIndex idx = treeView_->currentIndex();
    if (!idx.isValid())
        return;

    const FileItem item = fileItemForProxyIndex(idx);
    if (item.name().isEmpty())
        return;

    bool ok = false;
    const QString newName = Dialogs::getText(this, tr("Rename"), tr("New name:"), item.name(), &ok).trimmed();
    if (!ok || newName.isEmpty() || newName == item.name())
        return;

    if (!isValidEntryName(newName)) {
        Dialogs::warning(this, tr("Invalid Name"),
                         tr("Name cannot be \".\", \"..\", or contain path separators."));
        return;
    }

    if (mode_ == Local) {
        const QString newPath = QDir(QFileInfo(item.path()).absolutePath()).filePath(newName);
        if (!QFile::rename(item.path(), newPath)) {
            Dialogs::warning(this, tr("Error"), tr("Failed to rename \"%1\".").arg(item.name()));
        }
    } else if (handler_) {
        QString cleanedPath = item.path();
        while (cleanedPath.size() > 1 && cleanedPath.endsWith(QLatin1Char('/'))) {
            cleanedPath.chop(1);
        }
        const QString parent = cleanedPath.section(QLatin1Char('/'), 0, -2);
        const QString newPath = (parent.isEmpty() ? QString() : parent) + QLatin1Char('/') + newName;
        auto result = handler_->rename(cleanedPath, newPath);
        if (!result) {
            Dialogs::warning(this, tr("Error"), result.error().message);
        }
    }

    refresh();
}

void FileBrowserPane::onProperties() {
    const QList<FileItem> selected = selectedItems();
    if (selected.isEmpty())
        return;

    const auto dialogMode = (mode_ == Local) ? FilePropertiesDialog::Local
                                             : FilePropertiesDialog::Remote;
    FilePropertiesDialog dialog(selected, dialogMode, handler_, this);
    if (dialog.exec() == QDialog::Accepted)
        refresh();
}

void FileBrowserPane::onPrimaryTransferClicked() {
    const QList<FileItem> selected = selectedItems();
    if (selected.isEmpty())
        return;

    if (mode_ == Local) {
        QStringList paths;
        paths.reserve(selected.size());
        for (const FileItem& item : selected)
            paths.append(item.path());
        Q_EMIT uploadSelectedRequested(paths);
    } else {
        Q_EMIT downloadSelectedRequested(selected);
    }
}

void FileBrowserPane::onLoadMoreClicked() {
    if (mode_ == Remote && remoteModel_ && remoteModel_->hasMore()) {
        remoteModel_->loadNextPage();
        updateLoadMoreBanner();
        updateFooter();
    }
}

QList<FileItem> FileBrowserPane::selectedItems() const {
    QList<FileItem> items;
    if (!treeView_->selectionModel())
        return items;

    const QModelIndexList indexes = treeView_->selectionModel()->selectedRows();
    items.reserve(indexes.size());
    for (const QModelIndex& proxyIdx : indexes) {
        const FileItem item = fileItemForProxyIndex(proxyIdx);
        if (!item.name().isEmpty())
            items.append(item);
    }
    return items;
}

void FileBrowserPane::downloadItemsTo(const QList<FileItem>& items, const QString& localDestDir) {
    if (!handler_ || localDestDir.isEmpty())
        return;

    if (Config::instance().confirmOverwrite()) {
        QStringList existing;
        for (const FileItem& item : items) {
            if (item.isDirectory()) continue;
            const QString localPath = safeLocalJoin(localDestDir, item.name());
            if (!localPath.isEmpty() && QFileInfo::exists(localPath)) {
                existing.append(item.name());
            }
        }
        if (!existing.isEmpty()) {
            const QString msg = existing.size() == 1
                ? tr("Local file \"%1\" already exists. Overwrite it?").arg(existing.first())
                : tr("%1 destination files already exist. Overwrite them?").arg(existing.size());
            if (!Dialogs::question(this, tr("Confirm Overwrite"), msg, tr("Overwrite"), tr("Cancel"))) {
                return;
            }
        }
    }

    QStringList skippedUnsafe;
    for (const FileItem& item : items) {
        const QString localPath = safeLocalJoin(localDestDir, item.name());
        if (localPath.isEmpty()) {
            skippedUnsafe.append(item.name());
            continue;
        }
        if (item.isDirectory()) {
            downloadDirectoryRecursive(item.path(), localPath);
        } else {
            TransferManager::instance().queueDownload(handler_, item.path(), localPath);
        }
    }

    if (!skippedUnsafe.isEmpty()) {
        Dialogs::warning(this, tr("Skipped Unsafe Filenames"),
                         tr("Skipped items with unsafe paths:\n%1").arg(skippedUnsafe.join(QLatin1Char('\n'))));
    }
}

void FileBrowserPane::downloadDirectoryRecursive(const QString& remotePath, const QString& localPath) {
    if (!handler_)
        return;

    if (!QDir().mkpath(localPath)) {
        Dialogs::warning(this, tr("Download Error"),
                         tr("Failed to create local directory: %1").arg(localPath));
        return;
    }

    ListOptions options;
    options.includeHidden = showHidden_;
    options.followSymlinks = Config::instance().followSymlinks();
    int queuedCount = 0;

    do {
        auto result = handler_->listDirectoryPaged(remotePath, options);
        if (!result) {
            Dialogs::warning(this, tr("Download Error"),
                             tr("Failed to list directory: %1").arg(result.error().message));
            return;
        }

        auto& listResult = result.value();

        for (const FileItem& item : listResult.items) {
            const QString itemLocalPath = safeLocalJoin(localPath, item.name());
            if (itemLocalPath.isEmpty())
                continue;
            ++queuedCount;
            if (item.isDirectory())
                downloadDirectoryRecursive(item.path(), itemLocalPath);
            else
                TransferManager::instance().queueDownload(handler_, item.path(), itemLocalPath);
        }

        if (!listResult.hasMore)
            break;

        if (!Dialogs::question(this, tr("Continue Download"),
                               tr("Queued %1 entries so far from \"%2\". Load next batch?")
                                   .arg(queuedCount).arg(remotePath),
                               tr("Continue"), tr("Stop"))) {
            return;
        }

        options.continuationToken = listResult.continuationToken;
    } while (true);
}

void FileBrowserPane::downloadCurrentDirectory(const QString& localDestDir) {
    if (!handler_)
        return;

    const QString remotePath = currentPath();
    ListOptions options;
    options.includeHidden = showHidden_;
    options.followSymlinks = Config::instance().followSymlinks();
    int queuedCount = 0;

    do {
        auto result = handler_->listDirectoryPaged(remotePath, options);
        if (!result) {
            Dialogs::warning(this, tr("Download Error"),
                             tr("Failed to list directory: %1").arg(result.error().message));
            return;
        }

        auto& listResult = result.value();

        for (const FileItem& item : listResult.items) {
            const QString itemLocalPath = safeLocalJoin(localDestDir, item.name());
            if (itemLocalPath.isEmpty())
                continue;
            ++queuedCount;
            if (item.isDirectory())
                downloadDirectoryRecursive(item.path(), itemLocalPath);
            else
                TransferManager::instance().queueDownload(handler_, item.path(), itemLocalPath);
        }

        if (!listResult.hasMore)
            break;

        if (!Dialogs::question(this, tr("Continue Download"),
                               tr("Queued %1 entries so far. Load next batch?").arg(queuedCount),
                               tr("Continue"), tr("Stop"))) {
            return;
        }

        options.continuationToken = listResult.continuationToken;
    } while (true);
}

void FileBrowserPane::uploadDirectoryRecursive(const QString& localPath, const QString& remotePath) {
    if (!handler_)
        return;

    // S3 uses virtual key prefixes rather than real directories
    if (handler_->protocol() != Protocol::S3) {
        auto mkdirResult = handler_->createDirectory(remotePath);
        if (!mkdirResult) {
            auto st = handler_->stat(remotePath);
            if (!st.isOk() || !st.value().isDirectory()) {
                Dialogs::warning(this, tr("Upload Error"),
                                 tr("Failed to create remote directory: %1").arg(mkdirResult.error().message));
                return;
            }
        }
    }

    QDirIterator it(localPath,
                    QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden | QDir::NoSymLinks);
    while (it.hasNext()) {
        it.next();
        const QFileInfo info = it.fileInfo();
        const QString itemRemotePath = remotePath.endsWith(QLatin1Char('/'))
            ? (remotePath + info.fileName())
            : (remotePath + QLatin1Char('/') + info.fileName());

        if (info.isDir())
            uploadDirectoryRecursive(info.absoluteFilePath(), itemRemotePath);
        else
            TransferManager::instance().queueUpload(handler_, info.absoluteFilePath(), itemRemotePath);
    }
}

bool FileBrowserPane::eventFilter(QObject* obj, QEvent* event) {
    if (obj == treeView_->viewport() && event->type() == QEvent::MouseButtonPress) {
        auto* mouseEvent = static_cast<QMouseEvent*>(event);
        if (mouseEvent->button() == Qt::BackButton) {
            onGoBack();
            return true;
        }
        if (mouseEvent->button() == Qt::ForwardButton) {
            onGoForward();
            return true;
        }
    }
    return QWidget::eventFilter(obj, event);
}

void FileBrowserPane::keyPressEvent(QKeyEvent* event) {
    const auto mods = event->modifiers();
    if (event->key() == Qt::Key_F5 || (mods == Qt::ControlModifier && event->key() == Qt::Key_R)) {
        refresh();
        return;
    }
    if (mods == Qt::ControlModifier && event->key() == Qt::Key_L) {
        focusPathBar();
        return;
    }
    if (mods == Qt::ControlModifier && event->key() == Qt::Key_F) {
        focusFilter();
        return;
    }
    if (mods == Qt::AltModifier && event->key() == Qt::Key_Left) {
        onGoBack();
        return;
    }
    if (mods == Qt::AltModifier && event->key() == Qt::Key_Right) {
        onGoForward();
        return;
    }
    if ((mods == Qt::AltModifier && event->key() == Qt::Key_Up) ||
        (mods == Qt::NoModifier && event->key() == Qt::Key_Backspace && !filterEdit_->hasFocus())) {
        onGoUp();
        return;
    }
    if (mods == (Qt::ControlModifier | Qt::ShiftModifier) && event->key() == Qt::Key_N) {
        onNewFolder();
        return;
    }
    if (event->key() == Qt::Key_F2 && treeView_->hasFocus()) {
        onRename();
        return;
    }
    if (event->key() == Qt::Key_Delete && treeView_->hasFocus()) {
        onDelete();
        return;
    }
    QWidget::keyPressEvent(event);
}

} // namespace cove
