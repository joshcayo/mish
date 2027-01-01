#include "visualizeritem.h"
#include "audioplayer.h"

#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace mish {

namespace {

constexpr float kPI = 3.14159265358979323846f;

// Calm mode tuning (same as the original SFML visualizer).
constexpr int kCalmLowBar = 90;
constexpr int kCalmHighBar = 470;
constexpr float kCalmTilt = 0.5f;
constexpr float kCalmGain = 200.0f;
constexpr float kCalmMaxWave = 350.0f;
constexpr float kCalmBaseRadius = 225.0f;
constexpr float kCalmAngleOffset = kPI / 2.0f;

float rand01()
{
    return static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX);
}

} // namespace

VisualizerItem::VisualizerItem(QQuickItem* parent)
    : QQuickPaintedItem(parent)
{
    setOpaquePainting(true);
    setAntialiasing(true);
    m_timer.setInterval(16);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &VisualizerItem::renderFrame);
}

void VisualizerItem::setPlayer(AudioPlayer* player)
{
    if (m_player == player)
        return;
    if (m_player)
        m_player->setSpectrumActive(false);
    m_player = player;
    if (m_player && m_active)
        m_player->setSpectrumActive(true);
    emit playerChanged();
}

void VisualizerItem::setActive(bool active)
{
    if (m_active == active)
        return;
    m_active = active;
    if (m_player)
        m_player->setSpectrumActive(active);
    if (active) {
        m_timer.start();
        renderFrame();
    } else {
        m_timer.stop();
    }
    emit activeChanged();
}

void VisualizerItem::setMode(int mode)
{
    if (m_mode == mode)
        return;
    m_mode = mode;
    m_feedback = QImage();
    m_primary = QImage();
    if (m_active)
        renderFrame();
    emit modeChanged();
}

void VisualizerItem::paint(QPainter* painter)
{
    painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
    if (m_primary.isNull()) {
        painter->fillRect(QRectF(0, 0, width(), height()), QColor(3, 5, 15));
        return;
    }
    painter->drawImage(QRectF(0, 0, width(), height()), m_primary);
}

void VisualizerItem::renderFrame()
{
    if (!m_active || !m_player)
        return;
    const int w = qMax(1, int(width()));
    const int h = qMax(1, int(height()));
    if (m_primary.size() != QSize(w, h)) {
        m_primary = QImage(w, h, QImage::Format_ARGB32_Premultiplied);
        m_primary.fill(Qt::black);
        m_feedback = QImage(w, h, QImage::Format_ARGB32_Premultiplied);
        m_feedback.fill(Qt::black);
    }

    if (m_mode == 1)
        renderCalm();
    else
        renderPortal();
    update();
}

void VisualizerItem::renderCalm()
{
    const int w = m_primary.width();
    const int h = m_primary.height();
    const float scale = std::min(w, h) / 768.0f;
    const float time = m_player->visualizerTime();
    const auto& mags = m_player->magnitudes();
    const float bass = m_player->bassLevel();

    QPainter p(&m_primary);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(m_primary.rect(), QColor(3, 5, 15));

    const QPointF center(w / 2.0, h / 2.0);
    const int points = 128;
    const int halfPoints = points / 2;

    float wave[halfPoints + 1];
    const float slotWidth = static_cast<float>(kCalmHighBar - kCalmLowBar) / halfPoints;

    for (int i = 0; i <= halfPoints; ++i) {
        const float centerBar = kCalmLowBar + (i / static_cast<float>(halfPoints)) * (kCalmHighBar - kCalmLowBar);
        const int lo = std::max(0, static_cast<int>(std::floor(centerBar - slotWidth)));
        const int hi = std::min(511, static_cast<int>(std::ceil(centerBar + slotWidth)));
        float sum = 0.0f;
        for (int b = lo; b <= hi; ++b) {
            const float freq = 20.0f * std::pow(800.0f, b / 512.0f);
            const float tilt = std::pow(freq / 1000.0f, kCalmTilt);
            sum += mags[b] * tilt;
        }
        const float level = sum / float(hi - lo + 1);
        const float maxWave = kCalmMaxWave * scale;
        wave[i] = maxWave * std::tanh(level * (kCalmGain * scale) / maxWave);
    }

    // Filled portal shape.
    QPolygonF portal;
    portal.reserve(points + 1);
    const float baseRadius = kCalmBaseRadius * scale;
    for (int i = 0; i <= points; ++i) {
        const float angle = (i / static_cast<float>(points)) * 2.0f * kPI + kCalmAngleOffset;
        const int mirrored = (i <= halfPoints) ? i : (points - i);
        const float breathing = std::sin(time * 2.0f + i * 0.15f) * 4.0f * scale;
        const float radius = baseRadius + wave[mirrored] + breathing;
        portal << QPointF(center.x() + std::cos(angle) * radius,
                          center.y() + std::sin(angle) * radius);
    }

    // Soft center glow via radial gradient (matches the original vertex colors).
    QRadialGradient glow(center, baseRadius * 1.25);
    glow.setColorAt(0.0, QColor(220, 245, 255, 150));
    glow.setColorAt(0.55, QColor(140, 225, 255, 120));
    glow.setColorAt(1.0, QColor(80, 200, 255, 110));
    p.setPen(Qt::NoPen);
    p.setBrush(glow);
    p.drawPolygon(portal);

    // Outer waveform outline.
    QPen outline(QColor(120, 230, 255, 220));
    outline.setWidthF(std::max(1.0, 1.4 * scale));
    outline.setJoinStyle(Qt::RoundJoin);
    p.setPen(outline);
    p.setBrush(Qt::NoBrush);
    p.drawPolygon(portal);

    // Reactive core.
    const float coreSize = (4.0f + bass * 8.0f) * scale;
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(230, 250, 255, 120));
    p.drawEllipse(center, coreSize, coreSize);
}

