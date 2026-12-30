#pragma once

#include "core/Types.hpp"
#include "core/Result.hpp"
#include <QString>
#include <QByteArray>
#include <libssh2.h>
#include <memory>

namespace cove {

class SshSession;

class SshChannel {
public:
    explicit SshChannel(LIBSSH2_CHANNEL* channel);
    ~SshChannel();

    SshChannel(const SshChannel&) = delete;
    SshChannel& operator=(const SshChannel&) = delete;
    SshChannel(SshChannel&&) noexcept;
    SshChannel& operator=(SshChannel&&) noexcept;

    [[nodiscard]] bool isValid() const { return channel_ != nullptr; }
    [[nodiscard]] bool isEof() const;

    // Returns bytes read, 0 on EOF, or LIBSSH2_ERROR_EAGAIN (-37) in non-blocking mode.
    Result<qint64> read(char* buffer, qint64 maxSize);
    Result<qint64> readStderr(char* buffer, qint64 maxSize);
    Result<qint64> write(const char* buffer, qint64 size);

    Result<void> sendEof();
    Result<void> waitEof();
    Result<void> close();
    Result<void> waitClosed();

    [[nodiscard]] int exitStatus() const;
    [[nodiscard]] QString exitSignal() const;

    void setBlocking(bool blocking);

    [[nodiscard]] LIBSSH2_CHANNEL* handle() const { return channel_; }

private:
    LIBSSH2_CHANNEL* channel_ = nullptr;
};

using SshChannelPtr = std::unique_ptr<SshChannel>;

class SshChannelFactory {
public:
    static Result<SshChannelPtr> openSession(SshSession& session);
    static Result<SshChannelPtr> openExec(SshSession& session, const QString& command);
};

} // namespace cove
