#pragma once

#include <QWidget>
#include <QString>

class QHBoxLayout;
class QLineEdit;
class QStackedWidget;
class QToolButton;

namespace cove {

// Interactive path breadcrumb bar that collapses intermediate segments on long
// paths and switches smoothly to an inline QLineEdit on click or Ctrl+L.
class BreadcrumbBar : public QWidget {
    Q_OBJECT

public:
    explicit BreadcrumbBar(bool localMode, QWidget* parent = nullptr);

    void setPath(const QString& path);
    [[nodiscard]] QString path() const { return path_; }
    void setPlaceholderText(const QString& text);
    void startEditing();

Q_SIGNALS:
    void pathActivated(const QString& path);

protected:
    bool eventFilter(QObject* obj, QEvent* event) override;

private:
    struct Segment {
        QString label;
        QString fullPath;
    };

    void rebuildCrumbs();
    void commitEdit();
    void cancelEdit();
    QList<Segment> parseSegments(const QString& path) const;

    bool localMode_ = false;
    QString path_;
    QStackedWidget* stack_ = nullptr;
    QWidget* crumbPage_ = nullptr;
    QHBoxLayout* crumbLayout_ = nullptr;
    QWidget* spacerClickTarget_ = nullptr;
    QToolButton* editBtn_ = nullptr;
    QLineEdit* pathEdit_ = nullptr;
};

} // namespace cove
