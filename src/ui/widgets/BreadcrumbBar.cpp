#include "ui/widgets/BreadcrumbBar.hpp"

#include "ui/theme/IconProvider.hpp"

#include <QDir>
#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPushButton>
#include <QStackedWidget>
#include <QToolButton>

namespace cove {

BreadcrumbBar::BreadcrumbBar(bool localMode, QWidget* parent)
    : QWidget(parent)
    , localMode_(localMode)
{
    auto* root = new QHBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    stack_ = new QStackedWidget(this);
    root->addWidget(stack_);

    // Page 0: clickable breadcrumb segments
    crumbPage_ = new QWidget(stack_);
    auto* crumbOuter = new QHBoxLayout(crumbPage_);
    crumbOuter->setContentsMargins(2, 0, 2, 0);
    crumbOuter->setSpacing(0);

    crumbLayout_ = new QHBoxLayout;
    crumbLayout_->setContentsMargins(0, 0, 0, 0);
    crumbLayout_->setSpacing(1);
    crumbOuter->addLayout(crumbLayout_);

    spacerClickTarget_ = new QWidget(crumbPage_);
    spacerClickTarget_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    spacerClickTarget_->setCursor(Qt::IBeamCursor);
    spacerClickTarget_->setToolTip(tr("Click to edit path (Ctrl+L)"));
    spacerClickTarget_->installEventFilter(this);
    crumbOuter->addWidget(spacerClickTarget_, 1);

    editBtn_ = new QToolButton(crumbPage_);
    editBtn_->setObjectName(QStringLiteral("iconBtn"));
    editBtn_->setIcon(icons::themed(QStringLiteral("edit"), true));
    editBtn_->setIconSize(QSize(13, 13));
    editBtn_->setToolTip(tr("Edit path (Ctrl+L)"));
    editBtn_->setFocusPolicy(Qt::NoFocus);
    connect(editBtn_, &QToolButton::clicked, this, &BreadcrumbBar::startEditing);
    crumbOuter->addWidget(editBtn_);

    // Page 1: direct QLineEdit
    pathEdit_ = new QLineEdit(stack_);
    pathEdit_->installEventFilter(this);
    connect(pathEdit_, &QLineEdit::returnPressed, this, &BreadcrumbBar::commitEdit);

    stack_->addWidget(crumbPage_);
    stack_->addWidget(pathEdit_);
    stack_->setCurrentIndex(0);

    setMinimumHeight(28);
}

void BreadcrumbBar::setPath(const QString& path) {
    path_ = path;
    pathEdit_->setText(path);
    rebuildCrumbs();
}

void BreadcrumbBar::setPlaceholderText(const QString& text) {
    pathEdit_->setPlaceholderText(text);
}

void BreadcrumbBar::startEditing() {
    pathEdit_->setText(path_);
    stack_->setCurrentWidget(pathEdit_);
    pathEdit_->setFocus(Qt::ShortcutFocusReason);
    pathEdit_->selectAll();
}

void BreadcrumbBar::commitEdit() {
    const QString text = pathEdit_->text().trimmed();
    stack_->setCurrentWidget(crumbPage_);
    if (!text.isEmpty() && text != path_) {
        Q_EMIT pathActivated(text);
    }
}

void BreadcrumbBar::cancelEdit() {
    pathEdit_->setText(path_);
    stack_->setCurrentWidget(crumbPage_);
}

bool BreadcrumbBar::eventFilter(QObject* obj, QEvent* event) {
    if (obj == spacerClickTarget_ && event->type() == QEvent::MouseButtonPress) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() == Qt::LeftButton) {
            startEditing();
            return true;
        }
    } else if (obj == pathEdit_) {
        if (event->type() == QEvent::KeyPress) {
            auto* ke = static_cast<QKeyEvent*>(event);
            if (ke->key() == Qt::Key_Escape) {
                cancelEdit();
                return true;
            }
        } else if (event->type() == QEvent::FocusOut) {
            cancelEdit();
        }
    }
    return QWidget::eventFilter(obj, event);
}

