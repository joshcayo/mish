#pragma once

#include <QHash>
#include <QImage>
#include <QMutex>
#include <QQuickImageProvider>
#include <QVariantList>

// Serves album art to QML as image://art/...
//
//   image://art/<artId>              full cover (used for blur sources and previews)
//   image://art/blur|<artId>         small soft-blurred cover for backdrops
//   image://art/cover:<frac>:<id>    cover cropped to the requested size with rounded
//                                    corners (frac = corner radius / shorter side)
class ArtProvider : public QQuickImageProvider
{
public:
    ArtProvider();

    void setCover(const QString& id, const QImage& image);
    void clear();
    bool hasCover(const QString& id) const;

    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;

    // Three quick accent colours from the cover art (cached, empty if missing).
    QVariantList palette(const QString& id) const;

    static QImage makeBlurred(const QImage& source);

private:
    static QVariantList makePalette(const QImage& source);

    mutable QMutex m_mutex;
    QHash<QString, QImage> m_covers;
    QHash<QString, QImage> m_blurCache;
    QHash<QString, QImage> m_roundedCache;
    mutable QHash<QString, QVariantList> m_paletteCache;
};
