#pragma once

#include <QFileInfo>
#include <QHash>
#include <QMimeDatabase>
#include <QMimeType>
#include <QString>

namespace cove {

inline QString mimeTypeForFileName(const QString& fileName) {
    const QString ext = QFileInfo(fileName).suffix().toLower();
    if (!ext.isEmpty()) {
        // Curated table for web/static-site and common object-storage types so
        // S3/R2/WebDAV uploads always get standards-compliant Content-Type headers
        // consistently across Linux, macOS, and Windows.
        static const QHash<QString, QString> kExtMap = {
            // Web documents & stylesheets
            { QStringLiteral("html"),        QStringLiteral("text/html; charset=utf-8") },
            { QStringLiteral("htm"),         QStringLiteral("text/html; charset=utf-8") },
            { QStringLiteral("xhtml"),       QStringLiteral("application/xhtml+xml; charset=utf-8") },
            { QStringLiteral("css"),         QStringLiteral("text/css; charset=utf-8") },
            { QStringLiteral("js"),          QStringLiteral("text/javascript; charset=utf-8") },
            { QStringLiteral("mjs"),         QStringLiteral("text/javascript; charset=utf-8") },
            { QStringLiteral("cjs"),         QStringLiteral("text/javascript; charset=utf-8") },
            { QStringLiteral("ts"),          QStringLiteral("text/typescript; charset=utf-8") },
            { QStringLiteral("jsx"),         QStringLiteral("text/javascript; charset=utf-8") },
            { QStringLiteral("tsx"),         QStringLiteral("text/typescript; charset=utf-8") },
            { QStringLiteral("map"),         QStringLiteral("application/json; charset=utf-8") },
            { QStringLiteral("json"),        QStringLiteral("application/json; charset=utf-8") },
            { QStringLiteral("webmanifest"), QStringLiteral("application/manifest+json; charset=utf-8") },
            { QStringLiteral("xml"),         QStringLiteral("application/xml; charset=utf-8") },
            { QStringLiteral("rss"),         QStringLiteral("application/rss+xml; charset=utf-8") },
            { QStringLiteral("atom"),        QStringLiteral("application/atom+xml; charset=utf-8") },
            { QStringLiteral("wasm"),        QStringLiteral("application/wasm") },

            // Plain text & structured text
            { QStringLiteral("txt"),         QStringLiteral("text/plain; charset=utf-8") },
            { QStringLiteral("md"),          QStringLiteral("text/markdown; charset=utf-8") },
            { QStringLiteral("markdown"),    QStringLiteral("text/markdown; charset=utf-8") },
            { QStringLiteral("csv"),         QStringLiteral("text/csv; charset=utf-8") },
            { QStringLiteral("tsv"),         QStringLiteral("text/tab-separated-values; charset=utf-8") },
            { QStringLiteral("yaml"),        QStringLiteral("text/yaml; charset=utf-8") },
            { QStringLiteral("yml"),         QStringLiteral("text/yaml; charset=utf-8") },
            { QStringLiteral("toml"),        QStringLiteral("application/toml; charset=utf-8") },
            { QStringLiteral("ics"),         QStringLiteral("text/calendar; charset=utf-8") },
            { QStringLiteral("vtt"),         QStringLiteral("text/vtt; charset=utf-8") },

            // Images
            { QStringLiteral("svg"),         QStringLiteral("image/svg+xml") },
            { QStringLiteral("svgz"),        QStringLiteral("image/svg+xml") },
            { QStringLiteral("png"),         QStringLiteral("image/png") },
            { QStringLiteral("jpg"),         QStringLiteral("image/jpeg") },
            { QStringLiteral("jpeg"),        QStringLiteral("image/jpeg") },
            { QStringLiteral("gif"),         QStringLiteral("image/gif") },
            { QStringLiteral("webp"),        QStringLiteral("image/webp") },
            { QStringLiteral("avif"),        QStringLiteral("image/avif") },
            { QStringLiteral("ico"),         QStringLiteral("image/x-icon") },
            { QStringLiteral("bmp"),         QStringLiteral("image/bmp") },
            { QStringLiteral("tif"),         QStringLiteral("image/tiff") },
            { QStringLiteral("tiff"),        QStringLiteral("image/tiff") },
            { QStringLiteral("heic"),        QStringLiteral("image/heic") },
            { QStringLiteral("heif"),        QStringLiteral("image/heif") },

            // Fonts
            { QStringLiteral("woff2"),       QStringLiteral("font/woff2") },
            { QStringLiteral("woff"),        QStringLiteral("font/woff") },
            { QStringLiteral("ttf"),         QStringLiteral("font/ttf") },
            { QStringLiteral("otf"),         QStringLiteral("font/otf") },
            { QStringLiteral("eot"),         QStringLiteral("application/vnd.ms-fontobject") },

            // Audio & video
            { QStringLiteral("mp3"),         QStringLiteral("audio/mpeg") },
            { QStringLiteral("ogg"),         QStringLiteral("audio/ogg") },
            { QStringLiteral("oga"),         QStringLiteral("audio/ogg") },
            { QStringLiteral("opus"),        QStringLiteral("audio/opus") },
            { QStringLiteral("wav"),         QStringLiteral("audio/wav") },
            { QStringLiteral("flac"),        QStringLiteral("audio/flac") },
            { QStringLiteral("m4a"),         QStringLiteral("audio/mp4") },
            { QStringLiteral("aac"),         QStringLiteral("audio/aac") },
            { QStringLiteral("mp4"),         QStringLiteral("video/mp4") },
            { QStringLiteral("m4v"),         QStringLiteral("video/mp4") },
            { QStringLiteral("webm"),        QStringLiteral("video/webm") },
            { QStringLiteral("ogv"),         QStringLiteral("video/ogg") },
            { QStringLiteral("mov"),         QStringLiteral("video/quicktime") },
            { QStringLiteral("mkv"),         QStringLiteral("video/x-matroska") },
            { QStringLiteral("m3u8"),        QStringLiteral("application/vnd.apple.mpegurl") },

            // Documents & archives
            { QStringLiteral("pdf"),         QStringLiteral("application/pdf") },
            { QStringLiteral("zip"),         QStringLiteral("application/zip") },
            { QStringLiteral("gz"),          QStringLiteral("application/gzip") },
            { QStringLiteral("tgz"),         QStringLiteral("application/gzip") },
            { QStringLiteral("tar"),         QStringLiteral("application/x-tar") },
            { QStringLiteral("bz2"),         QStringLiteral("application/x-bzip2") },
            { QStringLiteral("xz"),          QStringLiteral("application/x-xz") },
            { QStringLiteral("zst"),         QStringLiteral("application/zstd") },
            { QStringLiteral("7z"),          QStringLiteral("application/x-7z-compressed") },
            { QStringLiteral("rar"),         QStringLiteral("application/vnd.rar") },
            { QStringLiteral("dmg"),         QStringLiteral("application/x-apple-diskimage") },
            { QStringLiteral("deb"),         QStringLiteral("application/vnd.debian.binary-package") },
            { QStringLiteral("rpm"),         QStringLiteral("application/x-rpm") },
            { QStringLiteral("apk"),         QStringLiteral("application/vnd.android.package-archive") },
            { QStringLiteral("exe"),         QStringLiteral("application/vnd.microsoft.portable-executable") },
            { QStringLiteral("msi"),         QStringLiteral("application/x-msi") },
        };

        auto it = kExtMap.constFind(ext);
        if (it != kExtMap.constEnd()) {
            return it.value();
        }
    }

    QMimeDatabase db;
    const QMimeType mime = db.mimeTypeForFile(fileName, QMimeDatabase::MatchExtension);
    if (mime.isValid() && !mime.isDefault() && !mime.name().isEmpty()) {
        return mime.name();
    }

    return QStringLiteral("application/octet-stream");
}

inline QString mimeTypeForUpload(const QString& remotePath, const QString& localPath) {
    if (!QFileInfo(remotePath).suffix().isEmpty()) {
        return mimeTypeForFileName(remotePath);
    }
    return mimeTypeForFileName(localPath);
}

} // namespace cove
