#include "SshSession.hpp"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <openssl/crypto.h>

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#endif

namespace cove {

namespace {

void initLibssh2() {
    static std::once_flag libssh2InitFlag;
    std::call_once(libssh2InitFlag, []() {
#ifdef _WIN32
        WSADATA wsaData;
        WSAStartup(MAKEWORD(2, 2), &wsaData);
#endif
        libssh2_init(0);
    });
}

inline void closeRawSocket(libssh2_socket_t sock) {
    if (sock == LIBSSH2_INVALID_SOCKET)
        return;
#ifdef _WIN32
    closesocket(sock);
#else
    ::close(sock);
#endif
}

inline void cleanseByteArray(QByteArray& ba) {
    if (!ba.isEmpty())
        OPENSSL_cleanse(ba.data(), static_cast<size_t>(ba.size()));
}

} // namespace

SshSession::SshSession() {
    initLibssh2();
}

SshSession::~SshSession() {
    std::lock_guard lock(mutex_);
    cleanupLocked();
}

SshSession::SshSession(SshSession&& other) noexcept
    : session_(other.session_)
    , socket_(other.socket_.exchange(LIBSSH2_INVALID_SOCKET))
    , connected_(other.connected_.exchange(false))
    , authenticated_(other.authenticated_)
    , host_(std::move(other.host_))
    , port_(other.port_)
    , hostKeyCallback_(std::move(other.hostKeyCallback_))
{
    other.session_ = nullptr;
    other.authenticated_ = false;
}

SshSession& SshSession::operator=(SshSession&& other) noexcept {
    if (this != &other) {
        std::lock_guard lock(mutex_);
        cleanupLocked();
        session_ = other.session_;
        socket_.store(other.socket_.exchange(LIBSSH2_INVALID_SOCKET));
        connected_.store(other.connected_.exchange(false));
        authenticated_ = other.authenticated_;
        host_ = std::move(other.host_);
        port_ = other.port_;
        hostKeyCallback_ = std::move(other.hostKeyCallback_);
        other.session_ = nullptr;
        other.authenticated_ = false;
    }
    return *this;
}

Result<bool> SshSession::connect(const QString& host, int port, int timeout, bool verifyHostKey) {
    HostKeyInfo hostKeyInfo;
    HostKeyVerifyCallback callbackCopy;

    {
        std::lock_guard lock(mutex_);
        cleanupLocked();

        const int clampedTimeout = std::clamp(timeout, 1, 300);
        const qint64 timeoutMs = static_cast<qint64>(clampedTimeout) * 1000;

        struct addrinfo hints{};
        hints.ai_family = AF_UNSPEC;
        hints.ai_socktype = SOCK_STREAM;

        const QByteArray hostUtf8 = host.toUtf8();
        const QByteArray portUtf8 = QByteArray::number(port);
        struct addrinfo* result = nullptr;
        int rc = getaddrinfo(hostUtf8.constData(), portUtf8.constData(), &hints, &result);
        if (rc != 0 || !result) {
#ifdef _WIN32
            return Error(QStringLiteral("Failed to resolve host: %1").arg(QString::fromWCharArray(gai_strerrorW(rc))));
#else
            return Error(QStringLiteral("Failed to resolve host: %1").arg(QString::fromUtf8(gai_strerror(rc))));
#endif
        }

        libssh2_socket_t connectedSock = LIBSSH2_INVALID_SOCKET;
        QString lastConnErr = QStringLiteral("Connection failed");

        for (struct addrinfo* rp = result; rp != nullptr; rp = rp->ai_next) {
            libssh2_socket_t sock = ::socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
            if (sock == LIBSSH2_INVALID_SOCKET)
                continue;

#ifdef _WIN32
            u_long nonBlocking = 1;
            if (ioctlsocket(sock, FIONBIO, &nonBlocking) != 0) {
                closeRawSocket(sock);
                continue;
            }
#else
            int origFlags = fcntl(sock, F_GETFL, 0);
            if (origFlags < 0 || fcntl(sock, F_SETFL, origFlags | O_NONBLOCK) < 0) {
                closeRawSocket(sock);
                continue;
            }
#endif

            rc = ::connect(sock, rp->ai_addr, static_cast<int>(rp->ai_addrlen));
            bool inProgress = false;
#ifdef _WIN32
            if (rc == SOCKET_ERROR) {
                int wsaErr = WSAGetLastError();
                if (wsaErr == WSAEWOULDBLOCK) {
                    inProgress = true;
                } else {
                    lastConnErr = QStringLiteral("Connection failed (WSA error %1)").arg(wsaErr);
                    closeRawSocket(sock);
                    continue;
                }
            }
#else
            if (rc < 0) {
                if (errno == EINPROGRESS) {
                    inProgress = true;
                } else {
                    lastConnErr = QStringLiteral("Connection failed: %1").arg(QString::fromUtf8(std::strerror(errno)));
                    closeRawSocket(sock);
                    continue;
                }
            }
#endif

            if (inProgress) {
                QElapsedTimer deadline;
                deadline.start();
                bool ready = false;
                while (true) {
                    const qint64 remaining = timeoutMs - deadline.elapsed();
                    if (remaining <= 0) {
                        lastConnErr = QStringLiteral("Connection timed out");
                        break;
                    }
                    const int pollMs = static_cast<int>(std::min<qint64>(remaining, 1000));
#ifdef _WIN32
                    WSAPOLLFD pfd{};
                    pfd.fd = sock;
                    pfd.events = POLLOUT;
                    rc = WSAPoll(&pfd, 1, pollMs);
                    if (rc > 0) {
                        ready = true;
                        break;
                    }
                    if (rc < 0) {
                        lastConnErr = QStringLiteral("Connection failed");
                        break;
                    }
#else
                    struct pollfd pfd{};
                    pfd.fd = sock;
                    pfd.events = POLLOUT;
                    rc = ::poll(&pfd, 1, pollMs);
                    if (rc > 0) {
                        ready = true;
                        break;
                    }
                    if (rc < 0) {
                        if (errno == EINTR)
                            continue;
                        lastConnErr = QStringLiteral("Connection failed: %1").arg(QString::fromUtf8(std::strerror(errno)));
                        break;
                    }
#endif
                }

                if (!ready) {
                    closeRawSocket(sock);
                    continue;
                }

                int soError = 0;
                socklen_t len = sizeof(soError);
                if (getsockopt(sock, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&soError), &len) != 0 || soError != 0) {
#ifdef _WIN32
                    lastConnErr = QStringLiteral("Connection failed (WSA error %1)")
                        .arg(soError ? soError : WSAGetLastError());
#else
                    lastConnErr = QStringLiteral("Connection failed: %1")
                        .arg(QString::fromUtf8(std::strerror(soError ? soError : errno)));
#endif
                    closeRawSocket(sock);
                    continue;
                }
            }

#ifdef _WIN32
            u_long blocking = 0;
            ioctlsocket(sock, FIONBIO, &blocking);
#else
            fcntl(sock, F_SETFL, origFlags);
#endif
            connectedSock = sock;
            break;
        }

        freeaddrinfo(result);

        if (connectedSock == LIBSSH2_INVALID_SOCKET) {
            return Error(lastConnErr);
        }

        socket_.store(connectedSock);
        host_ = host;
        port_ = port;

        session_ = libssh2_session_init_ex(nullptr, nullptr, nullptr, this);
        if (!session_) {
            cleanupLocked();
            return Error(QStringLiteral("Failed to initialize SSH session"));
        }

        libssh2_session_set_blocking(session_, 1);
        libssh2_session_set_timeout(session_, static_cast<long>(timeoutMs));

        rc = libssh2_session_handshake(session_, connectedSock);
        if (rc != 0) {
            const QString hsError = getLibssh2ErrorLocked();
            cleanupLocked();
            return Error(QStringLiteral("SSH handshake failed: %1").arg(hsError));
        }

        hostKeyInfo = getHostKeyInfoLocked(host, port);
        callbackCopy = hostKeyCallback_;
    }

