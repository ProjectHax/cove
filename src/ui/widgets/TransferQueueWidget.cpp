#include "ui/widgets/TransferQueueWidget.hpp"

#include "core/utils/ThemeManager.hpp"
#include "managers/TransferManager.hpp"
#include "ui/delegates/TransferItemDelegate.hpp"
#include "ui/models/TransferQueueModel.hpp"
#include "ui/theme/IconProvider.hpp"

#include <QButtonGroup>
#include <QClipboard>
#include <QDesktopServices>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QSortFilterProxyModel>
#include <QToolButton>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>

#if defined(Q_OS_LINUX)
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#endif

namespace cove {

namespace {

class TransferFilterProxy : public QSortFilterProxyModel {
public:
    explicit TransferFilterProxy(QObject* parent = nullptr)
        : QSortFilterProxyModel(parent)
    {}

    void setMode(int mode) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
        beginFilterChange();
        mode_ = mode;
        endFilterChange(QSortFilterProxyModel::Direction::Rows);
#else
        mode_ = mode;
        invalidateFilter();
#endif
    }

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override {
        if (mode_ == 0)
            return true;
        const QModelIndex idx = sourceModel()->index(sourceRow, 0, sourceParent);
        const auto status = static_cast<TransferStatus>(idx.data(TransferQueueModel::StatusRole).toInt());
        if (mode_ == 1) {
            return status == TransferStatus::InProgress ||
                   status == TransferStatus::Pending ||
                   status == TransferStatus::Paused;
        }
        if (mode_ == 2)
            return status == TransferStatus::Failed;
        return true;
    }

private:
    int mode_ = 0;
};

class EmptyStateTransferTree : public QTreeView {
public:
    using QTreeView::QTreeView;

protected:
    void paintEvent(QPaintEvent* e) override {
        QTreeView::paintEvent(e);
        if (model() && model()->rowCount() == 0) {
            QPainter p(viewport());
            p.setPen(ThemeManager::instance().tokens().textFaint);
            p.drawText(viewport()->rect().adjusted(16, 18, -16, -16),
                       Qt::AlignHCenter | Qt::AlignTop,
                       tr("No transfers to show"));
        }
    }
};

QToolButton* makeSmallIconBtn(const QIcon& icon, const QString& tip, QWidget* parent) {
    auto* btn = new QToolButton(parent);
    btn->setObjectName(QStringLiteral("iconBtn"));
    btn->setIcon(icon);
    btn->setIconSize(QSize(14, 14));
    btn->setToolTip(tip);
    btn->setFocusPolicy(Qt::NoFocus);
    btn->setCursor(Qt::PointingHandCursor);
    return btn;
}

} // namespace

TransferQueueWidget::TransferQueueWidget(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("transferDrawer"));
    setAttribute(Qt::WA_StyledBackground, true);

    setupUi();
    setupConnections();
    updateStats();
}

TransferQueueWidget::~TransferQueueWidget() = default;