void VisualizerItem::renderPortal()
{
    const int w = m_primary.width();
    const int h = m_primary.height();
    const float scale = std::min(w, h) / 768.0f;
    const float time = m_player->visualizerTime();
    const auto& mags = m_player->magnitudes();
    const float bass = m_player->bassLevel();
    const float treble = m_player->trebleLevel();

    const QPointF center(w / 2.0, h / 2.0);

    QImage next(w, h, QImage::Format_ARGB32_Premultiplied);
    next.fill(Qt::black);

    QPainter p(&next);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    // Feedback cyclone warp.
    if (!m_feedback.isNull() && m_feedback.size() == QSize(w, h)) {
        const float driftX = std::sin(time * 1.0f) * 12.0f * scale;
        const float driftY = std::cos(time * 1.3f) * 12.0f * scale;
        const float jitterX = (rand01() - 0.5f) * 14.0f * bass * scale;
        const float jitterY = (rand01() - 0.5f) * 14.0f * bass * scale;

        const float zoomFactor = 0.975f + (bass * 0.06f);
        const float spinDirection = (std::sin(time * 0.4f) > 0.0f) ? 1.0f : -1.0f;
        const float rotationDelta = (0.8f + (treble * 8.0f)) * spinDirection;
        m_rotationAngle += rotationDelta;
        m_rotationAngle = std::fmod(m_rotationAngle, 360.0f);

        p.save();
        p.translate(center.x() + driftX + jitterX, center.y() + driftY + jitterY);
        p.rotate(double(m_rotationAngle * 0.12f));
        p.scale(double(zoomFactor), double(zoomFactor));
        p.setOpacity(246.0 / 255.0);
        p.drawImage(QPointF(-w / 2.0, -h / 2.0), m_feedback);
        p.restore();
    }

    // Geometric web.
    const int webPoints = 90;
    QVector<QPointF> web(webPoints);
    QVector<QColor> webColors(webPoints);
    for (int i = 0; i < webPoints; ++i) {
        const float angle = (i * 4.0f * kPI / 45.0f) + (time * 0.8f);
        const int magIdx = static_cast<int>(i * (512.0f / webPoints)) % 512;
        const float dist = (100.0f + mags[magIdx] * 290.0f + std::sin(angle * 6.0f + time * 8.0f) * 35.0f) * scale;
        web[i] = QPointF(center.x() + std::cos(angle) * dist, center.y() + std::sin(angle) * dist);
        webColors[i] = QColor(
            int(std::sin(angle * 2.0f + time) * 127.0f + 128.0f),
            int(std::cos(angle * 3.0f + time * 1.2f) * 127.0f + 128.0f),
            int(std::sin(angle * 1.5f - time * 1.5f) * 127.0f + 128.0f),
            200);
    }
    for (int i = 1; i < webPoints; ++i) {
        p.setPen(QPen(webColors[i], std::max(1.0, 1.2 * scale)));
        p.drawLine(web[i - 1], web[i]);
    }

    // Neon sparks when the music peaks.
    if (bass > 0.45f || treble > 0.35f) {
        for (int i = 0; i < 8; ++i) {
            const float angle = rand01() * 2.0f * kPI;
            const float startDist = (30.0f + bass * 50.0f) * scale;
            const float endDist = startDist + (80.0f + treble * 180.0f) * scale;
            const QPointF start(center.x() + std::cos(angle) * startDist,
                                center.y() + std::sin(angle) * startDist);
            const QPointF end(center.x() + std::cos(angle) * endDist + (rand01() - 0.5f) * 40.0f * scale,
                              center.y() + std::sin(angle) * endDist + (rand01() - 0.5f) * 40.0f * scale);
            const QColor c(rand() % 256, rand() % 256, rand() % 256, 255);
            QColor fade = c;
            fade.setAlpha(0);
            QLinearGradient grad(start, end);
            grad.setColorAt(0.0, c);
            grad.setColorAt(1.0, fade);
            p.setPen(QPen(QBrush(grad), std::max(1.0, 1.3 * scale)));
            p.drawLine(start, end);
        }
    }

    // Orbiting energy orbs.
    const int numOrbs = 6;
    for (int k = 0; k < numOrbs; ++k) {
        const float orbitAngle = (time * 1.2f) + (k * (2.0f * kPI / numOrbs));
        const int freqSegment = k * (512 / numOrbs);
        const float pulseRadius = (80.0f + mags[freqSegment] * 180.0f) * scale;
        const QPointF orbPos(center.x() + std::cos(orbitAngle) * pulseRadius,
                             center.y() + std::sin(orbitAngle) * pulseRadius);
        const QColor orbColor(
            int(std::sin(orbitAngle + time * 2.0f) * 127.0f + 128.0f),
            int(std::sin(orbitAngle + time * 2.0f + 2.094f) * 127.0f + 128.0f),
            int(std::sin(orbitAngle + time * 2.0f + 4.188f) * 127.0f + 128.0f),
            255);
        const float orbRadius = (6.0f + bass * 10.0f) * scale;
        p.setPen(Qt::NoPen);
        p.setBrush(orbColor);
        p.drawEllipse(orbPos, orbRadius, orbRadius);
    }

    // Dark center well.
    const float wellRadius = (25.0f + bass * 15.0f) * scale;
    p.setBrush(QColor(0, 0, 0, 80));
    p.drawEllipse(center, wellRadius, wellRadius);
    p.end();

    m_primary = next;
    m_feedback = next;
}

} // namespace mish
