#pragma once

#include "core/Types.hpp"

#include <QColor>
#include <QObject>
#include <QPalette>
#include <QString>

namespace cove {

class SystemAppearance;

enum class ThemeMode {
    System = 0,
    Light  = 1,
    Dark   = 2
};

// Complete color token palette for one theme. Custom-painted widgets and
// delegates read these directly so they match the generated stylesheet and
// QPalette in both light and dark modes.
struct ThemeTokens {
    bool dark = false;
    QColor window, surface, surfaceAlt, card, border, borderStrong;
    QColor text, textDim, textFaint;
    QColor accent, accentHover, accentText, accentSoft, selection;
    QColor hover, pressed, titleBar, titleBarInactive;
    QColor tooltipBg, tooltipText, scrollHandle, scrollHandleHover;
    QColor danger, warning, success;
};

class ThemeManager : public QObject {
    Q_OBJECT

public:
    static ThemeManager& instance(); // create after QApplication

    [[nodiscard]] bool isDark() const { return tokens_.dark; }
    [[nodiscard]] bool isDarkTheme() const { return tokens_.dark; }
    [[nodiscard]] ThemeMode themeMode() const { return themeMode_; }
    void setThemeMode(ThemeMode mode);

    [[nodiscard]] const ThemeTokens& tokens() const { return tokens_; }
    [[nodiscard]] bool systemPrefersDark() const;
    [[nodiscard]] QString systemDescription() const;

    void applyTheme();
    void applyTheme(bool dark);

    // Semantic color helpers
    [[nodiscard]] QColor accentColor() const { return tokens_.accent; }
    [[nodiscard]] QColor successColor() const { return tokens_.success; }
    [[nodiscard]] QColor errorColor() const { return tokens_.danger; }
    [[nodiscard]] QColor warningColor() const { return tokens_.warning; }
    [[nodiscard]] static QColor protocolColor(Protocol protocol, bool dark);

Q_SIGNALS:
    void themeChanged(bool isDark);
    void themeModeChanged(ThemeMode mode);

private:
    ThemeManager();
    ~ThemeManager() override = default;

    bool eventFilter(QObject* o, QEvent* e) override;

    static ThemeTokens lightTokens();
    static ThemeTokens darkTokens();
    static QPalette paletteFor(const ThemeTokens& t);
    static QString styleSheetFor(const ThemeTokens& t);

    ThemeMode themeMode_ = ThemeMode::System;
    ThemeTokens tokens_;
    SystemAppearance* system_ = nullptr;
    bool applied_ = false;
    bool appliedDark_ = false;
};

} // namespace cove
