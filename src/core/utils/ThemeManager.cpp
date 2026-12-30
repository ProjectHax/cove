#include "core/utils/ThemeManager.hpp"

#include "core/utils/SystemAppearance.hpp"

#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QEvent>
#include <QMenu>
#include <QPainter>
#include <QPixmapCache>
#include <QPointer>
#include <QProxyStyle>
#include <QStyleFactory>
#include <QStyleHints>
#include <QStyleOptionMenuItem>
#include <QStyledItemDelegate>

#include <algorithm>
#include <utility>

namespace cove {

namespace {

QString stripMnemonicAmpersands(const QString& text) {
    QString out;
    out.reserve(text.size());
    for (qsizetype i = 0; i < text.size(); ++i) {
        if (text[i] == QLatin1Char('&')) {
            if (i + 1 < text.size() && text[i + 1] == QLatin1Char('&')) {
                out.append(QLatin1Char('&'));
                ++i;
            }
            continue;
        }
        out.append(text[i]);
    }
    return out;
}

// Custom proxy style on top of Fusion for pixel-accurate, DPI-aware QMenu rendering
// (generous icon padding inside hover pills, right-aligned dimmed shortcuts, crisp
// vector checkmarks/radios/chevrons, and clean translucent rounded borders).
class CoveStyle : public QProxyStyle {
public:
    explicit CoveStyle(QStyle* base) : QProxyStyle(base) {}

    int pixelMetric(PixelMetric metric, const QStyleOption* opt = nullptr,
                    const QWidget* widget = nullptr) const override {
        switch (metric) {
            case PM_MenuPanelWidth:
                return 1;
            case PM_MenuHMargin:
            case PM_MenuVMargin:
                return 5;
            case PM_SubMenuOverlap:
                return -2;
            default:
                return QProxyStyle::pixelMetric(metric, opt, widget);
        }
    }

    QSize sizeFromContents(ContentsType type, const QStyleOption* opt,
                           const QSize& contentsSize,
                           const QWidget* widget = nullptr) const override {
        if (type == CT_MenuItem) {
            if (const auto* mi = qstyleoption_cast<const QStyleOptionMenuItem*>(opt)) {
                if (mi->menuItemType == QStyleOptionMenuItem::Separator) {
                    return QSize(contentsSize.width(), 11);
                }

                const QFontMetrics fm(mi->font);
                const qsizetype tabPos = mi->text.indexOf(QLatin1Char('\t'));
                const QString label = stripMnemonicAmpersands(
                    tabPos >= 0 ? mi->text.left(tabPos) : mi->text);
                const QString shortcut = tabPos >= 0 ? mi->text.mid(tabPos + 1) : QString();

                const bool hasLeftSlot = mi->menuHasCheckableItems || mi->maxIconWidth > 0;
                const int leftCols = hasLeftSlot ? 40 : 14;
                const int labelW = fm.horizontalAdvance(label);
                const int shortcutW = std::max(
                    mi->reservedShortcutWidth,
                    shortcut.isEmpty() ? 0 : fm.horizontalAdvance(shortcut));

                int rightCols = 14;
                if (mi->menuItemType == QStyleOptionMenuItem::SubMenu) {
                    rightCols += 24;
                } else if (shortcutW > 0) {
                    rightCols += 28 + shortcutW;
                }

                const int h = std::max(fm.height() + 14, 32);
                const int w = std::max(176, leftCols + labelW + rightCols);
                return QSize(w, h);
            }
        }
        return QProxyStyle::sizeFromContents(type, opt, contentsSize, widget);
    }

    void drawPrimitive(PrimitiveElement pe, const QStyleOption* opt, QPainter* painter,
                       const QWidget* widget = nullptr) const override {
        if (pe == PE_PanelMenu) {
            const ThemeTokens& t = ThemeManager::instance().tokens();
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);
            const QRectF r = QRectF(opt->rect).adjusted(0.5, 0.5, -0.5, -0.5);
            painter->setPen(Qt::NoPen);
            painter->setBrush(t.surface);
            painter->drawRoundedRect(r, 9.0, 9.0);
            painter->restore();
            return;
        }
        if (pe == PE_FrameMenu) {
            const ThemeTokens& t = ThemeManager::instance().tokens();
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);
            const QRectF r = QRectF(opt->rect).adjusted(0.5, 0.5, -0.5, -0.5);
            painter->setPen(QPen(t.borderStrong, 1.0));
            painter->setBrush(Qt::NoBrush);
            painter->drawRoundedRect(r, 9.0, 9.0);
            painter->restore();
            return;
        }
        QProxyStyle::drawPrimitive(pe, opt, painter, widget);
    }

