#include "artprovider.h"

#include <QColor>
#include <QPainter>
#include <QPainterPath>
#include <QUrl>
#include <QVector>

#include <algorithm>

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
    m_paletteCache.remove(id);
}

void ArtProvider::clear()
{
    QMutexLocker lock(&m_mutex);
    m_covers.clear();
    m_blurCache.clear();
    m_roundedCache.clear();
    m_paletteCache.clear();
}

QVariantList ArtProvider::palette(const QString& id) const
{
    if (id.isEmpty())
        return {};
    QMutexLocker lock(&m_mutex);
    auto cached = m_paletteCache.find(id);
    if (cached != m_paletteCache.end())
        return *cached;
    auto cover = m_covers.find(id);
    if (cover == m_covers.end())
        return {};
    const QVariantList result = makePalette(*cover);
    m_paletteCache.insert(id, result);
    return result;
}

QVariantList ArtProvider::makePalette(const QImage& source)
{
    if (source.isNull())
        return {};
    // 24x24 sample is 576 pixels: quick enough to run on demand.
    const QImage tiny = source.scaled(24, 24, Qt::IgnoreAspectRatio, Qt::FastTransformation)
                            .convertToFormat(QImage::Format_ARGB32);

    double weight[13] = {};
    double sumR[13] = {};
    double sumG[13] = {};
    double sumB[13] = {};

    for (int y = 0; y < tiny.height(); ++y) {
        const QRgb* line = reinterpret_cast<const QRgb*>(tiny.constScanLine(y));
        for (int x = 0; x < tiny.width(); ++x) {
            const QRgb px = line[x];
            if (qAlpha(px) < 128)
                continue;
            const QColor c = QColor::fromRgb(px);
            float h = 0.0f, s = 0.0f, v = 0.0f, a = 0.0f;
            c.getHsvF(&h, &s, &v, &a);
            if (v < 0.05f)
                continue;
            int bin = 12;
            double w = (0.2 + v) * 0.35;
            if (s >= 0.12f) {
                bin = int(h * 12.0f) % 12;
                if (bin < 0)
                    bin += 12;
                w = (0.2 + s) * (0.15 + v);
            }
            weight[bin] += w;
            sumR[bin] += c.redF() * w;
            sumG[bin] += c.greenF() * w;
            sumB[bin] += c.blueF() * w;
        }
    }

    struct Bucket {
        double weight;
        QColor color;
    };
    QVector<Bucket> buckets;
    for (int b = 0; b < 13; ++b) {
        if (weight[b] > 0.0) {
            buckets.push_back({weight[b],
                               QColor::fromRgbF(sumR[b] / weight[b], sumG[b] / weight[b],
                                                sumB[b] / weight[b])});
        }
    }
    std::sort(buckets.begin(), buckets.end(), [](const Bucket& lhs, const Bucket& rhs) {
        return lhs.weight > rhs.weight;
    });

    QVector<QColor> chosen;
    for (const Bucket& bucket : buckets) {
        if (chosen.size() >= 3)
            break;
        bool close = false;
        for (const QColor& existing : chosen) {
            const int dr = bucket.color.red() - existing.red();
            const int dg = bucket.color.green() - existing.green();
            const int db = bucket.color.blue() - existing.blue();
            if (dr * dr + dg * dg + db * db < 5500) {
                close = true;
                break;
            }
        }
        if (!close)
            chosen.push_back(bucket.color);
    }

    // Make sure we always have three stops: derive shades from the first colour.
    while (chosen.size() < 3) {
        const QColor base = chosen.isEmpty() ? QColor(QStringLiteral("#243b7a")) : chosen.first();
        float h = 0.0f, s = 0.0f, v = 0.0f, a = 0.0f;
        base.getHsvF(&h, &s, &v, &a);
        if (h < 0.0f) {
            h = 0.58f;
            s = 0.45f;
            v = 0.45f;
        }
        if (chosen.size() == 1) {
            s = qMin(1.0f, s * 1.1f + 0.08f);
            v = qBound(0.22f, v * 1.3f + 0.05f, 0.72f);
        } else {
            v = qBound(0.16f, v * 0.72f, 0.55f);
        }
        chosen.push_back(QColor::fromHsvF(h, s, v));
    }

    QVariantList result;
    result.reserve(3);
    for (QColor c : chosen) {
        float h = 0.0f, s = 0.0f, v = 0.0f, a = 0.0f;
        c.getHsvF(&h, &s, &v, &a);
        if (h >= 0.0f) {
            if (s > 0.05f)
                s = qMin(1.0f, s * 1.3f + 0.08f);
            v = qBound(0.28f, v, 0.66f);
            if (s <= 0.05f)
                v = qBound(0.28f, v, 0.45f);
            c = QColor::fromHsvF(h, s, v);
        }
        result.append(c);
    }
    return result;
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
