#include <QTest>
#include <QProcessEnvironment>
#include "protocol/handlers/SftpHandler.hpp"
#include "../TestUtils.hpp"

using namespace cove;

class TestSftpConnection : public QObject {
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
    QString keyPath_;
    std::unique_ptr<SftpHandler> handler_;
};

void TestSftpConnection::initTestCase() {
    // Get connection details from environment
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();

    host_ = env.value("COVE_TEST_SFTP_HOST", "");
    port_ = env.value("COVE_TEST_SFTP_PORT", "22").toInt();
    username_ = env.value("COVE_TEST_SFTP_USER", "");
    password_ = env.value("COVE_TEST_SFTP_PASS", "");
    keyPath_ = env.value("COVE_TEST_SFTP_KEY", "");

    if (host_.isEmpty() || username_.isEmpty()) {
        QSKIP("SFTP test environment not configured");
    }

    handler_ = std::make_unique<SftpHandler>();
}

void TestSftpConnection::testConnect() {
    ConnectionParams params;
    params.protocol = Protocol::SFTP;
    params.host = host_;
    params.port = port_;
    params.username = username_;

    if (!keyPath_.isEmpty()) {
        params.authMethod = AuthMethod::PublicKey;
        params.keyPath = keyPath_;
    } else if (!password_.isEmpty()) {
        params.authMethod = AuthMethod::Password;
        params.password = password_;
    } else {
        params.authMethod = AuthMethod::Agent;
    }

    auto result = handler_->connect(params);
    QVERIFY2(result.isOk(), result.isError() ? qPrintable(result.error().message) : "");
    QVERIFY(handler_->isConnected());
}

void TestSftpConnection::testListDirectory() {
    if (!handler_->isConnected()) {
        QSKIP("Not connected");
    }

    auto result = handler_->listDirectory("/");
    QVERIFY2(result.isOk(), result.isError() ? qPrintable(result.error().message) : "");
    QVERIFY(!result.value().empty());
}

void TestSftpConnection::testUploadDownload() {
    if (!handler_->isConnected()) {
        QSKIP("Not connected");
    }

    test::TempDirectory tempDir;
    QVERIFY(tempDir.isValid());

    // Create test file
    QByteArray testData = test::TestUtils::randomData(1024);
    QString localPath = tempDir.filePath("upload_test.bin");
    QVERIFY(tempDir.createFile("upload_test.bin", testData));

    // Upload
    QString remotePath = "/tmp/cove_test_" + test::TestUtils::randomString(8) + ".bin";
    auto uploadResult = handler_->upload(localPath, remotePath, {}, nullptr, nullptr);
    QVERIFY2(uploadResult.isOk(), uploadResult.isError() ? qPrintable(uploadResult.error().message) : "");

    // Download
    QString downloadPath = tempDir.filePath("download_test.bin");
    auto downloadResult = handler_->download(remotePath, downloadPath, {}, nullptr, nullptr);
    QVERIFY2(downloadResult.isOk(), downloadResult.isError() ? qPrintable(downloadResult.error().message) : "");

    // Verify contents match
    QFile downloadedFile(downloadPath);
    QVERIFY(downloadedFile.open(QIODevice::ReadOnly));
    QByteArray downloadedData = downloadedFile.readAll();
    QCOMPARE(downloadedData, testData);

    // Cleanup remote file
    handler_->deleteFile(remotePath);
}

void TestSftpConnection::cleanupTestCase() {
    if (handler_ && handler_->isConnected()) {
        handler_->disconnect();
    }
}

QTEST_MAIN(TestSftpConnection)
#include "TestSftpConnection.moc"
