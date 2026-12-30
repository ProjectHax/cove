#include <QTest>
#include "core/models/FileItem.hpp"

using namespace cove;

class TestFileItem : public QObject {
    Q_OBJECT

private Q_SLOTS:
    void testDefaultConstruction();
    void testSettersAndGetters();
    void testIsDirectory();
    void testIsFile();
    void testPermissions();
    void testComparison();
    void testExtension();
};

void TestFileItem::testDefaultConstruction() {
    FileItem item;
    QVERIFY(item.name().isEmpty());
    QVERIFY(item.path().isEmpty());
    QCOMPARE(item.type(), FileType::Unknown);
    QCOMPARE(item.size(), 0);
}

void TestFileItem::testSettersAndGetters() {
    FileItem item;
    item.setName("test.txt");
    item.setPath("/home/user/test.txt");
    item.setType(FileType::File);
    item.setSize(1024);

    QCOMPARE(item.name(), QString("test.txt"));
    QCOMPARE(item.path(), QString("/home/user/test.txt"));
    QCOMPARE(item.type(), FileType::File);
    QCOMPARE(item.size(), 1024);
}

void TestFileItem::testIsDirectory() {
    FileItem dir;
    dir.setType(FileType::Directory);
    QVERIFY(dir.isDirectory());
    QVERIFY(!dir.isFile());

    FileItem file;
    file.setType(FileType::File);
    QVERIFY(!file.isDirectory());
}

void TestFileItem::testIsFile() {
    FileItem file;
    file.setType(FileType::File);
    QVERIFY(file.isFile());
    QVERIFY(!file.isDirectory());
}

void TestFileItem::testPermissions() {
    FileItem item;
    Permissions perms;
    perms.ownerRead = true;
    perms.ownerWrite = true;
    perms.ownerExecute = false;
    perms.groupRead = true;
    perms.groupWrite = false;
    perms.groupExecute = false;
    perms.otherRead = true;
    perms.otherWrite = false;
    perms.otherExecute = false;

    item.setPermissions(perms);

    const auto& retrievedPerms = item.permissions();
    QVERIFY(retrievedPerms.ownerRead);
    QVERIFY(retrievedPerms.ownerWrite);
    QVERIFY(!retrievedPerms.ownerExecute);
    QVERIFY(retrievedPerms.groupRead);
    QVERIFY(!retrievedPerms.groupWrite);
}

void TestFileItem::testComparison() {
    FileItem item1;
    item1.setName("alpha.txt");
    item1.setType(FileType::File);

    FileItem item2;
    item2.setName("beta.txt");
    item2.setType(FileType::File);

    FileItem dir;
    dir.setName("gamma");
    dir.setType(FileType::Directory);

    // Directories should sort before files
    QVERIFY(dir < item1);
    QVERIFY(dir < item2);

    // Files sort alphabetically
    QVERIFY(item1 < item2);
}

void TestFileItem::testExtension() {
    FileItem item;
    item.setName("document.pdf");
    item.setType(FileType::File);

    QCOMPARE(item.extension(), QString("pdf"));

    FileItem noExt;
    noExt.setName("README");
    noExt.setType(FileType::File);
    QVERIFY(noExt.extension().isEmpty());

    // Dot-files have dot at position 0, so extension() returns empty
    FileItem dotFile;
    dotFile.setName(".gitignore");
    dotFile.setType(FileType::File);
    QVERIFY(dotFile.extension().isEmpty());

    // Directories always return empty extension
    FileItem dir;
    dir.setName("archive.tar");
    dir.setType(FileType::Directory);
    QVERIFY(dir.extension().isEmpty());
}

QTEST_MAIN(TestFileItem)
#include "TestFileItem.moc"