    // Perform host key verification OUTSIDE mutex_ so callbacks cannot deadlock.
    if (verifyHostKey) {
        bool accepted = true;
        if (callbackCopy) {
            accepted = callbackCopy(hostKeyInfo);
        } else if (hostKeyInfo.status == HostKeyStatus::Changed) {
            accepted = false;
        }

        if (!accepted) {
            std::lock_guard lock(mutex_);
            cleanupLocked();
            return Error(hostKeyInfo.status == HostKeyStatus::Changed
                ? QStringLiteral("Host key verification failed: remote host key has changed (%1)")
                      .arg(hostKeyInfo.fingerprint)
                : QStringLiteral("Host key verification failed"));
        }
    }

    connected_.store(true);
    return true;
}

void SshSession::disconnect() {
    closeSocket();
    std::lock_guard lock(mutex_);
    cleanupLocked();
}

void SshSession::cleanupLocked() {
    connected_.store(false);
    authenticated_ = false;

    if (session_) {
        libssh2_session_free(session_);
        session_ = nullptr;
    }

    const libssh2_socket_t sock = socket_.exchange(LIBSSH2_INVALID_SOCKET);
    if (sock != LIBSSH2_INVALID_SOCKET) {
        closeRawSocket(sock);
    }
}

bool SshSession::isConnected() const {
    return connected_.load();
}

