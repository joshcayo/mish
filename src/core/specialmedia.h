#pragma once

#include "audioplayer.h"
#include "videopack.h"

#include <QImage>
#include <QObject>
#include <QQuickImageProvider>
#include <QTimer>

#include <deque>

namespace mish {

// Special artist modes (mobile parity):
//   mode 0 = none
//   mode 1 = underscores background (light, black text)
//   mode 2 = Jane Remover background
//   mode 3 = Do It (standard background, the video is the artwork)
//   mode 4 = Beauty Sleep (looping full-screen video background)
//   mode 5 = SMILE! :D plus+ scrolling album-art wall
class SpecialMedia : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool artistModesEnabled READ artistModesEnabled WRITE setArtistModesEnabled NOTIFY settingsChanged)
    Q_PROPERTY(bool smileWallEnabled READ smileWallEnabled WRITE setSmileWallEnabled NOTIFY settingsChanged)
    Q_PROPERTY(int mode READ mode NOTIFY modeChanged)
    Q_PROPERTY(bool backgroundActive READ backgroundActive NOTIFY modeChanged)
    Q_PROPERTY(bool underscoresMode READ underscoresMode NOTIFY modeChanged)
    Q_PROPERTY(bool doItActive READ doItActive NOTIFY modeChanged)
    Q_PROPERTY(bool beautySleepActive READ beautySleepActive NOTIFY modeChanged)
    Q_PROPERTY(bool hasDoIt READ hasDoIt NOTIFY mediaChanged)
    Q_PROPERTY(bool hasBeautySleep READ hasBeautySleep NOTIFY mediaChanged)
    Q_PROPERTY(int frameSerial READ frameSerial NOTIFY frameChanged)
    Q_PROPERTY(double bpm READ bpm NOTIFY beatChanged)
    Q_PROPERTY(double beatPulse READ beatPulse NOTIFY beatChanged)

public:
    explicit SpecialMedia(AudioPlayer* player, QObject* parent = nullptr);

    bool artistModesEnabled() const { return m_artistModesEnabled; }
    void setArtistModesEnabled(bool enabled);
    bool smileWallEnabled() const { return m_smileWallEnabled; }
    void setSmileWallEnabled(bool enabled);

    int mode() const { return m_mode; }
    bool backgroundActive() const { return m_mode == 1 || m_mode == 2 || m_mode == 4 || m_mode == 5; }
    bool underscoresMode() const { return m_mode == 1; }
    bool doItActive() const { return m_mode == 3; }
    bool beautySleepActive() const { return m_mode == 4; }
    bool hasDoIt() const { return m_hasDoIt; }
    bool hasBeautySleep() const { return m_hasBeauty; }
    int frameSerial() const { return m_frameSerial; }
    double bpm() const { return m_bpm; }
    double beatPulse() const { return m_beatPulse; }

    QImage doItFrame() const { return m_doIt.currentImage(); }
    QImage beautyFrame() const { return m_beauty.currentImage(); }

signals:
    void settingsChanged();
    void modeChanged();
    void mediaChanged();
    void frameChanged();
    void beatChanged();

private slots:
    void refreshMode();
    void tick();

private:
    void ensureMedia();

    AudioPlayer* m_player = nullptr;
    bool m_artistModesEnabled = true;
    bool m_smileWallEnabled = true;
    int m_mode = 0;
    int m_frameSerial = 0;

    VideoPack m_doIt;
    VideoPack m_beauty;
    bool m_doItTried = false;
    bool m_beautyTried = false;
    bool m_hasDoIt = false;
    bool m_hasBeauty = false;
    double m_beautyClock = 0.0;

    QTimer m_timer;
    double m_clock = 0.0;
    double m_lastBeatTime = -10.0;
    double m_bpm = 0.0;
    double m_beatPulse = 0.0;
    std::deque<float> m_bassHistory;
};

class SpecialImageProvider : public QQuickImageProvider
{
public:
    explicit SpecialImageProvider(SpecialMedia* media);

    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;

private:
    SpecialMedia* m_media = nullptr;
};

} // namespace mish