    void drawControl(ControlElement element, const QStyleOption* opt, QPainter* painter,
                     const QWidget* widget = nullptr) const override {
        if (element == CE_MenuEmptyArea) {
            return;
        }
        if (element == CE_MenuItem) {
            const auto* mi = qstyleoption_cast<const QStyleOptionMenuItem*>(opt);
            if (!mi) {
                QProxyStyle::drawControl(element, opt, painter, widget);
                return;
            }

            const ThemeTokens& t = ThemeManager::instance().tokens();
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);

            if (mi->menuItemType == QStyleOptionMenuItem::Separator) {
                const qreal y = std::floor(mi->rect.center().y()) + 0.5;
                painter->setPen(QPen(t.border, 1.0));
                painter->drawLine(QPointF(mi->rect.left() + 10.0, y),
                                  QPointF(mi->rect.right() - 10.0, y));
                painter->restore();
                return;
            }

            const bool enabled = (mi->state & State_Enabled) != 0;
            const bool selected = enabled && ((mi->state & State_Selected) != 0);
            const bool checkable = (mi->checkType != QStyleOptionMenuItem::NotCheckable);
            const bool checked = mi->checked;
            const bool hasIcon = !mi->icon.isNull();
            const bool hasLeftSlot = mi->menuHasCheckableItems || mi->maxIconWidth > 0;

            const QRectF pill = QRectF(mi->rect).adjusted(1.0, 1.0, -1.0, -1.0);
            if (selected) {
                painter->setPen(Qt::NoPen);
                painter->setBrush(t.accent);
                painter->drawRoundedRect(pill, 6.0, 6.0);
            }

            // Left icon or check/radio indicator with generous inset inside pill
            if (hasLeftSlot) {
                const QRectF iconBox(pill.left() + 10.0, pill.center().y() - 8.0, 16.0, 16.0);
                if (hasIcon) {
                    if (checkable && checked && !selected) {
                        const QRectF badge = iconBox.adjusted(-3.0, -3.0, 3.0, 3.0);
                        painter->setPen(Qt::NoPen);
                        painter->setBrush(t.accentSoft);
                        painter->drawRoundedRect(badge, 5.0, 5.0);
                    }
                    const QIcon::Mode iconMode = !enabled
                        ? QIcon::Disabled
                        : (selected ? QIcon::Selected : QIcon::Normal);
                    const QIcon::State iconState = (checkable && checked) ? QIcon::On : QIcon::Off;
                    mi->icon.paint(painter, iconBox.toRect(), Qt::AlignCenter, iconMode, iconState);
                } else if (checkable && checked) {
                    const QColor indColor = !enabled ? t.textFaint : (selected ? t.accentText : t.accent);
                    if (mi->checkType == QStyleOptionMenuItem::Exclusive) {
                        painter->setPen(Qt::NoPen);
                        painter->setBrush(indColor);
                        const QPointF c = iconBox.center();
                        painter->drawEllipse(c, 3.5, 3.5);
                    } else {
                        QPen pen(indColor, 1.8);
                        pen.setCapStyle(Qt::RoundCap);
                        pen.setJoinStyle(Qt::RoundJoin);
                        painter->setPen(pen);
                        painter->setBrush(Qt::NoBrush);
                        const qreal cx = iconBox.center().x();
                        const qreal cy = iconBox.center().y() + 0.5;
                        painter->drawPolyline(QPolygonF{
                            QPointF(cx - 4.2, cy + 0.2),
                            QPointF(cx - 1.2, cy + 3.2),
                            QPointF(cx + 4.5, cy - 3.3)
                        });
                    }
                }
            }

            // Split label and shortcut
            const qsizetype tabPos = mi->text.indexOf(QLatin1Char('\t'));
            const QString rawLabel = tabPos >= 0 ? mi->text.left(tabPos) : mi->text;
            const QString shortcut = tabPos >= 0 ? mi->text.mid(tabPos + 1) : QString();

            const QColor labelColor = !enabled ? t.textFaint : (selected ? t.accentText : t.text);
            QColor shortcutColor = !enabled ? t.textFaint : t.textDim;
            if (selected) {
                shortcutColor = t.accentText;
                shortcutColor.setAlpha(215);
            }

            const qreal textLeft = hasLeftSlot ? (pill.left() + 38.0) : (pill.left() + 12.0);
            qreal textRight = pill.right() - 12.0;

            if (mi->menuItemType == QStyleOptionMenuItem::SubMenu) {
                const QColor arrowColor = !enabled ? t.textFaint : (selected ? t.accentText : t.textDim);
                QPen pen(arrowColor, 1.6);
                pen.setCapStyle(Qt::RoundCap);
                pen.setJoinStyle(Qt::RoundJoin);
                painter->setPen(pen);
                painter->setBrush(Qt::NoBrush);
                const qreal ax = pill.right() - 13.0;
                const qreal ay = pill.center().y();
                painter->drawPolyline(QPolygonF{
                    QPointF(ax - 2.5, ay - 4.0),
                    QPointF(ax + 1.8, ay),
                    QPointF(ax - 2.5, ay + 4.0)
                });
                textRight -= 18.0;
            } else if (!shortcut.isEmpty()) {
                QFont sf = mi->font;
                if (sf.pointSizeF() > 0.0)
                    sf.setPointSizeF(std::max(8.5, sf.pointSizeF() - 0.5));
                painter->setFont(sf);
                painter->setPen(shortcutColor);
                const QFontMetrics sfm(sf);
                const int sw = sfm.horizontalAdvance(shortcut);
                const QRectF scRect(pill.right() - 12.0 - sw, pill.top(), sw, pill.height());
                painter->drawText(scRect, Qt::AlignVCenter | Qt::AlignRight, shortcut);
                textRight = scRect.left() - 18.0;
            }

            painter->setFont(mi->font);
            painter->setPen(labelColor);
            const QRectF labelRect(textLeft, pill.top(), std::max<qreal>(10.0, textRight - textLeft), pill.height());
            const int textFlags = Qt::AlignVCenter | Qt::AlignLeft | Qt::TextHideMnemonic | Qt::TextSingleLine;
            const QString displayLabel = painter->fontMetrics().elidedText(
                stripMnemonicAmpersands(rawLabel), Qt::ElideRight, static_cast<int>(labelRect.width()));
            painter->drawText(labelRect, textFlags, displayLabel);

            painter->restore();
            return;
        }
        QProxyStyle::drawControl(element, opt, painter, widget);
    }
};

