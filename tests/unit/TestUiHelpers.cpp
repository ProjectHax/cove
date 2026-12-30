#include <QtTest>

#include "core/Types.hpp"
#include "core/config/SessionStore.hpp"
#include "core/models/Connection.hpp"
#include "core/utils/MimeType.hpp"
#include "ui/models/FileSortFilterProxyModel.hpp"
#include "ui/widgets/QuickConnectHub.hpp"

#include <QDateTime>
#include <QStandardItemModel>
#include <QTemporaryDir>

using namespace cove;

namespace {
constexpr int kNameRole = Qt::UserRole + 1;
constexpr int kTypeRole = Qt::UserRole + 3;
constexpr int kSizeRole = Qt::UserRole + 4;
constexpr int kPermissionsRole = Qt::UserRole + 5;
constexpr int kModifiedTimeRole = Qt::UserRole + 6;
} // namespace

class TestUiHelpers : public QObject {
    Q_OBJECT

private Q_SLOTS:
    void testProxyDirectoriesFirstAndSorting() {
        QStandardItemModel src(0, 4);

        auto addRow = [&](const QString& name, FileType type, qlonglong size,
                          const QString& perms, const QDateTime& mtime) {
            QList<QStandardItem*> row;
            for (int c = 0; c < 4; ++c)
                row.append(new QStandardItem);
            row[0]->setText(name);
            row[0]->setData(name, kNameRole);
            row[0]->setData(static_cast<int>(type), kTypeRole);
            row[0]->setData(size, kSizeRole);
            row[0]->setData(perms, kPermissionsRole);
            row[0]->setData(mtime, kModifiedTimeRole);
            src.appendRow(row);
        };

        const QDateTime t1 = QDateTime::fromSecsSinceEpoch(1700000100);
        const QDateTime t2 = QDateTime::fromSecsSinceEpoch(1700000500);
        const QDateTime t3 = QDateTime::fromSecsSinceEpoch(1700000900);

        addRow(QStringLiteral("zeta.txt"), FileType::File, 100, QStringLiteral("rw-r--r--"), t2);
        addRow(QStringLiteral("beta_dir"), FileType::Directory, 0, QStringLiteral("rwxr-xr-x"), t1);
        addRow(QStringLiteral("alpha.bin"), FileType::File, 50000, QStringLiteral("rw-r--r--"), t3);
        addRow(QStringLiteral("alpha_dir"), FileType::Directory, 0, QStringLiteral("rwxr-xr-x"), t2);

        FileSortFilterProxyModel proxy;
        proxy.setSourceModel(&src);

        // Name ascending: directories first (alpha_dir, beta_dir), then files (alpha.bin, zeta.txt)
        proxy.sort(0, Qt::AscendingOrder);
        QCOMPARE(proxy.rowCount(), 4);
        QCOMPARE(proxy.index(0, 0).data().toString(), QStringLiteral("alpha_dir"));
        QCOMPARE(proxy.index(1, 0).data().toString(), QStringLiteral("beta_dir"));
        QCOMPARE(proxy.index(2, 0).data().toString(), QStringLiteral("alpha.bin"));
        QCOMPARE(proxy.index(3, 0).data().toString(), QStringLiteral("zeta.txt"));

        // Size descending: directories still stay at top, then largest file first
        proxy.sort(1, Qt::DescendingOrder);
        QCOMPARE(proxy.index(0, 0).data(kTypeRole).toInt(), static_cast<int>(FileType::Directory));
        QCOMPARE(proxy.index(1, 0).data(kTypeRole).toInt(), static_cast<int>(FileType::Directory));
        QCOMPARE(proxy.index(2, 0).data().toString(), QStringLiteral("alpha.bin"));
        QCOMPARE(proxy.index(3, 0).data().toString(), QStringLiteral("zeta.txt"));

        // Live case-insensitive filter
        proxy.setFilterText(QStringLiteral("ALPHA"));
        QCOMPARE(proxy.rowCount(), 2);
        proxy.setFilterText(QString());
        QCOMPARE(proxy.rowCount(), 4);
    }

