#pragma once

#include <QImage>
#include <QQuickPaintedItem>
#include <QTimer>

namespace mish {

class AudioPlayer;

// The mish visualizer, ported from the original SFML renderer to Qt painting.
// Mode 0 = Portal (feedback cyclone, web, sparks, orbs), mode 1 = Calm (breathing ring).
class VisualizerItem : public QQuickPaintedItem
{
    Q_OBJECT
    Q_PROPERTY(mish::AudioPlayer* audioPlayer READ player WRITE setPlayer NOTIFY playerChanged)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(int mode READ mode WRITE setMode NOTIFY modeChanged)

public:
    explicit VisualizerItem(QQuickItem* parent = nullptr);

    AudioPlayer* player() const { return m_player; }
    void setPlayer(AudioPlayer* player);

    bool active() const { return m_active; }
    void setActive(bool active);

    int mode() const { return m_mode; }
    void setMode(int mode);

    void paint(QPainter* painter) override;

signals:
    void playerChanged();
    void activeChanged();
    void modeChanged();

private slots:
    void renderFrame();

private:
    void renderCalm();
    void renderPortal();

    AudioPlayer* m_player = nullptr;
    bool m_active = false;
    int m_mode = 0;

    QTimer m_timer;
    QImage m_primary;
    QImage m_feedback;
    float m_rotationAngle = 0.0f;
};

} // namespace mish
