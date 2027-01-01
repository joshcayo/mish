#include "specialmedia.h"

#include <QPainter>
#include <QPainterPath>
#include <QSettings>
#include <QUrl>

#include <algorithm>
#include <cmath>

namespace mish {

namespace {

bool eqiTrim(const QString& a, const QString& b)
{
    return a.trimmed().compare(b, Qt::CaseInsensitive) == 0;
}

constexpr double kTickSeconds = 1.0 / 30.0;

} // namespace

SpecialMedia::SpecialMedia(AudioPlayer* player, QObject* parent)
    : QObject(parent), m_player(player)
{
    QSettings settings(QStringLiteral("mish"), QStringLiteral("mish"));
    m_artistModesEnabled = settings.value(QStringLiteral("specialArtistModesEnabled"), true).toBool();
    m_smileWallEnabled = settings.value(QStringLiteral("smileWallEnabled"), true).toBool();

    if (m_player) {
        connect(m_player, &AudioPlayer::currentChanged, this, &SpecialMedia::refreshMode);
        connect(m_player, &AudioPlayer::playingChanged, this, &SpecialMedia::refreshMode);
    }

    connect(&m_timer, &QTimer::timeout, this, &SpecialMedia::tick);
    m_timer.setTimerType(Qt::PreciseTimer);
    m_timer.start(33);

    refreshMode();
}

void SpecialMedia::setArtistModesEnabled(bool enabled)
{
    if (m_artistModesEnabled == enabled)
        return;
    m_artistModesEnabled = enabled;
    QSettings settings(QStringLiteral("mish"), QStringLiteral("mish"));
    settings.setValue(QStringLiteral("specialArtistModesEnabled"), enabled);
    emit settingsChanged();
    refreshMode();
}

void SpecialMedia::setSmileWallEnabled(bool enabled)
{
    if (m_smileWallEnabled == enabled)
        return;
    m_smileWallEnabled = enabled;
    QSettings settings(QStringLiteral("mish"), QStringLiteral("mish"));
    settings.setValue(QStringLiteral("smileWallEnabled"), enabled);
    emit settingsChanged();
    refreshMode();
}

void SpecialMedia::refreshMode()
{
    int next = 0;
    if (m_artistModesEnabled && m_player && m_player->hasTrack()) {
        const QString title = m_player->title();
        const QString artist = m_player->artist();
        const QString album = m_player->album();

        if (m_smileWallEnabled && eqiTrim(album, QStringLiteral("SMILE! :D plus+"))) {
            next = 5;
        } else if (eqiTrim(title, QStringLiteral("Beauty Sleep")) &&
                   eqiTrim(artist, QStringLiteral("Jane Remover"))) {
            next = 4;
        } else if (eqiTrim(title, QStringLiteral("Do It")) &&
                   eqiTrim(artist, QStringLiteral("underscores"))) {
            next = 3;
        } else if (eqiTrim(artist, QStringLiteral("underscores"))) {
            next = 1;
        } else if (eqiTrim(artist, QStringLiteral("Jane Remover"))) {
            next = 2;
        }
    }

    if (next == m_mode)
        return;
    m_mode = next;
    if (m_mode == 4)
        m_beautyClock = 0.0;
    ensureMedia();
    emit modeChanged();
}

void SpecialMedia::ensureMedia()
{
    bool loaded = false;
    if (m_mode == 3 && !m_doItTried) {
        m_doItTried = true;
        m_hasDoIt = m_doIt.load(QStringLiteral(":/backgrounds/doItVideo.mishvid"));
        if (m_hasDoIt)
            loaded = m_doIt.showSeconds(0.0);
        emit mediaChanged();
    }
    if (m_mode == 4 && !m_beautyTried) {
        m_beautyTried = true;
        m_hasBeauty = m_beauty.load(QStringLiteral(":/backgrounds/beautysleep.mishvid"));
        if (m_hasBeauty)
            loaded = m_beauty.showSeconds(0.0) || loaded;
        emit mediaChanged();
    }
    if (loaded) {
        ++m_frameSerial;
        emit frameChanged();
    }
}

void SpecialMedia::tick()
{
    m_clock += kTickSeconds;

    bool frameDidChange = false;
    if (m_mode == 3 && m_hasDoIt && m_player) {
        if (m_doIt.showSeconds(m_player->position()))
            frameDidChange = true;
    } else if (m_mode == 4 && m_hasBeauty && m_player) {
        if (m_player->playing())
            m_beautyClock += kTickSeconds;
        if (m_beauty.showSeconds(m_beautyClock))
            frameDidChange = true;
    }
    if (frameDidChange) {
        ++m_frameSerial;
        emit frameChanged();
    }

    // Beat pulse / BPM estimate (same idea as the mobile MishBeatDetector).
    if (m_player && m_player->playing()) {
        const float bass = m_player->bassLevel();
        m_bassHistory.push_back(bass);
        while (m_bassHistory.size() > 120)
            m_bassHistory.pop_front();
        float avg = 0.0f;
        for (float v : m_bassHistory)
            avg += v;
        if (!m_bassHistory.empty())
            avg /= float(m_bassHistory.size());
        const float rise = bass - avg;
        const float thr = std::max(0.025f, avg * 0.35f);
        if (rise > thr && m_clock - m_lastBeatTime > 0.25) {
            const double interval = m_clock - m_lastBeatTime;
            m_lastBeatTime = m_clock;
            m_beatPulse = std::max(0.0, std::min(1.0, double(rise) * 8.0));
            if (interval > 0.33 && interval < 1.0) {
                const double est = 60.0 / interval;
                m_bpm = m_bpm > 0.0 ? (m_bpm * 0.7 + est * 0.3) : est;
            }
        }
    }
    const double beforePulse = m_beatPulse;
    const double beforeBpm = m_bpm;
    m_beatPulse *= 0.92;
    if (std::abs(beforePulse - m_beatPulse) > 0.0005 || std::abs(beforeBpm - m_bpm) > 0.01)
        emit beatChanged();
}

SpecialImageProvider::SpecialImageProvider(SpecialMedia* media)
    : QQuickImageProvider(QQuickImageProvider::Image), m_media(media)
{
}

QImage SpecialImageProvider::requestImage(const QString& rawId, QSize* size, const QSize& requestedSize)
{
    if (!m_media)
        return {};
    const QString id = QUrl::fromPercentEncoding(rawId.toUtf8());

    QImage source;
    qreal cornerFraction = -1.0;

    if (id.startsWith(QStringLiteral("doit-"))) {
        const QStringList parts = id.mid(5).split(QLatin1Char('-'));
        if (!parts.isEmpty())
            cornerFraction = parts[0].toDouble();
        source = m_media->doItFrame();
    } else if (id.startsWith(QStringLiteral("beauty-"))) {
        source = m_media->beautyFrame();
    }

    if (source.isNull())
        return {};

    const QSize target = requestedSize.isEmpty() ? source.size() : requestedSize;
    if (target.isEmpty())
        return source;

    QImage result(target, QImage::Format_ARGB32_Premultiplied);
    result.fill(Qt::transparent);
    {
        QPainter p(&result);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        if (cornerFraction >= 0.0) {
            const int side = qMin(target.width(), target.height());
            const qreal radius = qBound<qreal>(0.0, cornerFraction, 0.5) * side;
            QPainterPath path;
            path.addRoundedRect(QRectF(0.5, 0.5, target.width() - 1.0, target.height() - 1.0),
                                radius, radius);
            p.setClipPath(path);
        }

        QImage scaled = source.scaled(target, Qt::KeepAspectRatioByExpanding,
                                      Qt::SmoothTransformation);
        const QRect crop((scaled.width() - target.width()) / 2,
                         (scaled.height() - target.height()) / 2,
                         target.width(), target.height());
        p.drawImage(QPoint(0, 0), scaled.copy(crop));
    }

    if (size)
        *size = result.size();
    return result;
}

} // namespace mish