    void testQuickConnectUrlParsing() {
        ConnectionParams p;
        bool needsDialog = false;

        // Full SFTP URL with user, custom port, and path
        QVERIFY(QuickConnectHub::parseUrl(QStringLiteral("sftp://deploy@prod.example.com:2222/var/www"), p, needsDialog));
        QCOMPARE(p.protocol, Protocol::SFTP);
        QCOMPARE(p.username, QStringLiteral("deploy"));
        QCOMPARE(p.host, QStringLiteral("prod.example.com"));
        QCOMPARE(p.port, 2222);
        QCOMPARE(p.remotePath, QStringLiteral("/var/www"));
        QVERIFY(needsDialog);

        // Bare hostname defaults to SFTP:22
        QVERIFY(QuickConnectHub::parseUrl(QStringLiteral("10.0.0.15"), p, needsDialog));
        QCOMPARE(p.protocol, Protocol::SFTP);
        QCOMPARE(p.host, QStringLiteral("10.0.0.15"));
        QCOMPARE(p.port, 22);

        // URL with inline password skips dialog
        QVERIFY(QuickConnectHub::parseUrl(QStringLiteral("ftps://alice:secret@files.example.org/pub"), p, needsDialog));
        QCOMPARE(p.protocol, Protocol::FTPS);
        QCOMPARE(p.username, QStringLiteral("alice"));
        QCOMPARE(p.password, QStringLiteral("secret"));
        QCOMPARE(p.host, QStringLiteral("files.example.org"));
        QCOMPARE(p.port, 990);
        QCOMPARE(p.remotePath, QStringLiteral("/pub"));
        QVERIFY(!needsDialog);

        // S3 bucket URL (simple + dotted bucket + prefix preserved)
        QVERIFY(QuickConnectHub::parseUrl(QStringLiteral("s3://my-assets-bucket"), p, needsDialog));
        QCOMPARE(p.protocol, Protocol::S3);
        QCOMPARE(p.host, QStringLiteral("s3.amazonaws.com"));
        QCOMPARE(p.s3Bucket, QStringLiteral("my-assets-bucket"));
        QVERIFY(needsDialog);

        QVERIFY(QuickConnectHub::parseUrl(QStringLiteral("s3://my.dotted.bucket/logs/2026"), p, needsDialog));
        QCOMPARE(p.protocol, Protocol::S3);
        QCOMPARE(p.s3Bucket, QStringLiteral("my.dotted.bucket"));
        QCOMPARE(p.remotePath, QStringLiteral("/logs/2026"));

        QVERIFY(QuickConnectHub::parseUrl(QStringLiteral("s3://s3.us-west-2.amazonaws.com/corp-bucket/sub"), p, needsDialog));
        QCOMPARE(p.protocol, Protocol::S3);
        QCOMPARE(p.host, QStringLiteral("s3.us-west-2.amazonaws.com"));
        QCOMPARE(p.s3Bucket, QStringLiteral("corp-bucket"));
        QCOMPARE(p.remotePath, QStringLiteral("/sub"));

        // Unknown / unsafe schemes rejected
        QVERIFY(!QuickConnectHub::parseUrl(QStringLiteral("mailto:user@example.com"), p, needsDialog));
        QVERIFY(!QuickConnectHub::parseUrl(QStringLiteral("foo://example.com/bar"), p, needsDialog));

        // Empty fails cleanly
        QVERIFY(!QuickConnectHub::parseUrl(QStringLiteral("   "), p, needsDialog));
    }

    void testConnectionDisplayName() {
        ConnectionParams params;
        params.protocol = Protocol::S3;
        params.host = QStringLiteral("account123.r2.cloudflarestorage.com");
        params.port = 443;

        // Without bookmark label: falls back to endpoint
        Connection unlabeled(params);
        QVERIFY(unlabeled.label().isEmpty());
        QCOMPARE(unlabeled.displayName(), QStringLiteral("account123.r2.cloudflarestorage.com"));
        QCOMPARE(unlabeled.endpointDisplayName(), QStringLiteral("account123.r2.cloudflarestorage.com"));

        // With bookmark label: displayName uses the bookmark name, endpointDisplayName keeps the host
        params.label = QStringLiteral("  Media Assets R2  ");
        Connection labeled(params);
        QCOMPARE(labeled.label(), QStringLiteral("Media Assets R2"));
        QCOMPARE(labeled.displayName(), QStringLiteral("Media Assets R2"));
        QCOMPARE(labeled.endpointDisplayName(), QStringLiteral("account123.r2.cloudflarestorage.com"));
    }

