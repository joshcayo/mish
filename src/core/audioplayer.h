#pragma once

#include "equalizer.h"
#include "library.h"

#include <QObject>
#include <QSettings>
#include <QTimer>
#include <QVariantList>

#include <SFML/Audio/Sound.hpp>
#include <SFML/Audio/SoundBuffer.hpp>
#include <SFML/System/Clock.hpp>

#include <array>
#include <memory>
#include <optional>

namespace mish {

class AudioPlayer : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int currentIndex READ currentIndex NOTIFY currentChanged)
    Q_PROPERTY(bool hasTrack READ hasTrack NOTIFY currentChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)
    Q_PROPERTY(QString title READ title NOTIFY currentChanged)
    Q_PROPERTY(QString artist READ artist NOTIFY currentChanged)
    Q_PROPERTY(QString album READ album NOTIFY currentChanged)
    Q_PROPERTY(QString artId READ artId NOTIFY currentChanged)
    Q_PROPERTY(double duration READ duration NOTIFY currentChanged)
    Q_PROPERTY(double position READ position NOTIFY positionChanged)
    Q_PROPERTY(QString positionText READ positionText NOTIFY positionChanged)
    Q_PROPERTY(QString remainingText READ remainingText NOTIFY positionChanged)
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(bool shuffle READ shuffle WRITE setShuffle NOTIFY shuffleChanged)
    Q_PROPERTY(int repeatMode READ repeatMode WRITE setRepeatMode NOTIFY repeatModeChanged)
    Q_PROPERTY(bool calmMode READ calmMode WRITE setCalmMode NOTIFY calmModeChanged)
    Q_PROPERTY(bool eqEnabled READ eqEnabled WRITE setEqEnabled NOTIFY eqChanged)
    Q_PROPERTY(QVariantList eqBands READ eqBands NOTIFY eqChanged)
    Q_PROPERTY(int queueCount READ queueCount NOTIFY queueChanged)
    Q_PROPERTY(int queuePosition READ queuePosition NOTIFY queueChanged)

public:
    explicit AudioPlayer(Library* library, QObject* parent = nullptr);
    ~AudioPlayer() override;

    int currentIndex() const { return m_currentIndex; }
    bool hasTrack() const { return m_hasTrack; }
    bool playing() const { return m_playing; }
    QString title() const { return m_title; }
    QString artist() const { return m_artist; }
    QString album() const { return m_album; }
    QString artId() const { return m_artId; }
    QString filePath() const { return m_currentPath; }
    double duration() const { return m_duration; }
    double position() const { return m_position; }
    QString positionText() const;
    QString remainingText() const;
    double volume() const { return m_volume; }
    bool shuffle() const { return m_shuffle; }
    int repeatMode() const { return m_repeatMode; }
    bool calmMode() const { return m_calmMode; }
    bool eqEnabled() const { return m_eqEnabled; }
    QVariantList eqBands() const;
    int queueCount() const { return m_queue.size(); }
    int queuePosition() const { return m_queuePos; }

    Q_INVOKABLE void playIndex(int index);
    Q_INVOKABLE void playCollection(const QVariantList& indexes, int startIndex);
    Q_INVOKABLE void togglePlay();
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    Q_INVOKABLE void seek(double seconds);
    Q_INVOKABLE void setVolume(double value);
    Q_INVOKABLE void setShuffle(bool enabled);
    Q_INVOKABLE void toggleShuffle();
    Q_INVOKABLE void cycleRepeat();
    Q_INVOKABLE void setRepeatMode(int mode);
    Q_INVOKABLE void setCalmMode(bool enabled);
    Q_INVOKABLE void setEqEnabled(bool enabled);
    Q_INVOKABLE void setEqBand(int band, double gainDb);
    Q_INVOKABLE void resetEq();
    Q_INVOKABLE QVariantList upNext() const;
    Q_INVOKABLE void jumpToQueue(int queuePos);

    // Visualizer data
    void setSpectrumActive(bool active);
    const std::array<float, 512>& magnitudes() const { return m_magnitudes; }
    float bassLevel() const { return m_bass; }
    float midLevel() const { return m_mid; }
    float trebleLevel() const { return m_treble; }
    float visualizerTime() const;
    bool audioPlaying() const { return m_playing; }

signals:
    void currentChanged();
    void playingChanged();
    void positionChanged();
    void volumeChanged();
    void shuffleChanged();
    void repeatModeChanged();
    void calmModeChanged();
    void eqChanged();
    void queueChanged();

private slots:
    void tick();
    void onLibraryChanged();

private:
    void loadTrack(const QString& path, bool autoPlay);
    void attachEqualizer();
    void playInternal();
    void handleTrackEnd();
    void rebuildQueue(bool shuffle);
    void syncMetadata();
    void updatePresence();
    void updateSpectrum();
    int queueIndexOf(const QString& path) const;
    QVariantMap queueEntry(const QString& path, int queuePos) const;

    Library* m_library = nullptr;

    sf::SoundBuffer m_buffer;
    std::optional<sf::Sound> m_sound;
    bool m_loaded = false;

    QString m_currentPath;
    int m_currentIndex = -1;
    bool m_hasTrack = false;
    bool m_playing = false;

    QString m_title;
    QString m_artist;
    QString m_album;
    QString m_artId;
    double m_duration = 0.0;
    double m_position = 0.0;

    double m_volume = 0.85;
    bool m_shuffle = false;
    int m_repeatMode = 0; // 0 off, 1 all, 2 one
    bool m_calmMode = false;

    // 5-band equalizer
    std::shared_ptr<eq::Settings> m_eqSettings;
    bool m_eqEnabled = false;
    std::array<float, eq::kBandCount> m_eqGains{};

    QVector<QString> m_baseQueue; // unshuffled order
    QVector<QString> m_queue;     // actual play order
    int m_queuePos = -1;

    QTimer m_timer;
    quint64 m_tickCount = 0;
    QSettings m_settings;

    // Visualizer
    bool m_spectrumActive = false;
    std::array<float, 512> m_magnitudes{};
    float m_bass = 0.0f;
    float m_mid = 0.0f;
    float m_treble = 0.0f;
    sf::Clock m_visualizerClock;
};

} // namespace mish
