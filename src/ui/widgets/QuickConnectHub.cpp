#include "ui/widgets/QuickConnectHub.hpp"

#include "core/utils/S3Providers.hpp"
#include "core/utils/ThemeManager.hpp"
#include "managers/BookmarkManager.hpp"
#include "ui/theme/IconProvider.hpp"

#include <QApplication>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

namespace cove {

bool QuickConnectHub::parseUrl(const QString& rawInput, ConnectionParams& out, bool& needsDialog) {
    QString input = rawInput.trimmed();
    if (input.isEmpty())
        return false;

    needsDialog = true;
    out = ConnectionParams{};

    QString normalized = input;
    if (!normalized.contains(QStringLiteral("://"))) {
        static const QStringList kDisallowedSchemes = {
            QStringLiteral("mailto:"), QStringLiteral("javascript:"),
            QStringLiteral("data:"), QStringLiteral("file:"),
            QStringLiteral("tel:"), QStringLiteral("about:")
        };
        for (const QString& bad : kDisallowedSchemes) {
            if (normalized.startsWith(bad, Qt::CaseInsensitive))
                return false;
        }
        normalized.prepend(QStringLiteral("sftp://"));
    }

    const QUrl url(normalized, QUrl::TolerantMode);
    if (!url.isValid() || url.host().isEmpty())
        return false;

    const QString scheme = url.scheme().toLower();
    if (scheme == QLatin1String("sftp") || scheme == QLatin1String("ssh")) {
        out.protocol = Protocol::SFTP;
    } else if (scheme == QLatin1String("scp")) {
        out.protocol = Protocol::SCP;
    } else if (scheme == QLatin1String("ftp")) {
        out.protocol = Protocol::FTP;
    } else if (scheme == QLatin1String("ftps")) {
        out.protocol = Protocol::FTPS;
    } else if (scheme == QLatin1String("s3")) {
        out.protocol = Protocol::S3;
    } else if (scheme == QLatin1String("webdav") || scheme == QLatin1String("http")) {
        out.protocol = Protocol::WebDAV;
    } else if (scheme == QLatin1String("webdavs") || scheme == QLatin1String("https")) {
        out.protocol = Protocol::WebDAVS;
    } else {
        return false;
    }

    if (out.protocol == Protocol::S3) {
        const QString host = url.host();
        const bool isEndpointHost =
            (detectS3Provider(host) != S3Provider::Custom) ||
            host.startsWith(QStringLiteral("s3."), Qt::CaseInsensitive) ||
            host.compare(QStringLiteral("localhost"), Qt::CaseInsensitive) == 0 ||
            url.port() != -1;

        if (isEndpointHost) {
            out.host = host;
            QString path = url.path();
            while (path.startsWith(QLatin1Char('/')))
                path.remove(0, 1);
            const qsizetype slash = path.indexOf(QLatin1Char('/'));
            if (slash < 0) {
                out.s3Bucket = path;
                out.remotePath = QStringLiteral("/");
            } else {
                out.s3Bucket = path.left(slash);
                out.remotePath = path.mid(slash);
            }
        } else {
            // Standard s3://bucket-name/prefix form (including dotted bucket names)
            out.host = QStringLiteral("s3.amazonaws.com");
            out.s3Bucket = host;
            out.remotePath = url.path().isEmpty() ? QStringLiteral("/") : url.path();
        }
        out.port = url.port(defaultPort(out.protocol));
        needsDialog = true; // S3 requires access/secret keys
        return true;
    }

    out.host = url.host();
    out.port = url.port(defaultPort(out.protocol));
    out.username = url.userName();
    out.password = url.password();
    out.remotePath = url.path();

    // Connect directly only if password was explicitly supplied in URL.
    needsDialog = out.password.isEmpty();
    return true;
}

QuickConnectHub::QuickConnectHub(QWidget* parent)
    : QWidget(parent)
{
    setupUi();
    connect(&BookmarkManager::instance(), &BookmarkManager::dataChanged,
            this, &QuickConnectHub::refreshBookmarks);
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged,
            this, [this](bool) { refreshBookmarks(); });
    refreshBookmarks();
}

