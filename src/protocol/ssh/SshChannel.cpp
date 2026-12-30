#include "SshChannel.hpp"
#include "SshSession.hpp"

#include <cstdlib>

namespace cove {

SshChannel::SshChannel(LIBSSH2_CHANNEL* channel)
    : channel_(channel)
{
}

SshChannel::~SshChannel() {
    if (channel_) {
        libssh2_channel_free(channel_);
    }
}

SshChannel::SshChannel(SshChannel&& other) noexcept
    : channel_(other.channel_)
{
    other.channel_ = nullptr;
}

SshChannel& SshChannel::operator=(SshChannel&& other) noexcept {
    if (this != &other) {
        if (channel_) {
            libssh2_channel_free(channel_);
        }
        channel_ = other.channel_;
        other.channel_ = nullptr;
    }
    return *this;
}

bool SshChannel::isEof() const {
    return channel_ ? libssh2_channel_eof(channel_) != 0 : true;
}

Result<qint64> SshChannel::read(char* buffer, qint64 maxSize) {
    if (!channel_)
        return Error(QStringLiteral("Invalid channel"));
    if (!buffer || maxSize <= 0)
        return static_cast<qint64>(0);

    const ssize_t rc = libssh2_channel_read(channel_, buffer, static_cast<size_t>(maxSize));
    if (rc == LIBSSH2_ERROR_EAGAIN)
        return static_cast<qint64>(LIBSSH2_ERROR_EAGAIN);
    if (rc < 0)
        return Error(QStringLiteral("Read failed"));

    return static_cast<qint64>(rc);
}

Result<qint64> SshChannel::readStderr(char* buffer, qint64 maxSize) {
    if (!channel_)
        return Error(QStringLiteral("Invalid channel"));
    if (!buffer || maxSize <= 0)
        return static_cast<qint64>(0);

    const ssize_t rc = libssh2_channel_read_stderr(channel_, buffer, static_cast<size_t>(maxSize));
    if (rc == LIBSSH2_ERROR_EAGAIN)
        return static_cast<qint64>(LIBSSH2_ERROR_EAGAIN);
    if (rc < 0)
        return Error(QStringLiteral("Read stderr failed"));

    return static_cast<qint64>(rc);
}

Result<qint64> SshChannel::write(const char* buffer, qint64 size) {
    if (!channel_)
        return Error(QStringLiteral("Invalid channel"));
    if (!buffer || size <= 0)
        return static_cast<qint64>(0);

    const ssize_t rc = libssh2_channel_write(channel_, buffer, static_cast<size_t>(size));
    if (rc == LIBSSH2_ERROR_EAGAIN)
        return static_cast<qint64>(LIBSSH2_ERROR_EAGAIN);
    if (rc < 0)
        return Error(QStringLiteral("Write failed"));

    return static_cast<qint64>(rc);
}

Result<void> SshChannel::sendEof() {
    if (!channel_)
        return Error(QStringLiteral("Invalid channel"));
    if (libssh2_channel_send_eof(channel_) != 0)
        return Error(QStringLiteral("Failed to send EOF"));
    return Ok();
}

Result<void> SshChannel::waitEof() {
    if (!channel_)
        return Error(QStringLiteral("Invalid channel"));
    if (libssh2_channel_wait_eof(channel_) != 0)
        return Error(QStringLiteral("Failed to wait for EOF"));
    return Ok();
}

Result<void> SshChannel::close() {
    if (!channel_)
        return Error(QStringLiteral("Invalid channel"));
    if (libssh2_channel_close(channel_) != 0)
        return Error(QStringLiteral("Failed to close channel"));
    return Ok();
}

Result<void> SshChannel::waitClosed() {
    if (!channel_)
        return Error(QStringLiteral("Invalid channel"));
    if (libssh2_channel_wait_closed(channel_) != 0)
        return Error(QStringLiteral("Failed to wait for channel close"));
    return Ok();
}

int SshChannel::exitStatus() const {
    return channel_ ? libssh2_channel_get_exit_status(channel_) : -1;
}

QString SshChannel::exitSignal() const {
    if (!channel_)
        return {};

    char* sig = nullptr;
    size_t siglen = 0;
    const int rc = libssh2_channel_get_exit_signal(channel_, &sig, &siglen, nullptr, nullptr, nullptr, nullptr);
    QString result;
    if (rc == 0 && sig) {
        result = QString::fromUtf8(sig, static_cast<qsizetype>(siglen));
    }
    if (sig) {
        std::free(sig);
    }
    return result;
}

void SshChannel::setBlocking(bool blocking) {
    if (channel_)
        libssh2_channel_set_blocking(channel_, blocking ? 1 : 0);
}

Result<SshChannelPtr> SshChannelFactory::openSession(SshSession& session) {
    if (!session.session())
        return Error(QStringLiteral("Invalid session"));

    LIBSSH2_CHANNEL* channel = libssh2_channel_open_session(session.session());
    if (!channel)
        return Error(QStringLiteral("Failed to open channel"));

    return std::make_unique<SshChannel>(channel);
}

Result<SshChannelPtr> SshChannelFactory::openExec(SshSession& session, const QString& command) {
    auto channelResult = openSession(session);
    if (!channelResult)
        return channelResult.error();

    auto channel = std::move(channelResult.value());
    const QByteArray cmdUtf8 = command.toUtf8();
    const int rc = libssh2_channel_exec(channel->handle(), cmdUtf8.constData());
    if (rc != 0)
        return Error(QStringLiteral("Failed to execute command"));

    return channel;
}

} // namespace cove
