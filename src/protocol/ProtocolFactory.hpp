#pragma once

#include "IProtocolHandler.hpp"
#include "core/Types.hpp"
#include <memory>

namespace cove {

class ProtocolFactory {
public:
    ProtocolFactory() = delete;

    // Handlers are owned solely by std::shared_ptr; QObject parent must be null
    // to prevent double-free with QObject parent-child destruction.
    static ProtocolHandlerPtr create(Protocol protocol);

    static bool isSupported(Protocol protocol);
    static QStringList supportedProtocols();
    static QString protocolDisplayName(Protocol protocol);
    static QString protocolDescription(Protocol protocol);
};

} // namespace cove
