#pragma once

#include <QString>
#include <QDir>
#include <QTemporaryDir>
#include <memory>

namespace cove::test {

class TestUtils {
public:
    static QString testDataPath();
    static QString tempPath();

    static bool createTestFile(const QString& path, const QByteArray& content);
    static bool createTestDirectory(const QString& path);

    static QByteArray randomData(qint64 size);
    static QString randomString(int length);
};

class TempDirectory {
public:
    TempDirectory();
    ~TempDirectory();

    [[nodiscard]] QString path() const;
    [[nodiscard]] bool isValid() const;

    QString filePath(const QString& fileName) const;
    bool createFile(const QString& fileName, const QByteArray& content);
    bool createSubDir(const QString& dirName);

private:
    std::unique_ptr<QTemporaryDir> tempDir_;
};

} // namespace cove::test
