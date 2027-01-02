#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeData>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "core/Result.hpp"
#include "core/S3Acl.hpp"
#include "core/Types.hpp"
#include "core/models/Bookmark.hpp"
#include "core/models/TransferItem.hpp"
#include "core/utils/S3Providers.hpp"
#include "core/utils/SafePath.hpp"
#include "managers/BookmarkManager.hpp"
#include "transfer/TransferQueue.hpp"
#include "ui/models/BookmarkModel.hpp"

#include <algorithm>
#include <iterator>
#include <limits>
#include <memory>
#include <vector>

using namespace cove;

class TestAuditRegressions : public QObject {
    Q_OBJECT

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(tempEnv_.isValid());
        qputenv("XDG_CONFIG_HOME", tempEnv_.filePath(QStringLiteral("config")).toUtf8());
        qputenv("XDG_DATA_HOME", tempEnv_.filePath(QStringLiteral("data")).toUtf8());
        qputenv("XDG_CACHE_HOME", tempEnv_.filePath(QStringLiteral("cache")).toUtf8());
    }

    void testS3AclParsingRoundTripAndMalformedXml() {
        const QByteArray validXml =
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<AccessControlPolicy xmlns=\"http://s3.amazonaws.com/doc/2006-03-01/\">\n"
            "  <Owner>\n"
            "    <ID>owner-123</ID>\n"
            "    <DisplayName>Alice</DisplayName>\n"
            "  </Owner>\n"
            "  <AccessControlList>\n"
            "    <Grant>\n"
            "      <Grantee xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\" xsi:type=\"CanonicalUser\">\n"
            "        <ID>owner-123</ID>\n"
            "        <DisplayName>Alice</DisplayName>\n"
            "      </Grantee>\n"
            "      <Permission>FULL_CONTROL</Permission>\n"
            "    </Grant>\n"
            "    <Grant>\n"
            "      <Grantee xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\" xsi:type=\"Group\">\n"
            "        <URI>http://acs.amazonaws.com/groups/s3/LogDelivery</URI>\n"
            "      </Grantee>\n"
            "      <Permission>WRITE</Permission>\n"
            "    </Grant>\n"
            "    <Grant>\n"
            "      <Grantee xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\" xsi:type=\"AmazonCustomerByEmail\">\n"
            "        <EmailAddress>bob@example.com</EmailAddress>\n"
            "      </Grantee>\n"
            "      <Permission>READ</Permission>\n"
            "    </Grant>\n"
            "  </AccessControlList>\n"
            "</AccessControlPolicy>";

        const S3Acl parsed = parseS3AclResponse(validXml);
        QCOMPARE(parsed.owner.id, QStringLiteral("owner-123"));
        QCOMPARE(parsed.owner.displayName, QStringLiteral("Alice"));
        QCOMPARE(parsed.grants.size(), 3);

        // Verify unknown Group URI (LogDelivery) and Email grantee round-trip cleanly
        QCOMPARE(parsed.grants[1].grantee.type, S3GranteeType::Group);
        QCOMPARE(parsed.grants[1].grantee.group, S3Group::None);
        QCOMPARE(parsed.grants[1].grantee.id, QStringLiteral("http://acs.amazonaws.com/groups/s3/LogDelivery"));

        QCOMPARE(parsed.grants[2].grantee.type, S3GranteeType::Email);
        QCOMPARE(parsed.grants[2].grantee.id, QStringLiteral("bob@example.com"));

        const QByteArray serialized = serializeS3Acl(parsed);
        const S3Acl reparsed = parseS3AclResponse(serialized);
        QCOMPARE(reparsed, parsed);

        // Truncated / malformed XML must terminate promptly (no infinite loop!)
        const QByteArray truncated1 = "<AccessControlPolicy><Owner><ID>abc";
        const S3Acl res1 = parseS3AclResponse(truncated1);
        QVERIFY(res1.grants.isEmpty());

        const QByteArray truncated2 =
            "<AccessControlPolicy><AccessControlList><Grant><Grantee xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\" xsi:type=\"Group\"><URI>foo";
        const S3Acl res2 = parseS3AclResponse(truncated2);
        QVERIFY(res2.grants.isEmpty());
    }

    void testTransferItemEdgeCases() {
        TransferItem item(QStringLiteral("/tmp/out.bin"), QStringLiteral("/remote/dir/file.bin/"),
                          TransferDirection::Download, QUuid::createUuid());

        // Trailing slash stripped from filename
        QCOMPARE(item.fileName(), QStringLiteral("file.bin"));

        // 0-byte completed file reports 100%, pending reports 0%
        item.setTotalBytes(0);
        item.setStatus(TransferStatus::Pending);
        QCOMPARE(item.progress(), 0.0);
        item.setStatus(TransferStatus::Completed);
        QCOMPARE(item.progress(), 100.0);

        // Progress clamped to [0, 100]
        item.setStatus(TransferStatus::InProgress);
        item.setTotalBytes(100);
        item.setTransferredBytes(250);
        QCOMPARE(item.progress(), 100.0);
        item.setTransferredBytes(-10);
        QCOMPARE(item.progress(), 0.0);

        // Huge ETA clamped to INT_MAX without signed integer overflow
        item.setTotalBytes(1000000000000LL);
        item.setTransferredBytes(0);
        item.setSpeed(1e-9);
        QCOMPARE(item.remainingSeconds(), std::numeric_limits<int>::max());
    }

    void testProtocolAndS3ProviderParsing() {
        QCOMPARE(protocolFromString(QStringLiteral("SFTP")), Protocol::SFTP);
        QCOMPARE(protocolFromString(QStringLiteral("  WebDAVS ")), Protocol::WebDAVS);
        QCOMPARE(protocolFromString(QStringLiteral("FtPs")), Protocol::FTPS);
        QCOMPARE(protocolFromString(QStringLiteral("S3")), Protocol::S3);

        QCOMPARE(detectS3Provider(QStringLiteral("S3.US-EAST-1.AMAZONAWS.COM:443")), S3Provider::AWS);
        QCOMPARE(detectS3Provider(QStringLiteral("https://s3.us-west-004.backblazeb2.com/")), S3Provider::BackblazeB2);
        QCOMPARE(detectS3Provider(QStringLiteral("s3.eu-central-1.wasabisys.com:443")), S3Provider::Wasabi);
        QCOMPARE(detectS3Provider(QStringLiteral("nyc3.digitaloceanspaces.com")), S3Provider::DigitalOceanSpaces);
        QCOMPARE(detectS3Provider(QStringLiteral("acct.r2.cloudflarestorage.com")), S3Provider::CloudflareR2);
        QCOMPARE(detectS3Provider(QStringLiteral("fsn1.your-objectstorage.com")), S3Provider::Hetzner);
        QCOMPARE(detectS3Provider(QStringLiteral("us-east-1.linodeobjects.com")), S3Provider::Linode);
        QCOMPARE(detectS3Provider(QStringLiteral("ewr1.vultrobjects.com")), S3Provider::Vultr);
        QCOMPARE(detectS3Provider(QStringLiteral("s3.fr-par.scw.cloud")), S3Provider::Scaleway);
        QCOMPARE(detectS3Provider(QStringLiteral("s3.gra.io.cloud.ovh.net")), S3Provider::OVHcloud);
        QCOMPARE(detectS3Provider(QStringLiteral("storage.googleapis.com")), S3Provider::GoogleCloud);
        QCOMPARE(detectS3Provider(QStringLiteral("fly.storage.tigris.dev")), S3Provider::Tigris);
        QCOMPARE(detectS3Provider(QStringLiteral("gateway.storjshare.io")), S3Provider::Storj);
        QCOMPARE(detectS3Provider(QStringLiteral("localhost:9000")), S3Provider::Custom);
    }

    void testPathTraversalProtection() {
        const QString base = tempEnv_.filePath(QStringLiteral("downloads"));
        QVERIFY(QDir().mkpath(base));

        const QString safe = safeLocalJoin(base, QStringLiteral("report.pdf"));
        QVERIFY(!safe.isEmpty());
        QVERIFY(safe.endsWith(QStringLiteral("/report.pdf")));

        // Reject traversal, nested paths, dots, empty, NUL bytes
        QVERIFY(safeLocalJoin(base, QStringLiteral("../escape.txt")).isEmpty());
        QVERIFY(safeLocalJoin(base, QStringLiteral("../../etc/passwd")).isEmpty());
        QVERIFY(safeLocalJoin(base, QStringLiteral("sub/file.txt")).isEmpty());
        QVERIFY(safeLocalJoin(base, QStringLiteral("sub\\file.txt")).isEmpty());
        QVERIFY(safeLocalJoin(base, QStringLiteral(".")).isEmpty());
        QVERIFY(safeLocalJoin(base, QStringLiteral("..")).isEmpty());
        QVERIFY(safeLocalJoin(base, QString()).isEmpty());
        QVERIFY(safeLocalJoin(base, QStringLiteral("bad") + QChar(0) + QStringLiteral("name")).isEmpty());
    }

    void testTransferQueueRegressions() {
        TransferQueue queue;
        const ConnectionId connA = QUuid::createUuid();
        const ConnectionId connB = QUuid::createUuid();

        TransferItem item(QStringLiteral("/tmp/a"), QStringLiteral("/a"),
                          TransferDirection::Download, connA);
        QVERIFY(queue.enqueue(item));
        // Duplicate TransferId must be rejected
        QVERIFY(!queue.enqueue(item));
        QCOMPARE(queue.size(), 1);

        auto dequeued = queue.dequeue();
        QVERIFY(dequeued.has_value());
        QCOMPARE(dequeued->status(), TransferStatus::InProgress);

        queue.updateProgress(item.id(), 512, 1024, 2048.5);
        auto found = queue.find(item.id());
        QVERIFY(found.has_value());
        QCOMPARE(found->transferredBytes(), 512);
        QCOMPARE(found->totalBytes(), 1024);
        QCOMPARE(found->speed(), 2048.5);

        queue.setFailed(item.id(), QStringLiteral("network timeout"));
        found = queue.find(item.id());
        QCOMPARE(found->status(), TransferStatus::Failed);
        QCOMPARE(found->errorMessage(), QStringLiteral("network timeout"));
        QCOMPARE(found->speed(), 0.0);

        QVERIFY(queue.markForRetry(item.id()));
        found = queue.find(item.id());
        QCOMPARE(found->status(), TransferStatus::Pending);
        QCOMPARE(found->retryCount(), 1);
        QVERIFY(found->errorMessage().isEmpty());

        QCOMPARE(queue.idsByConnection(connA).size(), static_cast<size_t>(1));
        QCOMPARE(queue.idsByConnection(connB).size(), static_cast<size_t>(0));
    }

    void testBookmarkModelCrashAndNestedFolders() {
        BookmarkModel model;

        BookmarkFolder parentFolder(QStringLiteral("Work"));
        BookmarkFolder childFolder(QStringLiteral("Prod"));
        childFolder.setParentId(parentFolder.id().toString());
        Bookmark bm(QStringLiteral("API"), Protocol::SFTP, QStringLiteral("api.example.com"));
        bm.setFolderId(childFolder.id().toString());

        model.setBookmarksAndFolders({bm}, {parentFolder, childFolder});

        // Root has 1 folder ("Work")
        QCOMPARE(model.rowCount(), 1);
        const QModelIndex workIdx = model.index(0, 0);
        QVERIFY(workIdx.isValid());
        QCOMPARE(workIdx.data().toString(), QStringLiteral("Work"));

        // Out-of-bounds column index must be invalid
        QVERIFY(!model.index(0, 1).isValid());

        // Nested child folder ("Prod") -> bookmark ("API")
        QCOMPARE(model.rowCount(workIdx), 1);
        const QModelIndex prodIdx = model.index(0, 0, workIdx);
        QVERIFY(prodIdx.isValid());
        QCOMPARE(prodIdx.data().toString(), QStringLiteral("Prod"));
        QCOMPARE(model.rowCount(prodIdx), 1);
        const QModelIndex bmIdx = model.index(0, 0, prodIdx);
        QVERIFY(bmIdx.isValid());
        QCOMPARE(bmIdx.data().toString(), QStringLiteral("API"));

        // Invalid index in mimeData must NOT crash (previously OOB bookmarks_[-1])
        std::unique_ptr<QMimeData> badMime(model.mimeData({QModelIndex()}));
        QVERIFY(badMime == nullptr);

        // Null mimeData in dropMimeData must NOT crash
        QVERIFY(!model.dropMimeData(nullptr, Qt::MoveAction, 0, 0, QModelIndex()));

        // Cycle prevention: dropping parent folder into its own descendant must be rejected
        std::unique_ptr<QMimeData> workMime(model.mimeData({workIdx}));
        QVERIFY(workMime != nullptr);
        QVERIFY(!model.dropMimeData(workMime.get(), Qt::MoveAction, 0, 0, prodIdx));

        // Moving bookmark out to root succeeds and emits bookmarkMoved
        QSignalSpy moveSpy(&model, &BookmarkModel::bookmarkMoved);
        std::unique_ptr<QMimeData> bmMime(model.mimeData({bmIdx}));
        QVERIFY(bmMime != nullptr);
        QVERIFY(model.dropMimeData(bmMime.get(), Qt::MoveAction, 0, 0, QModelIndex()));
        QCOMPARE(moveSpy.count(), 1);
        QCOMPARE(moveSpy.at(0).at(0).value<BookmarkId>(), bm.id());
        QCOMPARE(moveSpy.at(0).at(1).toString(), QString());
    }

    void testBookmarkManagerFileZillaAndNoPlaintextSecrets() {
        // Test FileZilla RemoteDir length-prefixed decoding (including spaces in folder names)
        QCOMPARE(BookmarkManager::decodeFileZillaRemoteDir(QStringLiteral("1 0 3 var 10 My Folders 4 html")),
                 QStringLiteral("/var/My Folders/html"));
        QCOMPARE(BookmarkManager::decodeFileZillaRemoteDir(QStringLiteral("1 0")),
                 QStringLiteral("/"));
        QCOMPARE(BookmarkManager::decodeFileZillaRemoteDir(QStringLiteral("/plain/path")),
                 QStringLiteral("/plain/path"));

        // Write FileZilla XML with Protocol=4 (FTPS), nested elements, invalid port
        const QString fzPath = tempEnv_.filePath(QStringLiteral("sitemanager.xml"));
        QFile fzFile(fzPath);
        QVERIFY(fzFile.open(QIODevice::WriteOnly));
        fzFile.write(
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<FileZilla3>\n"
            "  <Servers>\n"
            "    <Server>\n"
            "      <Host>ftps.example.org</Host>\n"
            "      <Port>99999</Port>\n"
            "      <Protocol>4</Protocol>\n"
            "      <Logontype>2</Logontype>\n"
            "      <User>alice</User>\n"
            "      <Name>TLS Site</Name>\n"
            "      <EncodingType><Nested>Auto</Nested></EncodingType>\n"
            "      <RemoteDir>1 0 3 pub 6 upload</RemoteDir>\n"
            "    </Server>\n"
            "  </Servers>\n"
            "</FileZilla3>");
        fzFile.close();

        BookmarkManager& mgr = BookmarkManager::instance();
        auto res = mgr.importFromFileZilla(fzPath);
        QVERIFY2(res.isOk(), res.isError() ? qPrintable(res.error().message) : "");

        auto imported = mgr.findByName(QStringLiteral("TLS Site"));
        QVERIFY(imported.has_value());
        QCOMPARE(imported->protocol(), Protocol::FTPS);
        QCOMPARE(imported->port(), defaultPort(Protocol::FTPS));
        QCOMPARE(imported->remotePath(), QStringLiteral("/pub/upload"));

        // Verify exported JSON never writes plaintext password or s3SecretKey
        Bookmark secretBm(QStringLiteral("SecretCheck"), Protocol::S3, QStringLiteral("s3.amazonaws.com"));
        secretBm.setPassword(QStringLiteral("super-secret-pass"));
        secretBm.setS3SecretKey(QStringLiteral("super-secret-key"));
        secretBm.setSavePassword(false);
        auto addRes = mgr.addBookmark(secretBm);
        QVERIFY(addRes.isOk());

        const QString exportPath = tempEnv_.filePath(QStringLiteral("export.json"));
        QVERIFY(mgr.exportToJson(exportPath).isOk());

        QFile exported(exportPath);
        QVERIFY(exported.open(QIODevice::ReadOnly));
        const QByteArray jsonText = exported.readAll();
        QVERIFY(!jsonText.contains("super-secret-pass"));
        QVERIFY(!jsonText.contains("super-secret-key"));
        QVERIFY(!jsonText.contains("\"password\""));
        QVERIFY(!jsonText.contains("\"s3SecretKey\""));
    }

    void testLocalFolderBookmarkStorageAndModel() {
        BookmarkManager& mgr = BookmarkManager::instance();

        const QString folderPath = tempEnv_.filePath(QStringLiteral("projects/site"));
        QVERIFY(QDir().mkpath(folderPath));

        const Bookmark local = Bookmark::localFolder(folderPath);
        QVERIFY(mgr.addBookmark(local).isOk());

        // Lookup ignores trailing separators and only matches local-folder bookmarks
        auto found = mgr.findLocalFolder(folderPath + QStringLiteral("/"));
        QVERIFY(found.has_value());
        QCOMPARE(found->id(), local.id());
        QVERIFY(found->isLocalFolder());
        QVERIFY(!mgr.findLocalFolder(tempEnv_.filePath(QStringLiteral("projects"))).has_value());
        QVERIFY(!mgr.findLocalFolder(QString()).has_value());

        Bookmark remoteWithLocalStart(QStringLiteral("RemoteWithLocalStart"), Protocol::SFTP,
                                      QStringLiteral("files.example.com"));
        remoteWithLocalStart.setLocalPath(tempEnv_.filePath(QStringLiteral("projects")));
        QVERIFY(mgr.addBookmark(remoteWithLocalStart).isOk());
        QVERIFY(!mgr.findLocalFolder(tempEnv_.filePath(QStringLiteral("projects"))).has_value());

        // Local folders are not servers
        const auto sftpBookmarks = mgr.findByProtocol(Protocol::SFTP);
        QVERIFY(std::none_of(sftpBookmarks.begin(), sftpBookmarks.end(),
                             [](const Bookmark& b) { return b.isLocalFolder(); }));

        // Exported JSON marks the kind and carries no server or credential fields
        const QString exportPath = tempEnv_.filePath(QStringLiteral("export-local.json"));
        QVERIFY(mgr.exportToJson(exportPath).isOk());
        QFile exported(exportPath);
        QVERIFY(exported.open(QIODevice::ReadOnly));
        const QJsonArray exportedBookmarks =
            QJsonDocument::fromJson(exported.readAll()).object()[QStringLiteral("bookmarks")].toArray();
        exported.close();

        QJsonObject localJson;
        QJsonObject remoteJson;
        for (const QJsonValue& v : exportedBookmarks) {
            const QJsonObject obj = v.toObject();
            if (obj[QStringLiteral("id")].toString() == local.id().toString())
                localJson = obj;
            else if (obj[QStringLiteral("id")].toString() == remoteWithLocalStart.id().toString())
                remoteJson = obj;
        }
        QCOMPARE(localJson[QStringLiteral("kind")].toString(), QStringLiteral("local"));
        QCOMPARE(localJson[QStringLiteral("localPath")].toString(), QDir::cleanPath(folderPath));
        QVERIFY(!localJson.contains(QStringLiteral("host")));
        QVERIFY(!localJson.contains(QStringLiteral("protocol")));
        QVERIFY(!localJson.contains(QStringLiteral("username")));
        // Remote bookmarks keep their existing on-disk shape
        QVERIFY(!remoteJson.contains(QStringLiteral("kind")));
        QCOMPARE(remoteJson[QStringLiteral("protocol")].toString(), QStringLiteral("sftp"));

        // Importing the bundle brings local folders back as local folders (with fresh ids)
        const size_t localBefore = static_cast<size_t>(std::count_if(
            mgr.bookmarks().begin(), mgr.bookmarks().end(),
            [](const Bookmark& b) { return b.isLocalFolder(); }));
        QVERIFY(mgr.importFromJson(exportPath).isOk());
        std::vector<Bookmark> locals;
        std::copy_if(mgr.bookmarks().begin(), mgr.bookmarks().end(), std::back_inserter(locals),
                     [](const Bookmark& b) { return b.isLocalFolder(); });
        QCOMPARE(locals.size(), localBefore * 2);
        for (const Bookmark& b : locals) {
            QVERIFY(!b.localPath().isEmpty());
            QVERIFY(b.host().isEmpty());
        }

        // Editing a local bookmark keeps its kind
        Bookmark renamed = *mgr.findById(local.id());
        renamed.setName(QStringLiteral("Client Site"));
        QVERIFY(mgr.updateBookmark(renamed).isOk());
        QVERIFY(mgr.findById(local.id())->isLocalFolder());
        QCOMPARE(mgr.findById(local.id())->displayName(), QStringLiteral("Client Site"));

        // The sidebar model lists it as a bookmark row (not a bookmark folder)
        BookmarkModel model;
        model.setBookmarksAndFolders({Bookmark::localFolder(folderPath)}, {});
        QCOMPARE(model.rowCount(), 1);
        const QModelIndex idx = model.index(0, 0);
        QCOMPARE(idx.data(Qt::DisplayRole).toString(), QStringLiteral("site"));
        QCOMPARE(idx.data(BookmarkModel::IsFolderRole).toBool(), false);
        QVERIFY(idx.data(BookmarkModel::BookmarkRole).value<Bookmark>().isLocalFolder());
    }

    void testResultVoidAndMap() {
        Result<int> okInt = Ok(42);
        int observed = 0;
        Result<void> mapped = okInt.map([&observed](int v) { observed = v * 2; });
        QVERIFY(mapped.isOk());
        QCOMPARE(observed, 84);

        Result<void> chained = mapped.andThen([]() { return Ok(QStringLiteral("done")); })
                                     .map([](const QString& s) { Q_UNUSED(s); });
        QVERIFY(chained.isOk());

        Result<void> failed = Err(QStringLiteral("boom"), 7);
        bool recovered = false;
        Result<void> afterRecover = failed.orElse([&recovered](const Error& e) {
            recovered = (e.code == 7);
            return Ok();
        });
        QVERIFY(recovered);
        QVERIFY(afterRecover.isOk());
    }

private:
    QTemporaryDir tempEnv_;
};

QTEST_MAIN(TestAuditRegressions)
#include "TestAuditRegressions.moc"