class ComboItemDelegate : public QStyledItemDelegate {
public:
    explicit ComboItemDelegate(QComboBox* combo, QObject* parent = nullptr)
        : QStyledItemDelegate(parent)
        , combo_(combo)
    {}

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        QSize s = QStyledItemDelegate::sizeHint(option, index);
        s.setHeight(std::max(option.fontMetrics.height() + 12, 30));
        s.setWidth(s.width() + 28);
        return s;
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        QStyleOptionViewItem opt = option;
        initStyleOption(&opt, index);

        const ThemeTokens& t = ThemeManager::instance().tokens();
        const bool selected = (opt.state & QStyle::State_Selected) != 0;
        const bool hovered = (opt.state & QStyle::State_MouseOver) != 0;
        const bool isCurrent = combo_ && (index.row() == combo_->currentIndex());

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);

        const QRect pill = opt.rect.adjusted(2, 1, -2, -1);
        if (selected) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(t.accent);
            painter->drawRoundedRect(pill, 5, 5);
        } else if (hovered) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(t.hover);
            painter->drawRoundedRect(pill, 5, 5);
        } else if (isCurrent) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(t.accentSoft);
            painter->drawRoundedRect(pill, 5, 5);
        }

        const QColor fg = selected ? t.accentText : (isCurrent ? t.accent : t.text);

        // Vector checkmark indicator on the left for the currently chosen option
        constexpr int kCheckArea = 22;
        if (isCurrent) {
            QPen pen(fg, 1.8);
            pen.setCapStyle(Qt::RoundCap);
            pen.setJoinStyle(Qt::RoundJoin);
            painter->setPen(pen);
            painter->setBrush(Qt::NoBrush);
            const qreal cx = pill.left() + 11.0;
            const qreal cy = pill.center().y() + 0.5;
            painter->drawPolyline(QPolygonF{
                QPointF(cx - 4.0, cy + 0.2),
                QPointF(cx - 1.2, cy + 3.0),
                QPointF(cx + 4.5, cy - 3.2)
            });
        }

        QFont f = opt.font;
        if (isCurrent || selected)
            f.setWeight(QFont::DemiBold);
        painter->setFont(f);
        painter->setPen(fg);

        const QRect textRect = pill.adjusted(kCheckArea + 4, 0, -8, 0);
        const QString elided = painter->fontMetrics().elidedText(opt.text, Qt::ElideRight, textRect.width());
        painter->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, elided);

        painter->restore();
    }

private:
    QPointer<QComboBox> combo_;
};

QString css(const QColor& c) {
    return c.alpha() == 255
        ? c.name()
        : QStringLiteral("rgba(%1,%2,%3,%4)")
              .arg(c.red())
              .arg(c.green())
              .arg(c.blue())
              .arg(c.alphaF(), 0, 'f', 3);
}

QColor withAlpha(QColor c, int a) {
    c.setAlpha(a);
    return c;
}

} // namespace

ThemeManager& ThemeManager::instance() {
    static QPointer<ThemeManager> m;
    if (!m) {
        m = new ThemeManager;
    }
    return *m;
}

