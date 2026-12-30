#include "ui/theme/IconProvider.hpp"

#include "core/utils/ThemeManager.hpp"

#include <QFile>
#include <QHash>
#include <QIconEngine>
#include <QPainter>
#include <QPixmap>
#include <QPixmapCache>
#include <QSvgRenderer>

#include <algorithm>
#include <cmath>

namespace cove::icons {

namespace {

const QByteArray& loadSvgBytes(const QString& name) {
    static QHash<QString, QByteArray> svgCache;
    auto it = svgCache.constFind(name);
    if (it != svgCache.constEnd()) {
        return *it;
    }

    QByteArray bytes;
    QFile f(QStringLiteral(":/icons/%1.svg").arg(name));
    if (f.open(QIODevice::ReadOnly)) {
        bytes = f.readAll();
    }
    return *svgCache.insert(name, std::move(bytes));
}

QPixmap renderRecoloredSvg(const QString& name, const QByteArray& rawSvg,
                           const QColor& color, const QSize& logicalSize, qreal dpr) {
    if (rawSvg.isEmpty() || !logicalSize.isValid() || logicalSize.isEmpty())
        return {};

    const qreal scale = std::max<qreal>(1.0, dpr);
    const QSize pixelSize(
        std::max(1, static_cast<int>(std::lround(logicalSize.width() * scale))),
        std::max(1, static_cast<int>(std::lround(logicalSize.height() * scale))));

    const QString cacheKey = QStringLiteral("cove:svg:%1:%2:%3x%4@%5")
        .arg(name,
             color.isValid() ? color.name(QColor::HexArgb) : QStringLiteral("orig"))
        .arg(pixelSize.width())
        .arg(pixelSize.height())
        .arg(static_cast<int>(std::lround(scale * 100.0)));

    QPixmap cached;
    if (QPixmapCache::find(cacheKey, &cached)) {
        return cached;
    }

    QByteArray colored = rawSvg;
    if (color.isValid()) {
        const QByteArray hex = color.name(QColor::HexRgb).toLatin1();
        colored.replace("#5a5a5a", hex);
        colored.replace("#5A5A5A", hex);
    }

    QSvgRenderer renderer(colored);
    if (!renderer.isValid())
        return {};

    QImage img(pixelSize, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    renderer.render(&painter, QRectF(0, 0, pixelSize.width(), pixelSize.height()));
    painter.end();

    QPixmap pm = QPixmap::fromImage(std::move(img));
    pm.setDevicePixelRatio(scale);
    QPixmapCache::insert(cacheKey, pm);
    return pm;
}

class ThemedSvgIconEngine : public QIconEngine {
public:
    ThemedSvgIconEngine(QString name, QColor explicitTint, bool dim, bool keepOriginalColors = false)
        : name_(std::move(name))
        , rawSvg_(loadSvgBytes(name_))
        , explicitTint_(explicitTint)
        , dim_(dim)
        , keepOriginalColors_(keepOriginalColors)
    {}

    QIconEngine* clone() const override {
        return new ThemedSvgIconEngine(name_, explicitTint_, dim_, keepOriginalColors_);
    }

    QSize actualSize(const QSize& size, QIcon::Mode, QIcon::State) override {
        return size;
    }

    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override {
        return scaledPixmap(size, mode, state, 1.0);
    }

    QPixmap scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State state, qreal scale) override {
        return renderRecoloredSvg(name_, rawSvg_, resolveColor(mode, state), size, scale);
    }

    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override {
        if (!painter || rect.isEmpty())
            return;
        const qreal dpr = painter->device() ? painter->device()->devicePixelRatioF() : 1.0;
        const QPixmap pm = scaledPixmap(rect.size(), mode, state, dpr);
        if (!pm.isNull())
            painter->drawPixmap(rect, pm);
    }

private:
    QColor resolveColor(QIcon::Mode mode, QIcon::State state) const {
        if (keepOriginalColors_)
            return {};
        const ThemeTokens& t = ThemeManager::instance().tokens();
        if (mode == QIcon::Disabled)
            return t.textFaint;
        if (mode == QIcon::Selected)
            return t.accentText;
        if (explicitTint_.isValid())
            return explicitTint_;
        if (state == QIcon::On)
            return t.accent;
        return dim_ ? t.textDim : t.text;
    }

    QString name_;
    QByteArray rawSvg_;
    QColor explicitTint_;
    bool dim_ = false;
    bool keepOriginalColors_ = false;
};

class DotIconEngine : public QIconEngine {
public:
    DotIconEngine(QColor color, int diameter)
        : color_(color)
        , diameter_(diameter)
    {}

    QIconEngine* clone() const override { return new DotIconEngine(color_, diameter_); }

    QSize actualSize(const QSize& size, QIcon::Mode, QIcon::State) override { return size; }

    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override {
        return scaledPixmap(size, mode, state, 1.0);
    }

    QPixmap scaledPixmap(const QSize& size, QIcon::Mode, QIcon::State, qreal scale) override {
        const qreal dpr = std::max<qreal>(1.0, scale);
        QImage img(std::max(1, static_cast<int>(std::lround(size.width() * dpr))),
                   std::max(1, static_cast<int>(std::lround(size.height() * dpr))),
                   QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        img.setDevicePixelRatio(dpr);
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        const qreal d = std::max<qreal>(1.0, std::min<qreal>(diameter_, std::min(size.width(), size.height()) - 2.0));
        const QRectF r((size.width() - d) / 2.0, (size.height() - d) / 2.0, d, d);
        p.setPen(Qt::NoPen);
        p.setBrush(color_);
        p.drawEllipse(r);
        p.end();
        QPixmap pm = QPixmap::fromImage(img);
        pm.setDevicePixelRatio(dpr);
        return pm;
    }

    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override {
        if (!painter || rect.isEmpty())
            return;
        const qreal dpr = painter->device() ? painter->device()->devicePixelRatioF() : 1.0;
        painter->drawPixmap(rect, scaledPixmap(rect.size(), mode, state, dpr));
    }

private:
    QColor color_;
    int diameter_;
};

} // namespace

QIcon themed(const QString& name, bool dim) {
    return QIcon(new ThemedSvgIconEngine(name, QColor(), dim));
}

QIcon tinted(const QString& name, const QColor& color) {
    return QIcon(new ThemedSvgIconEngine(name, color, false));
}

QIcon fileType(FileType type) {
    switch (type) {
        case FileType::Directory:
            return QIcon(new ThemedSvgIconEngine(QStringLiteral("folder"), QColor(), false, true));
        case FileType::Symlink:
            return QIcon(new ThemedSvgIconEngine(QStringLiteral("link"), QColor(), false, false));
        case FileType::File:
        case FileType::Unknown:
        default:
            return QIcon(new ThemedSvgIconEngine(QStringLiteral("file"), QColor(), true, false));
    }
}

QIcon statusDot(const QColor& color, int diameter) {
    return QIcon(new DotIconEngine(color, diameter));
}

} // namespace cove::icons
