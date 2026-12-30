#pragma once

#include "core/Types.hpp"

#include <QDialog>
#include <QPointer>
#include <QString>

class QVBoxLayout;
class QWindow;

namespace cove {

class TitleBar;

// Whether Cove should draw its own DPI-aware title bar, and why.
//
// On Wayland compositors that don't offer server-side decorations (GNOME/Mutter,
// Weston), Qt falls back to drawing a title bar in physical pixels, which ignores
// QT_SCALE_FACTOR. Drawing Cove's own widget-based title bar keeps scaling crisp
// and uniform across every display and enables the modern integrated header bar.
struct TitleBarDecision {
    bool integrated = false;
    QString reason;
};

TitleBarDecision decideTitleBar(TitleBarMode mode);

// Frameless-window support for a top-level widget: edge/corner resizing and
// moving are delegated to the windowing compositor (startSystemResize/Move)
// so snapping, tiling, and multi-monitor behavior stay native.
class WindowChrome : public QObject {
    Q_OBJECT

public:
    explicit WindowChrome(QWidget* window);
    ~WindowChrome() override;
    void setActive(bool active);
    [[nodiscard]] bool isActive() const { return active_; }

    // Global switch read by ChromeDialog instances created later.
    static bool integratedTitleBars();
    static void setIntegratedTitleBars(bool on);

    // 1px outline around a frameless window (skipped when maximized/fullscreen).
    static void paintOutline(QWidget* w);

protected:
    bool eventFilter(QObject* o, QEvent* e) override;

private:
    void attach();
    Qt::Edges edgesAt(const QPointF& pos) const;
    void setEdgeCursor(Qt::Edges edges);

    QPointer<QWidget> window_;
    QPointer<QWindow> handle_;
    Qt::Edges cursorEdges_;
    bool customCursor_ = false;
    bool active_ = false;
};

// A QDialog that uses Cove's DPI-aware title bar when integrated title bars are
// active. Add dialog contents to body().
class ChromeDialog : public QDialog {
    Q_OBJECT

public:
    explicit ChromeDialog(QWidget* parent, const QString& title);
    [[nodiscard]] QVBoxLayout* body() const { return body_; }

protected:
    void paintEvent(QPaintEvent* e) override;

private:
    QVBoxLayout* body_ = nullptr;
    WindowChrome* chrome_ = nullptr;
    bool integrated_ = false;
};

} // namespace cove