ThemeManager::ThemeManager()
    : QObject(qApp)
{
    system_ = new SystemAppearance(QApplication::palette(), this);
    tokens_ = system_->prefersDark() ? darkTokens() : lightTokens();

    connect(system_, &SystemAppearance::changed, this, [this] {
        if (themeMode_ == ThemeMode::System)
            applyTheme();
    });

    if (qApp)
        qApp->installEventFilter(this);
}

void ThemeManager::setThemeMode(ThemeMode mode) {
    const bool modeChanged = (themeMode_ != mode);
    themeMode_ = mode;
    if (modeChanged)
        Q_EMIT themeModeChanged(mode);
    applyTheme();
}

bool ThemeManager::systemPrefersDark() const {
    return system_->prefersDark();
}

QString ThemeManager::systemDescription() const {
    return tr("%1, from %2")
        .arg(system_->prefersDark() ? tr("dark") : tr("light"), system_->source());
}

ThemeTokens ThemeManager::lightTokens() {
    ThemeTokens t;
    t.dark = false;
    t.window = QColor(0xf4, 0xf5, 0xf7);
    t.surface = QColor(0xff, 0xff, 0xff);
    t.surfaceAlt = QColor(0xf7, 0xf8, 0xfa);
    t.card = QColor(0xff, 0xff, 0xff);
    t.border = QColor(0xdd, 0xe0, 0xe5);
    t.borderStrong = QColor(0xc3, 0xc8, 0xd0);
    t.text = QColor(0x1d, 0x21, 0x27);
    t.textDim = QColor(0x5b, 0x63, 0x70);
    t.textFaint = QColor(0x9a, 0xa1, 0xab);
    t.accent = QColor(0x25, 0x63, 0xeb);
    t.accentHover = QColor(0x1d, 0x4f, 0xd8);
    t.accentText = Qt::white;
    t.accentSoft = withAlpha(QColor(0x25, 0x63, 0xeb), 28);
    t.selection = QColor(0xdb, 0xe6, 0xfd);
    t.hover = QColor(0xea, 0xec, 0xf0);
    t.pressed = QColor(0xdf, 0xe2, 0xe8);
    t.titleBar = QColor(0xea, 0xec, 0xef);
    t.titleBarInactive = QColor(0xf1, 0xf2, 0xf4);
    t.tooltipBg = QColor(0x22, 0x26, 0x2c);
    t.tooltipText = QColor(0xf4, 0xf5, 0xf7);
    t.scrollHandle = QColor(0xc6, 0xcb, 0xd3);
    t.scrollHandleHover = QColor(0xa9, 0xb0, 0xbb);
    t.danger = QColor(0xdc, 0x26, 0x26);
    t.warning = QColor(0xd9, 0x77, 0x06);
    t.success = QColor(0x05, 0x96, 0x69);
    return t;
}

ThemeTokens ThemeManager::darkTokens() {
    ThemeTokens t;
    t.dark = true;
    t.window = QColor(0x1b, 0x1c, 0x20);
    t.surface = QColor(0x22, 0x24, 0x29);
    t.surfaceAlt = QColor(0x26, 0x29, 0x2e);
    t.card = QColor(0x24, 0x26, 0x2b);
    t.border = QColor(0x32, 0x35, 0x3c);
    t.borderStrong = QColor(0x46, 0x4a, 0x53);
    t.text = QColor(0xe6, 0xe8, 0xec);
    t.textDim = QColor(0xa2, 0xa8, 0xb2);
    t.textFaint = QColor(0x6b, 0x71, 0x7b);
    t.accent = QColor(0x5b, 0x96, 0xff);
    t.accentHover = QColor(0x78, 0xa9, 0xff);
    t.accentText = Qt::white;
    t.accentSoft = withAlpha(QColor(0x5b, 0x96, 0xff), 46);
    t.selection = QColor(0x2a, 0x40, 0x66);
    t.hover = QColor(0x2b, 0x2e, 0x34);
    t.pressed = QColor(0x33, 0x37, 0x3e);
    t.titleBar = QColor(0x15, 0x16, 0x19);
    t.titleBarInactive = QColor(0x1b, 0x1c, 0x20);
    t.tooltipBg = QColor(0x31, 0x34, 0x3b);
    t.tooltipText = QColor(0xe6, 0xe8, 0xec);
    t.scrollHandle = QColor(0x41, 0x45, 0x4d);
    t.scrollHandleHover = QColor(0x58, 0x5d, 0x68);
    t.danger = QColor(0xf2, 0x5c, 0x5c);
    t.warning = QColor(0xf5, 0xa5, 0x24);
    t.success = QColor(0x34, 0xd3, 0x99);
    return t;
}