QList<BreadcrumbBar::Segment> BreadcrumbBar::parseSegments(const QString& path) const {
    QList<Segment> segs;
    if (path.isEmpty())
        return segs;

    QString normalized = localMode_ ? QDir::fromNativeSeparators(path) : path;
    const bool isUnc = localMode_ && normalized.startsWith(QStringLiteral("//"));
    while (normalized.size() > (isUnc ? 2 : 1) && normalized.endsWith(QLatin1Char('/')))
        normalized.chop(1);

    if (localMode_) {
        const QString home = QDir::fromNativeSeparators(QDir::homePath());
        if (normalized == home || normalized.startsWith(home + QLatin1Char('/'))) {
            segs.append({tr("Home"), home});
            QString rest = normalized.mid(home.size());
            if (rest.startsWith(QLatin1Char('/')))
                rest.remove(0, 1);
            if (!rest.isEmpty()) {
                QString accum = home;
                for (const QString& part : rest.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
                    accum += QLatin1Char('/') + part;
                    segs.append({part, accum});
                }
            }
            return segs;
        }
    }

    if (isUnc) {
        const QStringList parts = normalized.mid(2).split(QLatin1Char('/'), Qt::SkipEmptyParts);
        QString accum = QStringLiteral("//");
        for (int i = 0; i < parts.size(); ++i) {
            if (i == 0) {
                accum += parts[i];
                segs.append({QStringLiteral("//") + parts[i], accum});
            } else {
                accum += QLatin1Char('/') + parts[i];
                segs.append({parts[i], accum});
            }
        }
    } else if (normalized.startsWith(QLatin1Char('/'))) {
        segs.append({QStringLiteral("/"), QStringLiteral("/")});
        QString accum;
        for (const QString& part : normalized.mid(1).split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
            accum += QLatin1Char('/') + part;
            segs.append({part, accum});
        }
    } else {
        // Windows drive or relative/bucket path
        const QStringList parts = normalized.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        QString accum;
        for (int i = 0; i < parts.size(); ++i) {
            if (i == 0) {
                accum = parts[i];
                if (accum.endsWith(QLatin1Char(':')))
                    accum += QLatin1Char('/');
            } else {
                if (!accum.endsWith(QLatin1Char('/')))
                    accum += QLatin1Char('/');
                accum += parts[i];
            }
            segs.append({parts[i], accum});
        }
    }

    return segs;
}

void BreadcrumbBar::rebuildCrumbs() {
    while (QLayoutItem* item = crumbLayout_->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->hide();
            w->deleteLater();
        }
        delete item;
    }

    const QList<Segment> segs = parseSegments(path_);
    if (segs.isEmpty()) {
        auto* empty = new QLabel(pathEdit_->placeholderText(), crumbPage_);
        empty->setObjectName(QStringLiteral("faintLabel"));
        crumbLayout_->addWidget(empty);
        return;
    }

    auto addChevron = [this]() {
        auto* sep = new QLabel(QStringLiteral("›"), crumbPage_);
        sep->setObjectName(QStringLiteral("faintLabel"));
        sep->setContentsMargins(1, 0, 1, 0);
        crumbLayout_->addWidget(sep);
    };

    auto addButton = [this](const Segment& seg, bool isCurrent) {
        auto* btn = new QPushButton(seg.label, crumbPage_);
        btn->setObjectName(isCurrent ? QStringLiteral("crumbBtnCurrent") : QStringLiteral("crumbBtn"));
        btn->setFocusPolicy(Qt::NoFocus);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setToolTip(seg.fullPath);
        btn->setMaximumWidth(160);
        const QString target = seg.fullPath;
        connect(btn, &QPushButton::clicked, this, [this, target]() {
            if (target != path_)
                Q_EMIT pathActivated(target);
        });
        crumbLayout_->addWidget(btn);
    };

    constexpr int kMaxVisible = 5;
    if (segs.size() <= kMaxVisible) {
        for (int i = 0; i < segs.size(); ++i) {
            if (i > 0)
                addChevron();
            addButton(segs[i], i == segs.size() - 1);
        }
    } else {
        // Show root + "..." menu for collapsed middle segments + last 3 segments
        addButton(segs.first(), false);
        addChevron();

        auto* ellipsisBtn = new QPushButton(QStringLiteral("…"), crumbPage_);
        ellipsisBtn->setObjectName(QStringLiteral("crumbBtn"));
        ellipsisBtn->setFocusPolicy(Qt::NoFocus);
        ellipsisBtn->setCursor(Qt::PointingHandCursor);
        const int hiddenStart = 1;
        const int hiddenEnd = segs.size() - 3;
        connect(ellipsisBtn, &QPushButton::clicked, this, [this, ellipsisBtn, segs, hiddenStart, hiddenEnd]() {
            QMenu menu(this);
            for (int i = hiddenStart; i < hiddenEnd; ++i) {
                const QString target = segs[i].fullPath;
                menu.addAction(segs[i].label, this, [this, target]() {
                    Q_EMIT pathActivated(target);
                });
            }
            menu.exec(ellipsisBtn->mapToGlobal(QPoint(0, ellipsisBtn->height())));
        });
        crumbLayout_->addWidget(ellipsisBtn);

        for (int i = hiddenEnd; i < segs.size(); ++i) {
            addChevron();
            addButton(segs[i], i == segs.size() - 1);
        }
    }
}

} // namespace cove
