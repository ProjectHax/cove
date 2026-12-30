#pragma once

#include "core/Types.hpp"
#include "core/Result.hpp"
#include "core/models/FileItem.hpp"
#include <QString>
#include <QByteArray>
#include <functional>
#include <atomic>
#include <vector>

namespace cove {

constexpr int DefaultBufferSize = 262144;
constexpr int MaxBufferSize = 16 * 1024 * 1024;

using ProgressCallback = std::function<void(FileSize transferred, FileSize total)>;
using CancelToken = std::atomic<bool>;

struct TransferOptions {
    FileSize resumeOffset = 0;
    bool overwrite = true;
    bool preserveTimestamp = true;
    bool preservePermissions = true;
    int bufferSize = DefaultBufferSize;

    int validatedBufferSize() const {
        if (bufferSize <= 0) return DefaultBufferSize;
        if (bufferSize > MaxBufferSize) return MaxBufferSize;
        return bufferSize;
    }
};

struct ListOptions {
    bool includeHidden = false;
    bool followSymlinks = false;
    QString filter;
    QString continuationToken;
};

struct ListResult {
    std::vector<FileItem> items;
    bool hasMore = false;
    QString continuationToken;
};

enum class HostKeyStatus {
    Unknown,
    Match,
    Changed,
    NotFound
};

struct HostKeyInfo {
    QString fingerprint;
    QString keyType;
    HostKeyStatus status = HostKeyStatus::Unknown;
};

using HostKeyVerifyCallback = std::function<bool(const HostKeyInfo& info)>;

} // namespace cove