void TransferQueueWidget::setupUi() {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // Compact drawer header
    auto* header = new QWidget(this);
    header->setObjectName(QStringLiteral("transferHeader"));
    header->setAttribute(Qt::WA_StyledBackground, true);
    header->setFixedHeight(36);

    auto* hl = new QHBoxLayout(header);
    hl->setContentsMargins(12, 3, 8, 3);
    hl->setSpacing(6);

    auto* title = new QLabel(tr("TRANSFERS"), header);
    title->setObjectName(QStringLiteral("sectionTitle"));
    hl->addWidget(title);

    hl->addSpacing(6);

    filterGroup_ = new QButtonGroup(this);
    filterGroup_->setExclusive(true);
    auto addFilterPill = [this, header, hl](const QString& text, int id, bool checked) {
        auto* b = new QPushButton(text, header);
        b->setObjectName(QStringLiteral("pillFilter"));
        b->setCheckable(true);
        b->setChecked(checked);
        b->setFocusPolicy(Qt::NoFocus);
        b->setCursor(Qt::PointingHandCursor);
        filterGroup_->addButton(b, id);
        hl->addWidget(b);
    };
    addFilterPill(tr("All"), 0, true);
    addFilterPill(tr("Active"), 1, false);
    addFilterPill(tr("Failed"), 2, false);

    summaryLabel_ = new QLabel(header);
    summaryLabel_->setObjectName(QStringLiteral("dimLabel"));
    hl->addSpacing(8);
    hl->addWidget(summaryLabel_, 1);

    auto* startBtn = makeSmallIconBtn(icons::themed(QStringLiteral("play")), tr("Start All"), header);
    auto* pauseBtn = makeSmallIconBtn(icons::themed(QStringLiteral("pause")), tr("Pause All"), header);
    auto* cancelBtn = makeSmallIconBtn(icons::themed(QStringLiteral("stop")), tr("Cancel All"), header);
    auto* clearBtn = makeSmallIconBtn(icons::themed(QStringLiteral("clear")), tr("Clear Completed"), header);
    auto* collapseBtn = makeSmallIconBtn(icons::themed(QStringLiteral("chevron-down")), tr("Collapse Transfer Drawer (Ctrl+J)"), header);

    connect(startBtn, &QToolButton::clicked, this, &TransferQueueWidget::onStartAll);
    connect(pauseBtn, &QToolButton::clicked, this, &TransferQueueWidget::onPauseAll);
    connect(cancelBtn, &QToolButton::clicked, this, &TransferQueueWidget::onCancelAll);
    connect(clearBtn, &QToolButton::clicked, this, &TransferQueueWidget::onClearCompleted);
    connect(collapseBtn, &QToolButton::clicked, this, &TransferQueueWidget::collapseRequested);

    hl->addWidget(startBtn);
    hl->addWidget(pauseBtn);
    hl->addWidget(cancelBtn);
    hl->addWidget(clearBtn);
    hl->addSpacing(4);
    hl->addWidget(collapseBtn);

    layout->addWidget(header);

    // Transfer queue table
    treeView_ = new EmptyStateTransferTree(this);
    treeView_->setObjectName(QStringLiteral("transferTree"));
    treeView_->setRootIsDecorated(false);
    treeView_->setUniformRowHeights(true);
    treeView_->setAlternatingRowColors(true);
    treeView_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    treeView_->setSelectionBehavior(QAbstractItemView::SelectRows);
    treeView_->setContextMenuPolicy(Qt::CustomContextMenu);
    treeView_->setMouseTracking(true);

    model_ = new TransferQueueModel(this);
    auto* filterProxy = new TransferFilterProxy(this);
    filterProxy->setSourceModel(model_);
    proxy_ = filterProxy;

    treeView_->setModel(proxy_);
    treeView_->setItemDelegate(new TransferItemDelegate(this));

    auto* hdr = treeView_->header();
    hdr->setStretchLastSection(true);
    hdr->setHighlightSections(false);
    hdr->resizeSection(TransferQueueModel::ColumnName, 240);
    hdr->resizeSection(TransferQueueModel::ColumnDirection, 84);
    hdr->resizeSection(TransferQueueModel::ColumnSize, 140);
    hdr->resizeSection(TransferQueueModel::ColumnProgress, 160);
    hdr->resizeSection(TransferQueueModel::ColumnSpeed, 96);

    connect(filterGroup_, &QButtonGroup::idClicked, this, [this, filterProxy](int id) {
        filterProxy->setMode(id);
        treeView_->viewport()->update();
    });

    layout->addWidget(treeView_, 1);
}

void TransferQueueWidget::setupConnections() {
    connect(treeView_, &QTreeView::customContextMenuRequested,
            this, &TransferQueueWidget::onContextMenu);

    TransferManager& tm = TransferManager::instance();
    connect(&tm, &TransferManager::transferAdded,
            this, &TransferQueueWidget::onTransferAdded);
    connect(&tm, &TransferManager::transferProgress,
            this, &TransferQueueWidget::onTransferProgress);
    connect(&tm, &TransferManager::transferCompleted,
            this, &TransferQueueWidget::onTransferCompleted);
    connect(&tm, &TransferManager::transferFailed,
            this, &TransferQueueWidget::onTransferFailed);
    connect(&tm, &TransferManager::transferPaused, this, [this](const TransferId& id) {
        if (auto item = TransferManager::instance().getTransfer(id))
            model_->updateTransfer(*item);
        updateStats();
    });
    connect(&tm, &TransferManager::transferResumed, this, [this](const TransferId& id) {
        if (auto item = TransferManager::instance().getTransfer(id))
            model_->updateTransfer(*item);
        updateStats();
    });
    connect(&tm, &TransferManager::transferCancelled, this, [this](const TransferId& id) {
        if (auto item = TransferManager::instance().getTransfer(id))
            model_->updateTransfer(*item);
        else
            model_->removeTransfer(id);
        updateStats();
    });
    connect(&tm, &TransferManager::queueChanged, this, [this]() {
        model_->setTransfers(TransferManager::instance().allTransfers());
        updateStats();
    });
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged,
            this, [this](bool) { treeView_->viewport()->update(); });
}

