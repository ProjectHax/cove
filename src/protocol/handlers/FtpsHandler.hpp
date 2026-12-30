#pragma once

#include "FtpHandler.hpp"

namespace cove {

class FtpsHandler : public FtpHandler {
    Q_OBJECT

public:
    explicit FtpsHandler(QObject* parent = nullptr);
    ~FtpsHandler() override = default;

    [[nodiscard]] Protocol protocol() const override { return Protocol::FTPS; }
    [[nodiscard]] QString protocolName() const override { return QStringLiteral("FTPS"); }

protected:
    bool useTls() const override { return true; }
};

} // namespace cove