    void testMimeTypeDetection() {
        QCOMPARE(mimeTypeForFileName(QStringLiteral("index.html")), QStringLiteral("text/html; charset=utf-8"));
        QCOMPARE(mimeTypeForFileName(QStringLiteral("INDEX.HTM")), QStringLiteral("text/html; charset=utf-8"));
        QCOMPARE(mimeTypeForFileName(QStringLiteral("styles/main.css")), QStringLiteral("text/css; charset=utf-8"));
        QCOMPARE(mimeTypeForFileName(QStringLiteral("bundle.js")), QStringLiteral("text/javascript; charset=utf-8"));
        QCOMPARE(mimeTypeForFileName(QStringLiteral("module.mjs")), QStringLiteral("text/javascript; charset=utf-8"));
        QCOMPARE(mimeTypeForFileName(QStringLiteral("data.json")), QStringLiteral("application/json; charset=utf-8"));
        QCOMPARE(mimeTypeForFileName(QStringLiteral("logo.svg")), QStringLiteral("image/svg+xml"));
        QCOMPARE(mimeTypeForFileName(QStringLiteral("photo.webp")), QStringLiteral("image/webp"));
        QCOMPARE(mimeTypeForFileName(QStringLiteral("font.woff2")), QStringLiteral("font/woff2"));
        QCOMPARE(mimeTypeForFileName(QStringLiteral("app.wasm")), QStringLiteral("application/wasm"));
        QCOMPARE(mimeTypeForFileName(QStringLiteral("noext")), QStringLiteral("application/octet-stream"));
        QCOMPARE(mimeTypeForUpload(QStringLiteral("/site/index"), QStringLiteral("/tmp/page.html")),
                 QStringLiteral("text/html; charset=utf-8"));
        QCOMPARE(mimeTypeForUpload(QStringLiteral("/site/index.html"), QStringLiteral("/tmp/tmpfile")),
                 QStringLiteral("text/html; charset=utf-8"));
    }

    void testSessionStorePersistence() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString filePath = dir.filePath(QStringLiteral("session.json"));

        const BookmarkId bm1 = BookmarkId::createUuid();
        const BookmarkId bm2 = BookmarkId::createUuid();
        const QString ep1 = SessionStore::endpointKey(
            Protocol::S3, QStringLiteral("acct.r2.cloudflarestorage.com"), 443, QString(), QStringLiteral("site"));
        const QString ep2 = SessionStore::endpointKey(
            Protocol::SFTP, QStringLiteral("web.example.com"), 22, QStringLiteral("deploy"), QString());

        SessionStore writer;
        writer.setLocalPath(QStringLiteral("/tmp/local-site"));
        writer.rememberRemotePath(bm1, ep1, QStringLiteral("/dist/assets"));
        writer.rememberRemotePath(bm2, ep2, QStringLiteral("/var/www/html"));
        writer.setOpenTabs({
            { bm1, QStringLiteral("/dist/assets") },
            { bm1, QStringLiteral("/dist/blog") },
            { bm2, QStringLiteral("/var/www/html") },
        }, 1);
        QVERIFY(writer.saveToFile(filePath));

        SessionStore reader;
        QVERIFY(reader.loadFromFile(filePath));
        QCOMPARE(reader.localPath(), QStringLiteral("/tmp/local-site"));
        QCOMPARE(reader.lastRemotePath(bm1, ep1), QStringLiteral("/dist/assets"));
        QCOMPARE(reader.lastRemotePath(BookmarkId{}, ep2), QStringLiteral("/var/www/html"));
        QCOMPARE(reader.openTabs().size(), 3);
        QCOMPARE(reader.openTabs()[0].bookmarkId, bm1);
        QCOMPARE(reader.openTabs()[0].remotePath, QStringLiteral("/dist/assets"));
        QCOMPARE(reader.openTabs()[1].remotePath, QStringLiteral("/dist/blog"));
        QCOMPARE(reader.openTabs()[2].bookmarkId, bm2);
        QCOMPARE(reader.activeTabIndex(), 1);

        // Clearing bookmark path clears both bookmark key and endpoint key
        Bookmark bmObj(QStringLiteral("Site"), Protocol::S3, QStringLiteral("acct.r2.cloudflarestorage.com"));
        bmObj.setId(bm1);
        bmObj.setPort(443);
        bmObj.setS3Bucket(QStringLiteral("site"));
        reader.clearBookmarkRemotePath(bmObj);
        QCOMPARE(reader.lastRemotePath(bm1, ep1), QString());
    }
};

QTEST_MAIN(TestUiHelpers)
#include "TestUiHelpers.moc"