void TransferQueueWidget::onStartAll() {
    TransferManager::instance().startAll();
    updateStats();
}

void TransferQueueWidget::onPauseAll() {
    TransferManager::instance().pauseAll();
    updateStats();
}

void TransferQueueWidget::onCancelAll() {
    TransferManager::instance().cancelAll();
    updateStats();
}

void TransferQueueWidget::onClearCompleted() {
    TransferManager::instance().clearCompleted();
    updateStats();
}

void TransferQueueWidget::onContextMenu(const QPoint& pos) {
    const QModelIndex proxyIdx = treeView_->indexAt(pos);
    if (!proxyIdx.isValid())
        return;

    QList<TransferItem> targets;
    QModelIndexList selected = treeView_->selectionModel()
        ? treeView_->selectionModel()->selectedRows()
        : QModelIndexList{};
    const bool clickedIsSelected = std::any_of(selected.begin(), selected.end(),
        [&proxyIdx](const QModelIndex& idx) { return idx.row() == proxyIdx.row(); });

    if (clickedIsSelected && !selected.isEmpty()) {
        for (const QModelIndex& selProxy : selected) {
            const QModelIndex src = proxy_->mapToSource(selProxy);
            if (src.isValid())
                targets.append(model_->transferAt(src.row()));
        }
    } else {
        const QModelIndex src = proxy_->mapToSource(proxyIdx);
        if (src.isValid())
            targets.append(model_->transferAt(src.row()));
    }

    if (targets.isEmpty())
        return;

    QList<TransferId> allIds;
    QList<TransferId> pausedIds;
    QList<TransferId> activeIds;
    QList<TransferId> retryIds;
    for (const TransferItem& item : targets) {
        allIds.append(item.id());
        if (item.status() == TransferStatus::Paused)
            pausedIds.append(item.id());
        else if (item.status() == TransferStatus::InProgress || item.status() == TransferStatus::Pending)
            activeIds.append(item.id());
        else if (item.status() == TransferStatus::Failed || item.status() == TransferStatus::Cancelled)
            retryIds.append(item.id());
    }

    QMenu menu(this);

    if (!pausedIds.isEmpty()) {
        menu.addAction(icons::themed(QStringLiteral("play")), tr("Resume"), [pausedIds]() {
            for (const TransferId& id : pausedIds)
                TransferManager::instance().resumeTransfer(id);
        });
    }
    if (!activeIds.isEmpty()) {
        menu.addAction(icons::themed(QStringLiteral("pause")), tr("Pause"), [activeIds]() {
            for (const TransferId& id : activeIds)
                TransferManager::instance().pauseTransfer(id);
        });
    }
    if (!retryIds.isEmpty()) {
        menu.addAction(icons::themed(QStringLiteral("refresh")), tr("Retry"), [retryIds]() {
            for (const TransferId& id : retryIds)
                TransferManager::instance().retryTransfer(id);
        });
    }

    if (targets.size() == 1) {
        const TransferItem& item = targets.first();
        if (item.status() == TransferStatus::Completed &&
            item.direction() == TransferDirection::Download) {
            const QString localPath = item.localPath();
            const QFileInfo fileInfo(localPath);
            if (fileInfo.exists()) {
                menu.addSeparator();
                menu.addAction(tr("Copy Local Path"), [localPath]() {
                    QGuiApplication::clipboard()->setText(localPath);
                });
                menu.addAction(tr("Show in File Manager"), [this, localPath]() {
                    const QString folderPath = QFileInfo(localPath).absolutePath();
#if defined(Q_OS_LINUX)
                    const QString encodedUri = QUrl::fromLocalFile(localPath).toString(QUrl::FullyEncoded);
                    QDBusMessage msg = QDBusMessage::createMethodCall(
                        QStringLiteral("org.freedesktop.FileManager1"),
                        QStringLiteral("/org/freedesktop/FileManager1"),
                        QStringLiteral("org.freedesktop.FileManager1"),
                        QStringLiteral("ShowItems"));
                    msg << QStringList{encodedUri} << QString();
                    auto* watcher = new QDBusPendingCallWatcher(
                        QDBusConnection::sessionBus().asyncCall(msg, 2000), this);
                    connect(watcher, &QDBusPendingCallWatcher::finished, this,
                            [folderPath](QDBusPendingCallWatcher* w) {
                                w->deleteLater();
                                if (w->isError())
                                    QDesktopServices::openUrl(QUrl::fromLocalFile(folderPath));
                            });
#else
                    QDesktopServices::openUrl(QUrl::fromLocalFile(folderPath));
#endif
                });
            }
        }
    }

    menu.addSeparator();
    menu.addAction(icons::themed(QStringLiteral("stop")), tr("Cancel"), [allIds]() {
        for (const TransferId& id : allIds)
            TransferManager::instance().cancelTransfer(id);
    });
    menu.addAction(icons::themed(QStringLiteral("trash")), tr("Remove from List"), [allIds]() {
        for (const TransferId& id : allIds)
            TransferManager::instance().removeTransfer(id);
    });

    menu.exec(treeView_->viewport()->mapToGlobal(pos));
}