QColor ThemeManager::protocolColor(Protocol protocol, bool dark) {
    switch (protocol) {
        case Protocol::SFTP:    return dark ? QColor(0x60, 0xa5, 0xfa) : QColor(0x25, 0x63, 0xeb);
        case Protocol::SCP:     return dark ? QColor(0x22, 0xd3, 0xee) : QColor(0x08, 0x91, 0xb2);
        case Protocol::FTPS:    return dark ? QColor(0x34, 0xd3, 0x99) : QColor(0x05, 0x96, 0x69);
        case Protocol::FTP:     return dark ? QColor(0x94, 0xa3, 0xb8) : QColor(0x64, 0x74, 0x8b);
        case Protocol::S3:      return dark ? QColor(0xfb, 0x92, 0x3c) : QColor(0xd9, 0x77, 0x06);
        case Protocol::WebDAV:
        case Protocol::WebDAVS: return dark ? QColor(0xc0, 0x84, 0xfc) : QColor(0x7c, 0x3a, 0xed);
    }
    return dark ? QColor(0x60, 0xa5, 0xfa) : QColor(0x25, 0x63, 0xeb);
}

QPalette ThemeManager::paletteFor(const ThemeTokens& t) {
    QPalette p;
    auto both = [&p](QPalette::ColorRole r, const QColor& c) {
        p.setColor(QPalette::Active, r, c);
        p.setColor(QPalette::Inactive, r, c);
    };
    for (QPalette::ColorGroup g : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        p.setColor(g, QPalette::Window, t.window);
        p.setColor(g, QPalette::Base, t.surface);
        p.setColor(g, QPalette::AlternateBase, t.surfaceAlt);
        p.setColor(g, QPalette::Button, t.surface);
        p.setColor(g, QPalette::ToolTipBase, t.tooltipBg);
        p.setColor(g, QPalette::ToolTipText, t.tooltipText);
        p.setColor(g, QPalette::Light, t.dark ? t.borderStrong : Qt::white);
        p.setColor(g, QPalette::Midlight, t.dark ? t.border : t.surfaceAlt);
        p.setColor(g, QPalette::Mid, t.border);
        p.setColor(g, QPalette::Dark, t.borderStrong);
        p.setColor(g, QPalette::Shadow, t.dark ? QColor(0, 0, 0) : QColor(0x9a, 0xa1, 0xab));
        p.setColor(g, QPalette::Link, t.accent);
        p.setColor(g, QPalette::LinkVisited, t.accentHover);
        p.setColor(g, QPalette::BrightText, t.danger);
        p.setColor(g, QPalette::PlaceholderText, t.textFaint);
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
        p.setColor(g, QPalette::Accent, t.accent);
#endif
    }
    both(QPalette::WindowText, t.text);
    both(QPalette::Text, t.text);
    both(QPalette::ButtonText, t.text);
    both(QPalette::Highlight, t.selection);
    both(QPalette::HighlightedText, t.text);
    p.setColor(QPalette::Disabled, QPalette::WindowText, t.textFaint);
    p.setColor(QPalette::Disabled, QPalette::Text, t.textFaint);
    p.setColor(QPalette::Disabled, QPalette::ButtonText, t.textFaint);
    p.setColor(QPalette::Disabled, QPalette::Highlight, t.hover);
    p.setColor(QPalette::Disabled, QPalette::HighlightedText, t.textFaint);
    return p;
}

