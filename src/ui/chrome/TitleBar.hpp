#pragma once

#include <QAbstractButton>
#include <QWidget>

class QAction;
class QHBoxLayout;
class QLabel;

namespace cove {

// Minimize / maximize / restore / close button painted with vector glyphs so it
// stays razor-sharp at any DPI scale factor.
class WindowButton : public QAbstractButton {
    Q_OBJECT

public:
    enum Kind { Minimize, Maximize, Restore, Close };
    explicit WindowButton(Kind kind, QWidget* parent = nullptr);
    void setKind(Kind k);
    [[nodiscard]] QSize sizeHint() const override { return {34, 28}; }

protected:
    void paintEvent(QPaintEvent*) override;
    void enterEvent(QEnterEvent*) override { update(); }
    void leaveEvent(QEvent*) override { update(); }

private:
    Kind kind_;
};

// Cove's DPI-aware integrated header bar: app icon, title, left/right action
// slots, draggable empty space, and vector window control buttons.
class TitleBar : public QWidget {
    Q_OBJECT

public:
    enum Button { Minimize = 1, Maximize = 2, Close = 4, All = Minimize | Maximize | Close };
    TitleBar(QWidget* window, int buttons = All, QWidget* parent = nullptr);

    void addAction(QAction* action, Qt::ToolButtonStyle style = Qt::ToolButtonTextBesideIcon,
                   const QString& objectName = {});
    void addWidget(QWidget* widget);
    void addSeparator();

    void addRightAction(QAction* action, Qt::ToolButtonStyle style = Qt::ToolButtonIconOnly,
                        const QString& objectName = {});
    void addRightWidget(QWidget* widget);
    void addRightSeparator();

    [[nodiscard]] QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseDoubleClickEvent(QMouseEvent* e) override;
    void contextMenuEvent(QContextMenuEvent* e) override;
    bool eventFilter(QObject* o, QEvent* e) override;

private:
    void toggleMaximized();
    void syncState();

    QWidget* window_;
    int buttons_;
    QLabel* icon_;
    QLabel* title_;
    QHBoxLayout* leftActions_;
    QHBoxLayout* rightActions_;
    QWidget* rightDivider_ = nullptr;
    WindowButton* min_ = nullptr;
    WindowButton* max_ = nullptr;
    WindowButton* close_ = nullptr;
};

} // namespace cove