void TransferQueueWidget::onTransferAdded(const TransferItem& item) {
    model_->updateTransfer(item);
    updateStats();
}

void TransferQueueWidget::onTransferProgress(const TransferId& id, FileSize transferred,
                                             FileSize total, double speed) {
    auto item = model_->findById(id);
    if (item) {
        TransferItem updated = *item;
        updated.setStatus(TransferStatus::InProgress);
        updated.setTransferredBytes(transferred);
        if (total > 0 || updated.totalBytes() == 0)
            updated.setTotalBytes(total);
        updated.setSpeed(speed);
        model_->updateTransfer(updated);
    }
    updateStats();
}

void TransferQueueWidget::onTransferCompleted(const TransferId& id) {
    auto item = model_->findById(id);
    if (item) {
        TransferItem updated = *item;
        updated.setStatus(TransferStatus::Completed);
        updated.setSpeed(0.0);
        if (updated.totalBytes() > 0)
            updated.setTransferredBytes(updated.totalBytes());
        model_->updateTransfer(updated);
    }
    updateStats();
}

void TransferQueueWidget::onTransferFailed(const TransferId& id, const QString& error) {
    auto item = model_->findById(id);
    if (item) {
        TransferItem updated = *item;
        updated.setStatus(TransferStatus::Failed);
        updated.setSpeed(0.0);
        updated.setErrorMessage(error);
        model_->updateTransfer(updated);
    }
    updateStats();
}

void TransferQueueWidget::updateStats() {
    auto& tm = TransferManager::instance();
    const auto all = tm.allTransfers();
    const int active = tm.activeTransferCount();
    const int total = static_cast<int>(all.size());
    int failed = 0;
    int completed = 0;
    int paused = 0;
    int pending = 0;
    for (const auto& item : all) {
        switch (item.status()) {
            case TransferStatus::Failed: ++failed; break;
            case TransferStatus::Completed: ++completed; break;
            case TransferStatus::Paused: ++paused; break;
            case TransferStatus::Pending: ++pending; break;
            default: break;
        }
    }
    const double progress = tm.totalProgress();
    const double speed = tm.totalSpeed();

    if (total == 0) {
        summaryLabel_->setText(tr("Queue is empty"));
    } else if (active > 0) {
        summaryLabel_->setText(tr("%1 of %2 active · %3%").arg(active).arg(total).arg(progress, 0, 'f', 0));
    } else if (paused > 0) {
        summaryLabel_->setText(tr("%1 paused · %2 total").arg(paused).arg(total));
    } else if (pending > 0) {
        summaryLabel_->setText(tr("%1 queued").arg(pending));
    } else if (failed > 0) {
        summaryLabel_->setText(tr("%1 item(s) · %2 failed").arg(total).arg(failed));
    } else if (completed > 0) {
        summaryLabel_->setText(tr("%1 completed").arg(completed));
    } else {
        summaryLabel_->setText(tr("%1 item(s)").arg(total));
    }

    treeView_->viewport()->update();
    Q_EMIT summaryChanged(active, total, failed, completed, progress, speed);
}

} // namespace cove
