#include "artprovider.h"

#include <QColor>
#include <QPainter>
#include <QPainterPath>
#include <QUrl>

ArtProvider::ArtProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

void ArtProvider::setCover(const QString& id, const QImage& image)
{
    if (id.isEmpty() || image.isNull())
        return;
    QMutexLocker lock(&m_mutex);
    m_covers.insert(id, image);
    m_blurCache.remove(id);
}

void ArtProvider::clear()
{
    QMutexLocker lock(&m_mutex);
    m_covers.clear();
    m_blurCache.clear();
    m_roundedCache.clear();
}

bool ArtProvider::hasCover(const QString& id) const
{
    QMutexLocker lock(&m_mutex);
    return m_covers.contains(id);
}

QImage ArtProvider::makeBlurred(const QImage& source)
{
    if (source.isNull())
        return {};
    // Downscale hard, boost the colors a little, then smooth back up: cheap and
    // gives a rich color wash that still reads as the album art.
    QImage tiny = source.scaled(18, 18, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                      .convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < tiny.height(); ++y) {
        for (int x = 0; x < tiny.width(); ++x) {
            QColor c = tiny.pixelColor(x, y);
            float h = 0.0f, s = 0.0f, v = 0.0f, a = 0.0f;
            c.getHsvF(&h, &s, &v, &a);
            if (h >= 0.0f) {
                s = qMin(1.0f, s * 1.35f);
                v = qMin(1.0f, v * 1.16f);
                c.setHsvF(h, s, v, a);
                tiny.setPixelColor(x, y, c);
            }
        }
    }
    return tiny.scaled(240, 240, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

QImage ArtProvider::requestImage(const QString& rawId, QSize* size, const QSize& requestedSize)
{
    // QML percent-encodes characters such as '|' in image:// URLs.
    const QString id = QUrl::fromPercentEncoding(rawId.toUtf8());
    bool blurred = false;
    qreal cornerFraction = -1.0;
    QString artId = id;

    if (id.startsWith(QStringLiteral("blur|"))) {
        blurred = true;
        artId = id.mid(5);
    } else if (id.startsWith(QStringLiteral("blurcover:"))) {
        blurred = true;
        const int second = id.indexOf(QLatin1Char(':'), 10);
        if (second > 0) {
            cornerFraction = id.mid(10, second - 10).toDouble();
            artId = id.mid(second + 1);
        }
    } else if (id.startsWith(QStringLiteral("cover:"))) {
        const int second = id.indexOf(QLatin1Char(':'), 6);
        if (second > 0) {
            cornerFraction = id.mid(6, second - 6).toDouble();
            artId = id.mid(second + 1);
        }
    }

    QImage source;
    {
        QMutexLocker lock(&m_mutex);
        auto cover = m_covers.find(artId);
        if (cover == m_covers.end())
            return {};
        if (blurred) {
            auto it = m_blurCache.find(artId);
            if (it == m_blurCache.end()) {
                it = m_blurCache.insert(artId, makeBlurred(*cover));
            }
            source = *it;
        } else {
            source = *cover;
        }
    }

    if (cornerFraction < 0.0) {
        QImage result = source;
        if (!requestedSize.isEmpty()) {
            result = source.scaled(requestedSize, Qt::KeepAspectRatioByExpanding,
                                   Qt::SmoothTransformation);
        }
        if (size)
            *size = result.size();
        return result;
    }

    // Rounded cover: crop to the requested aspect ratio, then clip the corners.
    const QSize target = requestedSize.isEmpty() ? QSize(512, 512) : requestedSize;
    const QString cacheKey = artId + (blurred ? QStringLiteral("~b") : QString()) +
                             QLatin1Char('@') + QString::number(target.width()) +
                             QLatin1Char('x') + QString::number(target.height()) +
                             QLatin1Char('#') + QString::number(cornerFraction, 'f', 4);
    {
        QMutexLocker lock(&m_mutex);
        auto it = m_roundedCache.find(cacheKey);
        if (it != m_roundedCache.end()) {
            if (size)
                *size = it->size();
            return *it;
        }
    }

    QImage result(target, QImage::Format_ARGB32_Premultiplied);
    result.fill(Qt::transparent);
    {
        QPainter p(&result);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        const int side = qMin(target.width(), target.height());
        const qreal radius = qBound<qreal>(0.0, cornerFraction, 0.5) * side;
        QPainterPath path;
        path.addRoundedRect(QRectF(0.5, 0.5, target.width() - 1.0, target.height() - 1.0),
                            radius, radius);
        p.setClipPath(path);

        const qreal targetAspect = qreal(target.width()) / qreal(target.height());
        const qreal sourceAspect = qreal(source.width()) / qreal(source.height());
        QRectF srcRect(0, 0, source.width(), source.height());
        if (sourceAspect > targetAspect) {
            const qreal w = source.height() * targetAspect;
            srcRect = QRectF((source.width() - w) / 2.0, 0, w, source.height());
        } else {
            const qreal h = source.width() / targetAspect;
            srcRect = QRectF(0, (source.height() - h) / 2.0, source.width(), h);
        }
        p.drawImage(QRectF(0, 0, target.width(), target.height()), source, srcRect);
    }

    {
        QMutexLocker lock(&m_mutex);
        m_roundedCache.insert(cacheKey, result);
    }
    if (size)
        *size = result.size();
    return result;
}