Result<bool> SshSession::authenticateWithPassword(const QString& username,
                                                   const QString& password) {
    std::lock_guard lock(mutex_);

    if (!connected_.load() || !session_) {
        return Error(QStringLiteral("Not connected"));
    }

    const QByteArray userUtf8 = username.toUtf8();
    QByteArray passUtf8 = password.toUtf8();
    const int rc = libssh2_userauth_password_ex(
        session_,
        userUtf8.constData(), static_cast<unsigned int>(userUtf8.size()),
        passUtf8.constData(), static_cast<unsigned int>(passUtf8.size()),
        nullptr);
    cleanseByteArray(passUtf8);

    if (rc != 0) {
        return Error(QStringLiteral("Password authentication failed: %1").arg(getLibssh2ErrorLocked()));
    }

    authenticated_ = true;
    return true;
}

void SshSession::keyboardInteractiveCallback(const char*, int,
                                             const char*, int,
                                             int numPrompts,
                                             const LIBSSH2_USERAUTH_KBDINT_PROMPT*,
                                             LIBSSH2_USERAUTH_KBDINT_RESPONSE* responses,
                                             void** abstract) {
    if (!abstract || !*abstract || numPrompts <= 0 || !responses)
        return;

    auto* self = static_cast<SshSession*>(*abstract);
    if (!self->kbdPassword_)
        return;

    const QByteArray& pass = *self->kbdPassword_;
    for (int i = 0; i < numPrompts; ++i) {
        char* buf = static_cast<char*>(std::malloc(static_cast<size_t>(pass.size()) + 1));
        if (!buf) {
            responses[i].text = nullptr;
            responses[i].length = 0;
            continue;
        }
        std::memcpy(buf, pass.constData(), static_cast<size_t>(pass.size()));
        buf[pass.size()] = '\0';
        responses[i].text = buf;
        responses[i].length = static_cast<unsigned int>(pass.size());
    }
}

Result<bool> SshSession::authenticateWithKeyboardInteractive(const QString& username,
                                                              const QString& password) {
    std::lock_guard lock(mutex_);

    if (!connected_.load() || !session_) {
        return Error(QStringLiteral("Not connected"));
    }

    const QByteArray userUtf8 = username.toUtf8();
    QByteArray passUtf8 = password.toUtf8();
    kbdPassword_ = &passUtf8;

    const int rc = libssh2_userauth_keyboard_interactive_ex(
        session_,
        userUtf8.constData(), static_cast<unsigned int>(userUtf8.size()),
        &SshSession::keyboardInteractiveCallback);

    kbdPassword_ = nullptr;
    cleanseByteArray(passUtf8);

    if (rc != 0) {
        return Error(QStringLiteral("Keyboard-interactive authentication failed: %1").arg(getLibssh2ErrorLocked()));
    }

    authenticated_ = true;
    return true;
}

