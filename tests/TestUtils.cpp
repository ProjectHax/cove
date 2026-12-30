#include "TestUtils.hpp"
#include <QFile>
#include <QRandomGenerator>
#include <QCoreApplication>

namespace cove::test {

QString TestUtils::testDataPath() {
    QString path = QCoreApplication::applicationDirPath() + "/testdata";
    QDir().mkpath(path);
    return path;
}

QString TestUtils::tempPath() {
    return QDir::tempPath() + "/cove_tests";
}

bool TestUtils::createTestFile(const QString& path, const QByteArray& content) {
    QFileInfo info(path);
    QDir().mkpath(info.absolutePath());

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    file.write(content);
    return true;
}

bool TestUtils::createTestDirectory(const QString& path) {
    return QDir().mkpath(path);
}

QByteArray TestUtils::randomData(qint64 size) {
    QByteArray data;
    data.resize(size);

    auto* generator = QRandomGenerator::global();
    for (qint64 i = 0; i < size; ++i) {
        data[i] = static_cast<char>(generator->bounded(256));
    }

    return data;
}

QString TestUtils::randomString(int length) {
    const QString chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
    QString result;
    result.reserve(length);

    auto* generator = QRandomGenerator::global();
    for (int i = 0; i < length; ++i) {
        result.append(chars.at(generator->bounded(chars.length())));
    }

    return result;
}

TempDirectory::TempDirectory()
    : tempDir_(std::make_unique<QTemporaryDir>())
{
}

TempDirectory::~TempDirectory() = default;

QString TempDirectory::path() const {
    return tempDir_->path();
}

bool TempDirectory::isValid() const {
    return tempDir_->isValid();
}

QString TempDirectory::filePath(const QString& fileName) const {
    return tempDir_->filePath(fileName);
}

bool TempDirectory::createFile(const QString& fileName, const QByteArray& content) {
    return TestUtils::createTestFile(filePath(fileName), content);
}

bool TempDirectory::createSubDir(const QString& dirName) {
    return QDir(tempDir_->path()).mkpath(dirName);
}

} // namespace cove::test
