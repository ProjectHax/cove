#pragma once

#include <QWidget>

class QLabel;
class QPushButton;
class QTimer;

namespace cove {

// Unified 32px bottom status and transfer drawer toggle bar.
class StatusTransferBar : public QWidget {
    Q_OBJECT

public:
    explicit StatusTransferBar(QWidget* parent = nullptr);

    void setConnectionSummary(int activeConnections, const QString& activeHost = {});
    void showMessage(const QString& text, int timeoutMs = 4000);
    void setTransferSummary(int activeCount, int totalCount, int failedCount,
                            int completedCount, double progressPercent, double speedBytesPerSec);
    void setDrawerExpanded(bool expanded);

Q_SIGNALS:
    void toggleDrawerRequested();

private:
    void updateTransferPill();
    static QString formatSpeed(double bytesPerSec);

    QLabel* connDot_ = nullptr;
    QLabel* connLabel_ = nullptr;
    QLabel* messageLabel_ = nullptr;
    QTimer* messageTimer_ = nullptr;
    QPushButton* transferPill_ = nullptr;

    int activeConnections_ = 0;
    QString activeHost_;
    int activeCount_ = 0;
    int totalCount_ = 0;
    int failedCount_ = 0;
    int completedCount_ = 0;
    double progress_ = 0.0;
    double speed_ = 0.0;
    bool expanded_ = false;
};

} // namespace cove