// Styled on top of Fusion. Deliberately omits ::item rules on QTreeView /
// QTableView / QListView so custom delegates and palette highlights stay crisp
// and fast.
QString ThemeManager::styleSheetFor(const ThemeTokens& t) {
    const QString mode = t.dark ? QStringLiteral("dark") : QStringLiteral("light");
    QString s = QStringLiteral(R"(
QMainWindow, QDialog { background: @window; }
QToolTip { background: @tooltipBg; color: @tooltipText; border: 1px solid @border; border-radius: 5px; padding: 5px 8px; }

/* Workspace containers */
QWidget#sidebarRail { background: @window; border-right: 1px solid @border; }
QWidget#paneCard { background: @surface; border: 1px solid @border; border-radius: 8px; }
QWidget#paneHeader { background: @surfaceAlt; border-bottom: 1px solid @border; border-top-left-radius: 7px; border-top-right-radius: 7px; }
QWidget#paneSubHeader { background: @surface; border-bottom: 1px solid @border; }
QWidget#paneFooter { background: @surfaceAlt; border-top: 1px solid @border; border-bottom-left-radius: 7px; border-bottom-right-radius: 7px; }
QWidget#transferDrawer { background: @surface; border-top: 1px solid @border; }
QWidget#transferHeader { background: @surfaceAlt; border-bottom: 1px solid @border; }
QWidget#statusTransferBar { background: @window; border-top: 1px solid @border; }
QFrame#quickConnectCard { background: @card; border: 1px solid @border; border-radius: 10px; }
QWidget#loadMoreBanner { background: @accentSoft; border-top: 1px solid @border; }

/* Settings dialog */
QWidget#settingsNavRail { background: @window; border-right: 1px solid @border; }
QFrame#settingsCard { background: @card; border: 1px solid @border; border-radius: 10px; }
QFrame#settingsDivider { background: @border; border: none; min-height: 1px; max-height: 1px; }
QFrame#settingsFooter { background: @window; border-top: 1px solid @border; }
QPushButton#settingsNavBtn { background: transparent; border: none; border-radius: 7px; padding: 8px 12px;
                             text-align: left; color: @textDim; font-weight: 500; }
QPushButton#settingsNavBtn:hover { background: @hover; color: @text; }
QPushButton#settingsNavBtn:checked { background: @accentSoft; color: @accent; font-weight: 600; }

/* Labels */
QLabel#dimLabel { color: @textDim; }
QLabel#faintLabel { color: @textFaint; }
QLabel#sectionTitle { color: @textDim; font-weight: 600; font-size: 11px; }
QLabel#paneTitle { color: @text; font-weight: 600; }
QLabel#settingsPageTitle { color: @text; font-size: 16px; font-weight: 600; }
QLabel#settingsPageSubtitle { color: @textDim; font-size: 12px; }
QLabel#settingsRowTitle { color: @text; font-weight: 500; }
QLabel#settingsRowHint { color: @textDim; font-size: 11px; }
QLabel#errorBanner { color: @danger; background: @surfaceAlt; border: 1px solid @danger; border-radius: 6px; padding: 6px 10px; }

/* Tabs */
QTabWidget::pane { border: none; border-top: 1px solid @border; top: -1px; }
QTabWidget#remoteTabs::pane { border: none; top: 0px; }
QTabBar { qproperty-drawBase: 0; background: @window; }
QTabBar::tab { background: transparent; color: @textDim; padding: 7px 14px; margin-right: 2px;
               border: none; border-bottom: 2px solid transparent; }
QTabBar::tab:hover { color: @text; background: @hover; border-top-left-radius: 6px; border-top-right-radius: 6px; }
QTabBar::tab:selected { color: @text; border-bottom: 2px solid @accent; }
QTabBar::close-button { image: url(:/theme/@mode/close.svg); subcontrol-position: right; padding: 2px; border-radius: 4px; }
QTabBar::close-button:hover { background: @hover; }

/* Toolbars & ToolButtons */
QToolBar { background: @window; border: none; border-bottom: 1px solid @border; spacing: 4px; padding: 4px 8px; }
QToolBar::separator { background: @border; width: 1px; margin: 6px 6px; }
QToolButton { background: transparent; color: @text; border: 1px solid transparent; border-radius: 6px; padding: 4px 9px; min-height: 20px; }
QToolButton:hover { background: @hover; }
QToolButton:pressed { background: @pressed; }
QToolButton:checked { background: @accentSoft; color: @accent; }
QToolButton:disabled { color: @textFaint; }
QToolButton::menu-indicator { image: none; width: 0px; }
QToolButton#iconBtn { padding: 4px 5px; border-radius: 5px; min-height: 20px; }
QToolButton#primaryToolBtn { background: @accent; color: @accentText; border: 1px solid @accent; border-radius: 6px; padding: 4px 11px; min-height: 20px; font-weight: 600; }
QToolButton#primaryToolBtn:hover { background: @accentHover; border-color: @accentHover; }
QToolButton#primaryToolBtn:pressed { background: @accent; }

/* Buttons */
QPushButton { background: @surface; color: @text; border: 1px solid @border; border-radius: 6px; padding: 5px 14px; }
QPushButton:hover { background: @hover; border-color: @borderStrong; }
QPushButton:pressed { background: @pressed; }
QPushButton:checked { background: @accentSoft; color: @accent; border-color: @accent; }
QPushButton:default { border-color: @accent; }
QPushButton:disabled { color: @textFaint; background: @window; border-color: @border; }
QPushButton#primary { background: @accent; color: @accentText; border-color: @accent; font-weight: 600; }
QPushButton#primary:hover { background: @accentHover; border-color: @accentHover; }
QPushButton#primary:disabled { background: @hover; color: @textFaint; border-color: @border; }
QPushButton#ghost { background: transparent; border: 1px solid transparent; padding: 4px 8px; color: @textDim; }
QPushButton#ghost:hover { background: @hover; color: @text; }
QPushButton#ghost:pressed { background: @pressed; }
QPushButton#crumbBtn { background: transparent; border: none; border-radius: 4px; padding: 2px 6px; color: @textDim; }
QPushButton#crumbBtn:hover { background: @hover; color: @text; }
QPushButton#crumbBtnCurrent { background: transparent; border: none; border-radius: 4px; padding: 2px 6px; color: @text; font-weight: 600; }
QPushButton#crumbBtnCurrent:hover { background: @hover; }
QPushButton#pillFilter { background: transparent; border: 1px solid transparent; border-radius: 5px; padding: 2px 9px; color: @textDim; font-size: 12px; }
QPushButton#pillFilter:hover { background: @hover; color: @text; }
QPushButton#pillFilter:checked { background: @accentSoft; color: @accent; border-color: transparent; font-weight: 600; }

/* Inputs */
QLineEdit { background: @surface; color: @text; border: 1px solid @border; border-radius: 6px; padding: 5px 8px;
            selection-background-color: @accent; selection-color: @accentText; }
QLineEdit:hover { border-color: @borderStrong; }
QLineEdit:focus { border-color: @accent; }
QLineEdit:read-only { background: @surfaceAlt; color: @textDim; }
QLineEdit:disabled { background: @window; color: @textFaint; }
QLineEdit QToolButton { background: transparent; border: none; border-radius: 0px; padding: 0px; margin: 0px; min-height: 0px; min-width: 0px; }
QLineEdit QToolButton:hover, QLineEdit QToolButton:pressed { background: transparent; border: none; }
QLineEdit#filterEdit { background: @surfaceAlt; border: 1px solid @border; border-radius: 6px; padding: 3px 8px; }
QLineEdit#filterEdit:focus { background: @surface; border-color: @accent; }

QComboBox { background: @surface; color: @text; border: 1px solid @border; border-radius: 6px; padding: 4px 28px 4px 10px; min-height: 20px; combobox-popup: 0; }
QComboBox:hover { border-color: @borderStrong; }
QComboBox:focus, QComboBox:on { border-color: @accent; }
QComboBox:disabled { background: @window; color: @textFaint; }
QComboBox QLineEdit { background: transparent; border: none; border-radius: 0px; padding: 0px; margin: 0px; }
QComboBox::drop-down { subcontrol-origin: padding; subcontrol-position: center right; width: 24px; border: none; }
QComboBox::down-arrow { image: url(:/theme/@mode/chevron-down.svg); width: 10px; height: 10px; }
QComboBox QAbstractItemView { background: @surface; color: @text; border: 1px solid @borderStrong; border-radius: 6px; padding: 4px; outline: none;
                              selection-background-color: @accent; selection-color: @accentText; }

QAbstractSpinBox { background: @surface; color: @text; border: 1px solid @border; border-radius: 6px; padding: 4px 6px 4px 8px; min-height: 20px; }
QAbstractSpinBox:hover { border-color: @borderStrong; }
QAbstractSpinBox:focus { border-color: @accent; }
QAbstractSpinBox:disabled { background: @window; color: @textFaint; }
QAbstractSpinBox::up-button, QAbstractSpinBox::down-button { subcontrol-origin: border; width: 20px; border: none; background: transparent; }
QAbstractSpinBox::up-button { subcontrol-position: top right; border-top-right-radius: 6px; }
QAbstractSpinBox::down-button { subcontrol-position: bottom right; border-bottom-right-radius: 6px; }
QAbstractSpinBox::up-button:hover, QAbstractSpinBox::down-button:hover { background: @hover; }
QAbstractSpinBox::up-arrow { image: url(:/theme/@mode/chevron-up.svg); width: 9px; height: 9px; }
QAbstractSpinBox::down-arrow { image: url(:/theme/@mode/chevron-down.svg); width: 9px; height: 9px; }

QCheckBox { color: @text; spacing: 8px; }
QCheckBox#rowCheck { spacing: 0px; }
QCheckBox::indicator { width: 16px; height: 16px; border: 1px solid @borderStrong; border-radius: 4px; background: @surface; }
QCheckBox::indicator:hover { border-color: @accent; }
QCheckBox::indicator:checked { background: @accent; border-color: @accent; image: url(:/theme/check.svg); }
QCheckBox::indicator:disabled { background: @window; border-color: @border; }

QGroupBox { background: @card; border: 1px solid @border; border-radius: 8px; margin-top: 16px; padding: 12px 10px 10px 10px; }
QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top left; left: 10px; top: 2px; padding: 0 4px; color: @textDim; font-weight: 600; }

