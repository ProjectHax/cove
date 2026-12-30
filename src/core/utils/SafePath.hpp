#pragma once

#include <QDir>
#include <QString>

namespace cove {

inline bool isValidEntryName(const QString& name) {
    if (name.isEmpty() || name == QLatin1String(".") || name == QLatin1String("..")) {
        return false;
    }
    for (QChar ch : name) {
        if (ch == QLatin1Char('/') || ch == QLatin1Char('\\') || ch == QChar(0)) {
            return false;
        }
    }
    return true;
}

// Safely joins a single filename/directory entry onto a local destination directory.
// Returns an empty QString if entryName is empty, contains separators/NUL, or resolves
// outside localDestDir (path traversal).
inline QString safeLocalJoin(const QString& localDestDir, const QString& entryName) {
    if (localDestDir.isEmpty() || !isValidEntryName(entryName)) {
        return {};
    }

    const QDir baseDir(localDestDir);
    const QString cleanBase = QDir::cleanPath(baseDir.absolutePath());
    const QString candidate = QDir::cleanPath(baseDir.absoluteFilePath(entryName));

    const QString requiredPrefix = cleanBase.endsWith(QLatin1Char('/'))
        ? cleanBase
        : (cleanBase + QLatin1Char('/'));
    if (!candidate.startsWith(requiredPrefix)) {
        return {};
    }
    return candidate;
}

} // namespace cove
