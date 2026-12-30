#pragma once

#include "core/Types.hpp"
#include "core/Result.hpp"
#include "protocol/ProtocolTypes.hpp"
#include <QString>
#include <QByteArray>
#include <libssh2.h>
#include <memory>
#include <mutex>
#include <atomic>

#ifdef _WIN32
#include <winsock2.h>
#endif

namespace cove {

class SshSession {
public:
    SshSession();
    ~SshSession();

    SshSession(const SshSession&) = delete;
    SshSession& operator=(const SshSession&) = delete;
    SshSession(SshSession&&) noexcept;
    SshSession& operator=(SshSession&&) noexcept;

    Result<bool> connect(const QString& host, int port, int timeout = 30, bool verifyHostKey = true);
    void disconnect();
    [[nodiscard]] bool isConnected() const;

    Result<bool> authenticateWithPassword(const QString& username, const QString& password);
    Result<bool> authenticateWithKeyboardInteractive(const QString& username, const QString& password);
    Result<bool> authenticateWithKey(const QString& username,
                                      const QString& publicKeyPath,
                                      const QString& privateKeyPath,
                                      const QString& passphrase = {});
    Result<bool> authenticateWithAgent(const QString& username);

    [[nodiscard]] HostKeyInfo getHostKeyInfo() const;
    void setHostKeyVerifyCallback(HostKeyVerifyCallback callback);

    [[nodiscard]] LIBSSH2_SESSION* session() const { return session_; }
    [[nodiscard]] libssh2_socket_t socket() const { return socket_.load(); }

    // Interrupt blocking I/O safely via ::shutdown() without closing the FD prematurely.
    void closeSocket();

    [[nodiscard]] QString serverBanner() const;
    [[nodiscard]] QString lastError() const;

    void setBlocking(bool blocking);
    [[nodiscard]] bool isBlocking() const;

    Result<bool> keepAlive();

private:
    void cleanupLocked();
    HostKeyInfo getHostKeyInfoLocked(const QString& host = {}, int port = 22) const;
    QString getLibssh2ErrorLocked() const;
    static void keyboardInteractiveCallback(const char* name, int nameLen,
                                            const char* instruction, int instructionLen,
                                            int numPrompts,
                                            const LIBSSH2_USERAUTH_KBDINT_PROMPT* prompts,
                                            LIBSSH2_USERAUTH_KBDINT_RESPONSE* responses,
                                            void** abstract);

    LIBSSH2_SESSION* session_ = nullptr;
    std::atomic<libssh2_socket_t> socket_{LIBSSH2_INVALID_SOCKET};
    std::atomic<bool> connected_{false};
    bool authenticated_ = false;
    QString host_;
    int port_ = 22;
    const QByteArray* kbdPassword_ = nullptr;
    HostKeyVerifyCallback hostKeyCallback_;
    mutable std::mutex mutex_;
};

using SshSessionPtr = std::shared_ptr<SshSession>;

} // namespace cove