/* Item views & headers */
QTreeView, QTableView, QListView, QTextBrowser, QTextEdit, QPlainTextEdit {
    background: @surface; alternate-background-color: @surfaceAlt; color: @text; border: 1px solid @border;
    selection-background-color: @selection; selection-color: @text; gridline-color: @border; outline: none; }
QTreeView#paneTree, QTreeView#sidebarTree, QTreeView#transferTree {
    border: none; background: @surface; }
QTreeView#sidebarTree {
    background: @window; alternate-background-color: @window; }
QHeaderView { background: @surface; border: none; }
QHeaderView::section { background: @surface; color: @textDim; border: none; border-bottom: 1px solid @border;
                       border-right: 1px solid @border; padding: 5px 8px; font-weight: 600; }
QHeaderView::section:last { border-right: none; }
QHeaderView::section:hover { background: @hover; color: @text; }
QHeaderView::up-arrow { image: url(:/theme/@mode/chevron-up.svg); width: 9px; height: 9px; subcontrol-position: center right; right: 4px; }
QHeaderView::down-arrow { image: url(:/theme/@mode/chevron-down.svg); width: 9px; height: 9px; subcontrol-position: center right; right: 4px; }
QTableCornerButton::section { background: @surface; border: none; }

/* Scrollbars */
QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
QScrollBar:horizontal { background: transparent; height: 10px; margin: 2px; }
QScrollBar::handle:vertical { background: @scrollHandle; border-radius: 4px; min-height: 32px; }
QScrollBar::handle:horizontal { background: @scrollHandle; border-radius: 4px; min-width: 32px; }
QScrollBar::handle:hover { background: @scrollHandleHover; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; border: none; }
QScrollBar::add-page, QScrollBar::sub-page { background: none; }

