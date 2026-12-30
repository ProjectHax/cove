#pragma once

#include "ui/chrome/WindowChrome.hpp"

namespace cove {

class AboutDialog : public ChromeDialog {
    Q_OBJECT

public:
    explicit AboutDialog(QWidget* parent = nullptr);
};

} // namespace cove