Result<bool> SshSession::authenticateWithKey(const QString& username,
                                              const QString& publicKeyPath,
                                              const QString& privateKeyPath,
                                              const QString& passphrase) {
    std::lock_guard lock(mutex_);

    if (!connected_.load() || !session_) {
        return Error(QStringLiteral("Not connected"));
    }

    const QByteArray userUtf8 = username.toUtf8();
    const QByteArray pubKeyUtf8 = publicKeyPath.toUtf8();
    const QByteArray privKeyUtf8 = privateKeyPath.toUtf8();
    QByteArray passUtf8 = passphrase.toUtf8();

    const char* pubPtr = publicKeyPath.isEmpty() ? nullptr : pubKeyUtf8.constData();
    const char* passPtr = passphrase.isEmpty() ? nullptr : passUtf8.constData();

    const int rc = libssh2_userauth_publickey_fromfile_ex(
        session_,
        userUtf8.constData(), static_cast<unsigned int>(userUtf8.size()),
        pubPtr,
        privKeyUtf8.constData(),
        passPtr);
    cleanseByteArray(passUtf8);

    if (rc != 0) {
        return Error(QStringLiteral("Key authentication failed: %1").arg(getLibssh2ErrorLocked()));
    }

    authenticated_ = true;
    return true;
}

Result<bool> SshSession::authenticateWithAgent(const QString& username) {
    std::lock_guard lock(mutex_);

    if (!connected_.load() || !session_) {
        return Error(QStringLiteral("Not connected"));
    }

    LIBSSH2_AGENT* agent = libssh2_agent_init(session_);
    if (!agent) {
        return Error(QStringLiteral("Failed to initialize SSH agent"));
    }

    int rc = libssh2_agent_connect(agent);
    if (rc != 0) {
        libssh2_agent_free(agent);
        return Error(QStringLiteral("Failed to connect to SSH agent"));
    }

    rc = libssh2_agent_list_identities(agent);
    if (rc != 0) {
        libssh2_agent_disconnect(agent);
        libssh2_agent_free(agent);
        return Error(QStringLiteral("Failed to list agent identities"));
    }

    const QByteArray userUtf8 = username.toUtf8();
    struct libssh2_agent_publickey* identity = nullptr;
    struct libssh2_agent_publickey* prevIdentity = nullptr;

    while (true) {
        rc = libssh2_agent_get_identity(agent, &identity, prevIdentity);
        if (rc == 1)
            break;
        if (rc < 0) {
            libssh2_agent_disconnect(agent);
            libssh2_agent_free(agent);
            return Error(QStringLiteral("Failed to get identity from agent"));
        }

        rc = libssh2_agent_userauth(agent, userUtf8.constData(), identity);
        if (rc == 0) {
            libssh2_agent_disconnect(agent);
            libssh2_agent_free(agent);
            authenticated_ = true;
            return true;
        }

        prevIdentity = identity;
    }

    libssh2_agent_disconnect(agent);
    libssh2_agent_free(agent);
    return Error(QStringLiteral("No suitable key found in agent"));
}

HostKeyInfo SshSession::getHostKeyInfo() const {
    std::lock_guard lock(mutex_);
    return getHostKeyInfoLocked(host_, port_);
}

