#include <QTest>
#include <QProcessEnvironment>
#include "protocol/handlers/FtpHandler.hpp"
#include "../TestUtils.hpp"

using namespace cove;

class TestFtpConnection : public QObject {
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void testConnect();
    void testListDirectory();
    void testUploadDownload();
    void cleanupTestCase();

private:
    QString host_;
    int port_;
    QString username_;
    QString password_;
    std::unique_ptr<FtpHandler> handler_;
};

void TestFtpConnection::initTestCase() {
    // Get connection details from environment
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();

    host_ = env.value("COVE_TEST_FTP_HOST", "");
    port_ = env.value("COVE_TEST_FTP_PORT", "21").toInt();
    username_ = env.value("COVE_TEST_FTP_USER", "anonymous");
    password_ = env.value("COVE_TEST_FTP_PASS", "");

    if (host_.isEmpty()) {
        QSKIP("FTP test environment not configured");
    }

    handler_ = std::make_unique<FtpHandler>();
}

void TestFtpConnection::testConnect() {
    ConnectionParams params;
    params.protocol = Protocol::FTP;
    params.host = host_;
    params.port = port_;
    params.username = username_;
    params.password = password_;

    auto result = handler_->connect(params);
    QVERIFY2(result.isOk(), result.isError() ? qPrintable(result.error().message) : "");
    QVERIFY(handler_->isConnected());
}

void TestFtpConnection::testListDirectory() {
    if (!handler_->isConnected()) {
        QSKIP("Not connected");
    }

    auto result = handler_->listDirectory("/");
    QVERIFY2(result.isOk(), result.isError() ? qPrintable(result.error().message) : "");
}

void TestFtpConnection::testUploadDownload() {
    if (!handler_->isConnected()) {
        QSKIP("Not connected");
    }

    test::TempDirectory tempDir;
    QVERIFY(tempDir.isValid());

    // Create test file
    QByteArray testData = test::TestUtils::randomData(512);
    QString localPath = tempDir.filePath("ftp_test.txt");
    QVERIFY(tempDir.createFile("ftp_test.txt", testData));

    // Upload
    QString remotePath = "/cove_ftp_test_" + test::TestUtils::randomString(8) + ".txt";
    auto uploadResult = handler_->upload(localPath, remotePath, {}, nullptr, nullptr);

    if (uploadResult.isError()) {
        // Anonymous FTP might not allow uploads
        QSKIP("FTP server does not allow uploads");
    }

    // Download
    QString downloadPath = tempDir.filePath("ftp_download.txt");
    auto downloadResult = handler_->download(remotePath, downloadPath, {}, nullptr, nullptr);
    QVERIFY2(downloadResult.isOk(), downloadResult.isError() ? qPrintable(downloadResult.error().message) : "");

    // Verify
    QFile downloadedFile(downloadPath);
    QVERIFY(downloadedFile.open(QIODevice::ReadOnly));
    QCOMPARE(downloadedFile.readAll(), testData);

    // Cleanup
    handler_->deleteFile(remotePath);
}

void TestFtpConnection::cleanupTestCase() {
    if (handler_ && handler_->isConnected()) {
        handler_->disconnect();
    }
}

QTEST_MAIN(TestFtpConnection)
#include "TestFtpConnection.moc"