/* Menus are painted by CoveStyle for crisp spacing, right-aligned shortcuts, and vector indicators */

/* Splitters */
QSplitter::handle { background: @window; }
QSplitter::handle:hover { background: @accentSoft; }
QSplitter::handle:horizontal { width: 5px; }
QSplitter::handle:vertical { height: 5px; }

QStatusBar { background: @window; color: @textDim; border-top: 1px solid @border; }
QStatusBar::item { border: none; }
)");

    const std::pair<const char*, QColor> vars[] = {
        {"@window", t.window},
        {"@surfaceAlt", t.surfaceAlt},
        {"@surface", t.surface},
        {"@card", t.card},
        {"@borderStrong", t.borderStrong},
        {"@border", t.border},
        {"@textDim", t.textDim},
        {"@textFaint", t.textFaint},
        {"@text", t.text},
        {"@accentHover", t.accentHover},
        {"@accentText", t.accentText},
        {"@accentSoft", t.accentSoft},
        {"@accent", t.accent},
        {"@selection", t.selection},
        {"@hover", t.hover},
        {"@pressed", t.pressed},
        {"@tooltipBg", t.tooltipBg},
        {"@tooltipText", t.tooltipText},
        {"@scrollHandleHover", t.scrollHandleHover},
        {"@scrollHandle", t.scrollHandle},
        {"@danger", t.danger},
        {"@warning", t.warning},
        {"@success", t.success}
    };
    for (const auto& [name, color] : vars)
        s.replace(QLatin1String(name), css(color));
    s.replace(QLatin1String("@mode"), mode);
    return s;
}

void ThemeManager::applyTheme() {
    bool dark = false;
    switch (themeMode_) {
        case ThemeMode::Light:
            dark = false;
            break;
        case ThemeMode::Dark:
            dark = true;
            break;
        case ThemeMode::System:
        default:
            system_->setIgnoreQtColorScheme(false);
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
            QGuiApplication::styleHints()->unsetColorScheme();
#endif
            dark = system_->prefersDark();
            break;
    }
    applyTheme(dark);
}

void ThemeManager::applyTheme(bool dark) {
    if (applied_ && dark == appliedDark_)
        return;

    tokens_ = dark ? darkTokens() : lightTokens();
    if (!applied_) {
        if (QStyle* fusion = QStyleFactory::create(QStringLiteral("Fusion"))) {
            QApplication::setStyle(new CoveStyle(fusion));
        }
    }
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    if (themeMode_ != ThemeMode::System) {
        system_->setIgnoreQtColorScheme(true);
        QGuiApplication::styleHints()->setColorScheme(dark ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light);
    }
#endif
    QApplication::setPalette(paletteFor(tokens_));
    if (qApp)
        qApp->setStyleSheet(styleSheetFor(tokens_));
    applied_ = true;
    appliedDark_ = dark;
    QPixmapCache::clear();
    Q_EMIT themeChanged(dark);
}

bool ThemeManager::eventFilter(QObject* o, QEvent* e) {
    if (e->type() == QEvent::Polish) {
        if (auto* menu = qobject_cast<QMenu*>(o)) {
            menu->setAttribute(Qt::WA_TranslucentBackground);
            menu->setWindowFlag(Qt::FramelessWindowHint);
            menu->setWindowFlag(Qt::NoDropShadowWindowHint);
        } else if (auto* combo = qobject_cast<QComboBox*>(o)) {
            if (!combo->property("coveStyledCombo").toBool()) {
                combo->setProperty("coveStyledCombo", true);
                if (QAbstractItemView* view = combo->view()) {
                    view->setItemDelegate(new ComboItemDelegate(combo, view));
                    view->setMouseTracking(true);
                }
            }
        }
    }
    return QObject::eventFilter(o, e);
}

} // namespace cove