HostKeyInfo SshSession::getHostKeyInfoLocked(const QString& host, int port) const {
    HostKeyInfo info;
    if (!session_)
        return info;

    size_t len = 0;
    int type = 0;
    const char* rawKey = libssh2_session_hostkey(session_, &len, &type);
    if (!rawKey || len == 0)
        return info;

    const char* hash = libssh2_hostkey_hash(session_, LIBSSH2_HOSTKEY_HASH_SHA256);
    if (hash) {
        const QByteArray hashBytes(hash, 32);
        info.fingerprint = QStringLiteral("SHA256:") +
            QString::fromLatin1(hashBytes.toBase64(QByteArray::Base64Encoding | QByteArray::OmitTrailingEquals));
    }

    switch (type) {
        case LIBSSH2_HOSTKEY_TYPE_RSA:
            info.keyType = QStringLiteral("RSA");
            break;
        case LIBSSH2_HOSTKEY_TYPE_DSS:
            info.keyType = QStringLiteral("DSA");
            break;
        case LIBSSH2_HOSTKEY_TYPE_ECDSA_256:
        case LIBSSH2_HOSTKEY_TYPE_ECDSA_384:
        case LIBSSH2_HOSTKEY_TYPE_ECDSA_521:
            info.keyType = QStringLiteral("ECDSA");
            break;
        case LIBSSH2_HOSTKEY_TYPE_ED25519:
            info.keyType = QStringLiteral("ED25519");
            break;
        default:
            info.keyType = QStringLiteral("Unknown");
            break;
    }

    // Check OpenSSH known_hosts
    if (!host.isEmpty()) {
        const QString knownHostsPath = QDir::homePath() + QStringLiteral("/.ssh/known_hosts");
        if (LIBSSH2_KNOWNHOSTS* nh = libssh2_knownhost_init(session_)) {
            const QByteArray khPathUtf8 = knownHostsPath.toUtf8();
            if (QFile::exists(knownHostsPath)) {
                libssh2_knownhost_readfile(nh, khPathUtf8.constData(), LIBSSH2_KNOWNHOST_FILE_OPENSSH);
            }
            struct libssh2_knownhost* entry = nullptr;
            const QByteArray hostUtf8 = host.toUtf8();
            const int check = libssh2_knownhost_checkp(
                nh, hostUtf8.constData(), port,
                rawKey, len,
                LIBSSH2_KNOWNHOST_TYPE_PLAIN | LIBSSH2_KNOWNHOST_KEYENC_RAW,
                &entry);
            switch (check) {
                case LIBSSH2_KNOWNHOST_CHECK_MATCH:
                    info.status = HostKeyStatus::Match;
                    break;
                case LIBSSH2_KNOWNHOST_CHECK_MISMATCH:
                    info.status = HostKeyStatus::Changed;
                    break;
                case LIBSSH2_KNOWNHOST_CHECK_NOTFOUND:
                    info.status = HostKeyStatus::NotFound;
                    break;
                default:
                    info.status = HostKeyStatus::Unknown;
                    break;
            }
            libssh2_knownhost_free(nh);
        }
    }

    return info;
}

void SshSession::setHostKeyVerifyCallback(HostKeyVerifyCallback callback) {
    std::lock_guard lock(mutex_);
    hostKeyCallback_ = std::move(callback);
}

QString SshSession::serverBanner() const {
    std::lock_guard lock(mutex_);
    if (!session_)
        return {};
    const char* banner = libssh2_session_banner_get(session_);
    return banner ? QString::fromUtf8(banner) : QString();
}

QString SshSession::lastError() const {
    std::lock_guard lock(mutex_);
    return getLibssh2ErrorLocked();
}

QString SshSession::getLibssh2ErrorLocked() const {
    if (!session_)
        return QStringLiteral("No session");
    char* errmsg = nullptr;
    int errlen = 0;
    libssh2_session_last_error(session_, &errmsg, &errlen, 0);
    return errmsg ? QString::fromUtf8(errmsg, errlen) : QStringLiteral("Unknown error");
}

void SshSession::setBlocking(bool blocking) {
    std::lock_guard lock(mutex_);
    if (session_)
        libssh2_session_set_blocking(session_, blocking ? 1 : 0);
}

void SshSession::closeSocket() {
    // Only shutdown() the socket (do not ::close() the FD here!) so blocking
    // I/O unblocks without risking FD reallocation while another thread is in libssh2.
    const libssh2_socket_t sock = socket_.load();
    if (sock != LIBSSH2_INVALID_SOCKET) {
#ifdef _WIN32
        ::shutdown(sock, SD_BOTH);
#else
        ::shutdown(sock, SHUT_RDWR);
#endif
    }
}

bool SshSession::isBlocking() const {
    std::lock_guard lock(mutex_);
    return session_ ? (libssh2_session_get_blocking(session_) != 0) : true;
}

Result<bool> SshSession::keepAlive() {
    std::lock_guard lock(mutex_);
    if (!connected_.load() || !session_) {
        return Error(QStringLiteral("Not connected"));
    }
    int secondsToNext = 0;
    const int rc = libssh2_keepalive_send(session_, &secondsToNext);
    if (rc != 0) {
        return Error(QStringLiteral("Keepalive failed"));
    }
    return true;
}

} // namespace cove
