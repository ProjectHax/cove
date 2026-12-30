#pragma once

#include "core/Types.hpp"

#include <QColor>
#include <QIcon>
#include <QString>

namespace cove::icons {

// DPI-aware SVG icon that dynamically recolors itself from ThemeManager tokens
// (adapting live to dark/light mode, disabled state, and checked state).
QIcon themed(const QString& name, bool dim = false);

// DPI-aware SVG icon tinted with a fixed semantic color.
QIcon tinted(const QString& name, const QColor& color);

// Consistent vector icon for directories, files, and symlinks.
QIcon fileType(FileType type);

// Small colored status dot icon (e.g. for connected session tabs).
QIcon statusDot(const QColor& color, int diameter = 8);

} // namespace cove::icons
