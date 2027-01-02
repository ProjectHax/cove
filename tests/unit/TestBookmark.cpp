#include <QTest>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include "core/models/Bookmark.hpp"

using namespace cove;

class TestBookmark : public QObject {
    Q_OBJECT

private Q_SLOTS:
    void testDefaultConstruction();
    void testSettersAndGetters();
    void testIdGeneration();
    void testConnectionString();
    void testDisplayName();
    void testEquality();
    void testFolder();
    void testLocalFolderBookmark();
    void testLocalPathNormalization();
};

void TestBookmark::testDefaultConstruction() {
    Bookmark bm;
    QVERIFY(bm.name().isEmpty());
    QCOMPARE(bm.protocol(), Protocol::SFTP);
    QCOMPARE(bm.port(), 22);
    QCOMPARE(bm.authMethod(), AuthMethod::Password);
}

void TestBookmark::testSettersAndGetters() {
    Bookmark bm;
    bm.setName("My Server");
    bm.setHost("example.com");
    bm.setPort(2222);
    bm.setProtocol(Protocol::SCP);
    bm.setUsername("admin");
    bm.setAuthMethod(AuthMethod::PublicKey);
    bm.setKeyPath("/home/user/.ssh/id_rsa");
    bm.setRemotePath("/var/www");
    bm.setLocalPath("/home/user/projects");

    QCOMPARE(bm.name(), QString("My Server"));
    QCOMPARE(bm.host(), QString("example.com"));
    QCOMPARE(bm.port(), 2222);
    QCOMPARE(bm.protocol(), Protocol::SCP);
    QCOMPARE(bm.username(), QString("admin"));
    QCOMPARE(bm.authMethod(), AuthMethod::PublicKey);
    QCOMPARE(bm.keyPath(), QString("/home/user/.ssh/id_rsa"));
    QCOMPARE(bm.remotePath(), QString("/var/www"));
    QCOMPARE(bm.localPath(), QString("/home/user/projects"));
}

void TestBookmark::testIdGeneration() {
    Bookmark bm1;
    Bookmark bm2;

    // Each bookmark should get a unique ID
    QVERIFY(!bm1.id().isNull());
    QVERIFY(!bm2.id().isNull());
    QVERIFY(bm1.id() != bm2.id());
}

void TestBookmark::testConnectionString() {
    Bookmark bm("SFTP Server", Protocol::SFTP, "example.com");
    bm.setUsername("user");
    bm.setRemotePath("/data");

    QCOMPARE(bm.connectionString(), QString("sftp://user@example.com/data"));

    // Non-default port
    Bookmark bm2("FTP Server", Protocol::FTP, "ftp.example.com");
    bm2.setPort(2121);

    QCOMPARE(bm2.connectionString(), QString("ftp://ftp.example.com:2121"));
}

void TestBookmark::testDisplayName() {
    Bookmark bm("My Server", Protocol::SFTP, "example.com");
    QCOMPARE(bm.displayName(), QString("My Server"));

    // With empty name, falls back to connection string
    Bookmark bm2;
    bm2.setHost("example.com");
    QCOMPARE(bm2.displayName(), bm2.connectionString());
}

void TestBookmark::testEquality() {
    Bookmark bm1;
    Bookmark bm2;

    // Different bookmarks are not equal (different IDs)
    QVERIFY(!(bm1 == bm2));

    // Same bookmark is equal to itself
    QVERIFY(bm1 == bm1);
}

void TestBookmark::testFolder() {
    BookmarkFolder folder("Work Servers");
    QCOMPARE(folder.name(), QString("Work Servers"));
    QVERIFY(!folder.id().isNull());

    folder.setName("Personal Servers");
    QCOMPARE(folder.name(), QString("Personal Servers"));

    folder.setParentId("parent-123");
    QCOMPARE(folder.parentId(), QString("parent-123"));

    folder.setSortOrder(5);
    QCOMPARE(folder.sortOrder(), 5);

    folder.setExpanded(false);
    QVERIFY(!folder.isExpanded());
}

void TestBookmark::testLocalFolderBookmark() {
    // Bookmarks are remote unless explicitly created as local folders
    Bookmark remote("Server", Protocol::SFTP, "example.com");
    QCOMPARE(remote.kind(), Bookmark::Kind::Remote);
    QVERIFY(!remote.isLocalFolder());

    const Bookmark local = Bookmark::localFolder(QStringLiteral("/srv/projects/website/"));
    QVERIFY(local.isLocalFolder());
    QVERIFY(!local.id().isNull());
    QCOMPARE(local.localPath(), QStringLiteral("/srv/projects/website"));
    QVERIFY(local.host().isEmpty());

    // Unnamed local bookmarks read as the folder name, never as a server URL
    QCOMPARE(local.displayName(), QStringLiteral("website"));
    QCOMPARE(local.connectionString(), QDir::toNativeSeparators(QStringLiteral("/srv/projects/website")));
    QVERIFY(!local.connectionString().contains(QStringLiteral("://")));

    // An explicit name wins
    const Bookmark named = Bookmark::localFolder(QStringLiteral("/srv/projects/website"),
                                                 QStringLiteral("  Client Site  "));
    QCOMPARE(named.name(), QStringLiteral("Client Site"));
    QCOMPARE(named.displayName(), QStringLiteral("Client Site"));

    // The filesystem root has no folder name, so it falls back to the path
    const Bookmark root = Bookmark::localFolder(QStringLiteral("/"));
    QCOMPARE(root.displayName(), QDir::toNativeSeparators(QStringLiteral("/")));

    // Home-relative display form
    const Bookmark inHome = Bookmark::localFolder(QDir::homePath() + QStringLiteral("/Documents/Invoices"));
    QCOMPARE(inHome.localPathForDisplay(), QDir::toNativeSeparators(QStringLiteral("~/Documents/Invoices")));
    QCOMPARE(Bookmark::localFolder(QDir::homePath()).localPathForDisplay(), QStringLiteral("~"));
    QCOMPARE(local.localPathForDisplay(), QDir::toNativeSeparators(QStringLiteral("/srv/projects/website")));
}

void TestBookmark::testLocalPathNormalization() {
    QCOMPARE(Bookmark::normalizeLocalPath(QString()), QString());
    QCOMPARE(Bookmark::normalizeLocalPath(QStringLiteral("   ")), QString());
    QCOMPARE(Bookmark::normalizeLocalPath(QStringLiteral("  /var/www/  ")), QStringLiteral("/var/www"));
    QCOMPARE(Bookmark::normalizeLocalPath(QStringLiteral("/var/log/../www//html")), QStringLiteral("/var/www/html"));
    QCOMPARE(Bookmark::normalizeLocalPath(QStringLiteral("~")), QDir::cleanPath(QDir::homePath()));
    QCOMPARE(Bookmark::normalizeLocalPath(QStringLiteral("~/Downloads")),
             QDir::cleanPath(QDir::homePath() + QStringLiteral("/Downloads")));
    // "~" only expands as a leading path component
    QCOMPARE(Bookmark::normalizeLocalPath(QStringLiteral("/data/~backup")), QStringLiteral("/data/~backup"));
}

QTEST_MAIN(TestBookmark)
#include "TestBookmark.moc"