void QuickConnectHub::setupUi() {
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);

    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->viewport()->setAutoFillBackground(false);
    outer->addWidget(scroll);

    auto* page = new QWidget(scroll);
    auto* pageLayout = new QVBoxLayout(page);
    pageLayout->setContentsMargins(32, 36, 32, 32);
    pageLayout->setSpacing(20);
    pageLayout->setAlignment(Qt::AlignHCenter | Qt::AlignTop);

    // Centered content column (responsive max width)
    auto* column = new QWidget(page);
    column->setMaximumWidth(620);
    column->setMinimumWidth(360);
    column->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* col = new QVBoxLayout(column);
    col->setContentsMargins(0, 0, 0, 0);
    col->setSpacing(18);

    // Header brand block
    auto* headRow = new QHBoxLayout;
    headRow->setSpacing(14);
    auto* logo = new QLabel(column);
    logo->setFixedSize(44, 44);
    logo->setPixmap(QApplication::windowIcon().pixmap(QSize(44, 44), devicePixelRatioF()));
    headRow->addWidget(logo, 0, Qt::AlignVCenter);

    auto* titleCol = new QVBoxLayout;
    titleCol->setSpacing(2);
    auto* heading = new QLabel(tr("Connect to a Server"), column);
    QFont hf = heading->font();
    if (hf.pointSize() > 0)
        hf.setPointSize(hf.pointSize() + 4);
    else if (hf.pixelSize() > 0)
        hf.setPixelSize(hf.pixelSize() + 5);
    hf.setWeight(QFont::DemiBold);
    heading->setFont(hf);
    auto* subtitle = new QLabel(tr("SFTP · SCP · FTP · FTPS · S3 · WebDAV"), column);
    subtitle->setObjectName(QStringLiteral("dimLabel"));
    titleCol->addWidget(heading);
    titleCol->addWidget(subtitle);
    headRow->addLayout(titleCol, 1);
    col->addLayout(headRow);

    // Quick-connect card
    auto* card = new QFrame(column);
    card->setObjectName(QStringLiteral("quickConnectCard"));
    auto* cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(16, 14, 16, 16);
    cardLayout->setSpacing(10);

    auto* qcLabel = new QLabel(tr("QUICK CONNECT"), card);
    qcLabel->setObjectName(QStringLiteral("sectionTitle"));
    cardLayout->addWidget(qcLabel);

    auto* inputRow = new QHBoxLayout;
    inputRow->setSpacing(8);
    urlEdit_ = new QLineEdit(card);
    urlEdit_->setPlaceholderText(tr("sftp://user@host:22/path or hostname"));
    urlEdit_->setClearButtonEnabled(true);
    connect(urlEdit_, &QLineEdit::returnPressed, this, &QuickConnectHub::onQuickConnect);

    auto* connectBtn = new QPushButton(tr("Connect"), card);
    connectBtn->setObjectName(QStringLiteral("primary"));
    connectBtn->setCursor(Qt::PointingHandCursor);
    connect(connectBtn, &QPushButton::clicked, this, &QuickConnectHub::onQuickConnect);

    auto* formBtn = new QPushButton(tr("Full Form…"), card);
    formBtn->setCursor(Qt::PointingHandCursor);
    connect(formBtn, &QPushButton::clicked, this, &QuickConnectHub::fullConnectionDialogRequested);

    inputRow->addWidget(urlEdit_, 1);
    inputRow->addWidget(connectBtn);
    inputRow->addWidget(formBtn);
    cardLayout->addLayout(inputRow);

    auto* hint = new QLabel(tr("Enter a server URL or hostname, or open the full connection dialog (Ctrl+O)."), card);
    hint->setObjectName(QStringLiteral("faintLabel"));
    hint->setWordWrap(true);
    cardLayout->addWidget(hint);

    col->addWidget(card);

    // Saved & Recent connections section
    auto* savedHeader = new QHBoxLayout;
    auto* savedTitle = new QLabel(tr("SAVED SERVERS"), column);
    savedTitle->setObjectName(QStringLiteral("sectionTitle"));
    savedHeader->addWidget(savedTitle);
    savedHeader->addStretch(1);

    auto* newBmBtn = new QPushButton(icons::themed(QStringLiteral("plus"), true), tr("New Bookmark"), column);
    newBmBtn->setObjectName(QStringLiteral("ghost"));
    newBmBtn->setCursor(Qt::PointingHandCursor);
    connect(newBmBtn, &QPushButton::clicked, this, &QuickConnectHub::newBookmarkRequested);

    auto* importBtn = new QPushButton(tr("Import…"), column);
    importBtn->setObjectName(QStringLiteral("ghost"));
    importBtn->setCursor(Qt::PointingHandCursor);
    connect(importBtn, &QPushButton::clicked, this, &QuickConnectHub::importBookmarksRequested);

    savedHeader->addWidget(newBmBtn);
    savedHeader->addWidget(importBtn);
    col->addLayout(savedHeader);

    bookmarksContainer_ = new QWidget(column);
    bookmarksListLayout_ = new QVBoxLayout(bookmarksContainer_);
    bookmarksListLayout_->setContentsMargins(0, 0, 0, 0);
    bookmarksListLayout_->setSpacing(6);
    col->addWidget(bookmarksContainer_);

    col->addStretch(1);
    pageLayout->addWidget(column);
    pageLayout->addStretch(1);
    scroll->setWidget(page);
}

void QuickConnectHub::focusInput() {
    urlEdit_->setFocus();
    urlEdit_->selectAll();
}

void QuickConnectHub::onQuickConnect() {
    const QString text = urlEdit_->text().trimmed();
    if (text.isEmpty()) {
        Q_EMIT fullConnectionDialogRequested();
        return;
    }

    ConnectionParams params;
    bool needsDialog = true;
    if (parseUrl(text, params, needsDialog)) {
        Q_EMIT quickConnectRequested(params, needsDialog);
    } else {
        Q_EMIT fullConnectionDialogRequested();
    }
}

