#include "ui/widgets/AboutDialog.hpp"

#include "core/Types.hpp"
#include "core/utils/ThemeManager.hpp"

#include <QApplication>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace cove {

AboutDialog::AboutDialog(QWidget* parent)
    : ChromeDialog(parent, tr("About Cove"))
{
    QVBoxLayout* v = body();

    auto* head = new QHBoxLayout;
    head->setSpacing(14);

    auto* icon = new QLabel(this);
    icon->setPixmap(QApplication::windowIcon().pixmap(QSize(56, 56), devicePixelRatioF()));
    icon->setAlignment(Qt::AlignTop);
    head->addWidget(icon);

    auto* title = new QLabel(
        tr("<span style='font-size:x-large; font-weight:600'>Cove</span><br>"
           "Version %1<br>Multi-Protocol File Transfer Client")
            .arg(QApplication::applicationVersion()),
        this);
    head->addWidget(title, 1);
    v->addLayout(head);

    // Protocol badges strip
    auto* badges = new QHBoxLayout;
    badges->setSpacing(6);
    const ThemeTokens& t = ThemeManager::instance().tokens();
    for (Protocol p : {Protocol::SFTP, Protocol::SCP, Protocol::FTP, Protocol::FTPS, Protocol::S3, Protocol::WebDAV}) {
        const QColor c = ThemeManager::protocolColor(p, t.dark);
        QColor bg = c;
        bg.setAlpha(t.dark ? 45 : 26);
        auto* lbl = new QLabel(protocolToString(p).toUpper(), this);
        lbl->setStyleSheet(QStringLiteral(
            "QLabel { color: %1; background: rgba(%2,%3,%4,%5); border-radius: 4px; "
            "padding: 2px 8px; font-weight: 700; font-size: 10px; }")
            .arg(c.name()).arg(bg.red()).arg(bg.green()).arg(bg.blue()).arg(bg.alphaF(), 0, 'f', 3));
        badges->addWidget(lbl);
    }
    badges->addStretch(1);
    v->addLayout(badges);

    auto* notice = new QLabel(
        tr("Copyright © 2026 ProjectHax LLC.<br>"
           "Released under the GNU General Public License v3.0 (GPLv3). Built with Qt, libssh2, libcurl, OpenSSL, and QtKeychain."),
        this);
    notice->setWordWrap(true);
    v->addWidget(notice);

    auto* qtInfo = new QLabel(
        tr("Qt %1 (built with %2)").arg(QString::fromLatin1(qVersion()), QStringLiteral(QT_VERSION_STR)),
        this);
    qtInfo->setObjectName(QStringLiteral("dimLabel"));
    v->addWidget(qtInfo);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    buttons->button(QDialogButtonBox::Close)->setObjectName(QStringLiteral("primary"));
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    v->addWidget(buttons);

    setMinimumWidth(440);
}

} // namespace cove
