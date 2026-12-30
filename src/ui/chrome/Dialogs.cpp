#include "ui/chrome/Dialogs.hpp"

#include "core/utils/ThemeManager.hpp"
#include "ui/chrome/WindowChrome.hpp"

#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

namespace cove::Dialogs {

namespace {

enum class IconKind { Question, Warning, Error };

class Badge : public QWidget {
public:
    explicit Badge(IconKind kind) : kind_(kind) {
        setFixedSize(36, 36);
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const ThemeTokens& t = ThemeManager::instance().tokens();
        QColor c = t.accent;
        QString glyph = QStringLiteral("?");
        if (kind_ == IconKind::Warning) {
            c = t.warning;
            glyph = QStringLiteral("!");
        } else if (kind_ == IconKind::Error) {
            c = t.danger;
            glyph = QStringLiteral("×");
        }
        QColor bg = c;
        bg.setAlpha(t.dark ? 55 : 35);
        p.setPen(Qt::NoPen);
        p.setBrush(bg);
        p.drawEllipse(rect().adjusted(1, 1, -1, -1));

        QFont f = font();
        f.setBold(true);
        f.setPixelSize(20);
        p.setFont(f);
        p.setPen(c);
        p.drawText(rect(), Qt::AlignCenter, glyph);
    }

private:
    IconKind kind_;
};

QHBoxLayout* messageRow(IconKind icon, const QString& text) {
    auto* row = new QHBoxLayout;
    row->setSpacing(14);
    row->addWidget(new Badge(icon), 0, Qt::AlignTop);
    auto* label = new QLabel(text);
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    label->setMinimumWidth(340);
    row->addWidget(label, 1);
    return row;
}

QHBoxLayout* buttonRow(ChromeDialog& dlg, const QString& okText, const QString& cancelText) {
    auto* row = new QHBoxLayout;
    row->addStretch(1);
    if (!cancelText.isEmpty()) {
        auto* cancel = new QPushButton(cancelText);
        QObject::connect(cancel, &QPushButton::clicked, &dlg, &QDialog::reject);
        row->addWidget(cancel);
    }
    auto* ok = new QPushButton(okText);
    ok->setObjectName(QStringLiteral("primary"));
    ok->setDefault(true);
    QObject::connect(ok, &QPushButton::clicked, &dlg, &QDialog::accept);
    row->addWidget(ok);
    return row;
}

} // namespace

bool question(QWidget* parent, const QString& title, const QString& text,
              const QString& yesText, const QString& noText) {
    ChromeDialog dlg(parent, title);
    dlg.body()->addLayout(messageRow(IconKind::Question, text));
    dlg.body()->addSpacing(6);
    dlg.body()->addLayout(buttonRow(dlg,
                                    yesText.isEmpty() ? QObject::tr("Yes") : yesText,
                                    noText.isEmpty() ? QObject::tr("No") : noText));
    return dlg.exec() == QDialog::Accepted;
}

void warning(QWidget* parent, const QString& title, const QString& text) {
    ChromeDialog dlg(parent, title);
    dlg.body()->addLayout(messageRow(IconKind::Warning, text));
    dlg.body()->addSpacing(6);
    dlg.body()->addLayout(buttonRow(dlg, QObject::tr("OK"), QString()));
    dlg.exec();
}

void critical(QWidget* parent, const QString& title, const QString& text) {
    ChromeDialog dlg(parent, title);
    dlg.body()->addLayout(messageRow(IconKind::Error, text));
    dlg.body()->addSpacing(6);
    dlg.body()->addLayout(buttonRow(dlg, QObject::tr("OK"), QString()));
    dlg.exec();
}

QString getText(QWidget* parent, const QString& title, const QString& label,
                const QString& initial, bool* ok) {
    ChromeDialog dlg(parent, title);
    auto* lbl = new QLabel(label);
    lbl->setWordWrap(true);
    lbl->setMinimumWidth(340);
    auto* edit = new QLineEdit(initial);
    dlg.body()->addWidget(lbl);
    dlg.body()->addWidget(edit);
    dlg.body()->addSpacing(6);
    dlg.body()->addLayout(buttonRow(dlg, QObject::tr("OK"), QObject::tr("Cancel")));
    edit->setFocus();
    edit->selectAll();
    const bool accepted = (dlg.exec() == QDialog::Accepted);
    if (ok)
        *ok = accepted;
    return accepted ? edit->text() : QString();
}

QString getPassword(QWidget* parent, const QString& title, const QString& label,
                    bool* ok, const QString& okText) {
    ChromeDialog dlg(parent, title);
    auto* lbl = new QLabel(label);
    lbl->setWordWrap(true);
    lbl->setMinimumWidth(340);
    auto* edit = new QLineEdit;
    edit->setEchoMode(QLineEdit::Password);
    dlg.body()->addWidget(lbl);
    dlg.body()->addWidget(edit);
    dlg.body()->addSpacing(6);
    dlg.body()->addLayout(buttonRow(dlg,
                                    okText.isEmpty() ? QObject::tr("Connect") : okText,
                                    QObject::tr("Cancel")));
    edit->setFocus();
    const bool accepted = (dlg.exec() == QDialog::Accepted);
    if (ok)
        *ok = accepted;
    return accepted ? edit->text() : QString();
}

} // namespace cove::Dialogs