void QuickConnectHub::refreshBookmarks() {
    while (QLayoutItem* item = bookmarksListLayout_->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->hide();
            w->deleteLater();
        }
        delete item;
    }

    // The hub lists servers to connect to; local-folder bookmarks live in the sidebar only.
    std::vector<Bookmark> bookmarks = BookmarkManager::instance().bookmarks();
    bookmarks.erase(std::remove_if(bookmarks.begin(), bookmarks.end(),
                                   [](const Bookmark& b) { return b.isLocalFolder(); }),
                    bookmarks.end());
    if (bookmarks.empty()) {
        auto* emptyCard = new QFrame(bookmarksContainer_);
        emptyCard->setObjectName(QStringLiteral("quickConnectCard"));
        auto* el = new QVBoxLayout(emptyCard);
        el->setContentsMargins(20, 22, 20, 22);
        el->setSpacing(6);

        auto* msg = new QLabel(tr("No saved servers yet"), emptyCard);
        QFont f = msg->font();
        f.setWeight(QFont::DemiBold);
        msg->setFont(f);
        msg->setAlignment(Qt::AlignCenter);

        auto* sub = new QLabel(tr("Save frequent SFTP, S3, FTPS, or WebDAV connections as bookmarks, or import your existing FileZilla sites."), emptyCard);
        sub->setObjectName(QStringLiteral("dimLabel"));
        sub->setWordWrap(true);
        sub->setAlignment(Qt::AlignCenter);

        el->addWidget(msg);
        el->addWidget(sub);
        bookmarksListLayout_->addWidget(emptyCard);
        return;
    }

    // Sort most recently used first, then alphabetically
    std::sort(bookmarks.begin(), bookmarks.end(), [](const Bookmark& a, const Bookmark& b) {
        if (a.lastUsed().isValid() != b.lastUsed().isValid())
            return a.lastUsed().isValid();
        if (a.lastUsed().isValid() && b.lastUsed().isValid() && a.lastUsed() != b.lastUsed())
            return a.lastUsed() > b.lastUsed();
        return a.displayName().compare(b.displayName(), Qt::CaseInsensitive) < 0;
    });

    const ThemeTokens& t = ThemeManager::instance().tokens();
    const int limit = std::min<int>(static_cast<int>(bookmarks.size()), 12);
    for (int i = 0; i < limit; ++i) {
        const Bookmark bm = bookmarks[static_cast<size_t>(i)];

        auto* rowCard = new QFrame(bookmarksContainer_);
        rowCard->setObjectName(QStringLiteral("quickConnectCard"));
        auto* row = new QHBoxLayout(rowCard);
        row->setContentsMargins(12, 9, 12, 9);
        row->setSpacing(10);

        // Protocol badge
        const QColor pColor = ThemeManager::protocolColor(bm.protocol(), t.dark);
        QColor pBg = pColor;
        pBg.setAlpha(t.dark ? 45 : 26);
        auto* badge = new QLabel(protocolToString(bm.protocol()).toUpper(), rowCard);
        badge->setFixedWidth(68);
        badge->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        badge->setAlignment(Qt::AlignCenter);
        badge->setStyleSheet(QStringLiteral(
            "QLabel { color: %1; background: rgba(%2,%3,%4,%5); border-radius: 5px; "
            "padding: 3px 6px; font-weight: 700; font-size: 10px; }")
            .arg(pColor.name())
            .arg(pBg.red()).arg(pBg.green()).arg(pBg.blue()).arg(pBg.alphaF(), 0, 'f', 3));
        row->addWidget(badge, 0, Qt::AlignVCenter);

        auto* info = new QVBoxLayout;
        info->setSpacing(1);
        auto* nameLbl = new QLabel(bm.displayName(), rowCard);
        QFont nf = nameLbl->font();
        nf.setWeight(QFont::DemiBold);
        nameLbl->setFont(nf);

        QString detail = bm.host();
        if (detail.isEmpty() && bm.protocol() == Protocol::S3) {
            detail = bm.s3Bucket().isEmpty() ? QStringLiteral("All S3 Buckets") : bm.s3Bucket();
        } else {
            if (!bm.username().isEmpty())
                detail.prepend(bm.username() + QLatin1Char('@'));
            if (bm.port() != defaultPort(bm.protocol()))
                detail += QLatin1Char(':') + QString::number(bm.port());
        }
        auto* hostLbl = new QLabel(detail, rowCard);
        hostLbl->setObjectName(QStringLiteral("dimLabel"));

        info->addWidget(nameLbl);
        info->addWidget(hostLbl);
        row->addLayout(info, 1);

        auto* openBtn = new QPushButton(tr("Connect"), rowCard);
        openBtn->setCursor(Qt::PointingHandCursor);
        connect(openBtn, &QPushButton::clicked, this, [this, bm]() {
            Q_EMIT bookmarkConnectRequested(bm);
        });
        row->addWidget(openBtn);

        bookmarksListLayout_->addWidget(rowCard);
    }
}

} // namespace cove
