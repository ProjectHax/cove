#include "ui/widgets/StatusTransferBar.hpp"

#include "core/utils/ThemeManager.hpp"
#include "ui/theme/IconProvider.hpp"

#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QTimer>

namespace cove {

StatusTransferBar::StatusTransferBar(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("statusTransferBar"));
    setFixedHeight(32);

    auto* h = new QHBoxLayout(this);
    h->setContentsMargins(12, 2, 10, 2);
    h->setSpacing(8);

    connDot_ = new QLabel(this);
    connDot_->setFixedSize(10, 10);
    connLabel_ = new QLabel(tr("Not connected"), this);
    connLabel_->setObjectName(QStringLiteral("dimLabel"));

    auto* divider = new QLabel(QStringLiteral("·"), this);
    divider->setObjectName(QStringLiteral("faintLabel"));

    messageLabel_ = new QLabel(this);
    messageLabel_->setObjectName(QStringLiteral("dimLabel"));

    messageTimer_ = new QTimer(this);
    messageTimer_->setSingleShot(true);
    connect(messageTimer_, &QTimer::timeout, messageLabel_, &QLabel::clear);

    transferPill_ = new QPushButton(this);
    transferPill_->setObjectName(QStringLiteral("ghost"));
    transferPill_->setFocusPolicy(Qt::NoFocus);
    transferPill_->setCursor(Qt::PointingHandCursor);
    transferPill_->setToolTip(tr("Show or hide the transfer queue (Ctrl+J)"));
    connect(transferPill_, &QPushButton::clicked, this, &StatusTransferBar::toggleDrawerRequested);

    h->addWidget(connDot_);
    h->addWidget(connLabel_);
    h->addWidget(divider);
    h->addWidget(messageLabel_, 1);
    h->addWidget(transferPill_);

    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this](bool) {
        setConnectionSummary(activeConnections_, activeHost_);
        updateTransferPill();
    });

    setConnectionSummary(0);
    updateTransferPill();
}

void StatusTransferBar::setConnectionSummary(int activeConnections, const QString& activeHost) {
    activeConnections_ = activeConnections;
    activeHost_ = activeHost;
    const ThemeTokens& t = ThemeManager::instance().tokens();
    const QColor dotColor = activeConnections > 0 ? t.success : t.textFaint;
    connDot_->setPixmap(icons::statusDot(dotColor, 8).pixmap(QSize(10, 10), devicePixelRatioF()));

    if (activeConnections <= 0) {
        connLabel_->setText(tr("Not connected"));
    } else if (activeConnections == 1 && !activeHost.isEmpty()) {
        connLabel_->setText(tr("Connected · %1").arg(activeHost));
    } else {
        connLabel_->setText(tr("%1 active connections").arg(activeConnections));
    }
}

void StatusTransferBar::showMessage(const QString& text, int timeoutMs) {
    messageLabel_->setText(text);
    if (timeoutMs > 0)
        messageTimer_->start(timeoutMs);
    else
        messageTimer_->stop();
}

void StatusTransferBar::setTransferSummary(int activeCount, int totalCount, int failedCount,
                                           int completedCount, double progressPercent, double speedBytesPerSec) {
    activeCount_ = activeCount;
    totalCount_ = totalCount;
    failedCount_ = failedCount;
    completedCount_ = completedCount;
    progress_ = progressPercent;
    speed_ = speedBytesPerSec;
    updateTransferPill();
}

void StatusTransferBar::setDrawerExpanded(bool expanded) {
    expanded_ = expanded;
    updateTransferPill();
}

QString StatusTransferBar::formatSpeed(double bytesPerSec) {
    QLocale loc;
    if (bytesPerSec >= 1024.0 * 1024.0 * 1024.0)
        return loc.toString(bytesPerSec / (1024.0 * 1024.0 * 1024.0), 'f', 1) + QStringLiteral(" GB/s");
    if (bytesPerSec >= 1024.0 * 1024.0)
        return loc.toString(bytesPerSec / (1024.0 * 1024.0), 'f', 1) + QStringLiteral(" MB/s");
    if (bytesPerSec >= 1024.0)
        return loc.toString(bytesPerSec / 1024.0, 'f', 0) + QStringLiteral(" KB/s");
    if (bytesPerSec > 0.0)
        return loc.toString(bytesPerSec, 'f', 0) + QStringLiteral(" B/s");
    return {};
}

void StatusTransferBar::updateTransferPill() {
    const QString chevron = expanded_ ? QStringLiteral("▾") : QStringLiteral("▴");
    if (activeCount_ > 0) {
        QString text = tr("Transfers · %1 active · %2%")
                           .arg(activeCount_)
                           .arg(progress_, 0, 'f', 0);
        const QString spd = formatSpeed(speed_);
        if (!spd.isEmpty())
            text += QStringLiteral(" · ") + spd;
        text += QLatin1Char(' ') + chevron;
        transferPill_->setText(text);
        transferPill_->setIcon(icons::tinted(QStringLiteral("upload"), ThemeManager::instance().tokens().accent));
        transferPill_->setIconSize(QSize(13, 13));
    } else if (failedCount_ > 0) {
        transferPill_->setText(tr("Transfers · %1 failed %2").arg(failedCount_).arg(chevron));
        transferPill_->setIcon(icons::tinted(QStringLiteral("stop"), ThemeManager::instance().tokens().danger));
        transferPill_->setIconSize(QSize(12, 12));
    } else if (completedCount_ > 0 && completedCount_ == totalCount_) {
        transferPill_->setText(tr("Transfers · %1 completed %2").arg(completedCount_).arg(chevron));
        transferPill_->setIcon(icons::themed(QStringLiteral("download"), true));
        transferPill_->setIconSize(QSize(13, 13));
    } else if (totalCount_ > 0) {
        transferPill_->setText(tr("Transfers · %1 queued %2").arg(totalCount_).arg(chevron));
        transferPill_->setIcon(icons::themed(QStringLiteral("download"), true));
        transferPill_->setIconSize(QSize(13, 13));
    } else {
        transferPill_->setText(tr("Transfers %1").arg(chevron));
        transferPill_->setIcon(icons::themed(QStringLiteral("download"), true));
        transferPill_->setIconSize(QSize(13, 13));
    }
}

} // namespace cove
