#include "audioplayer.h"
#include "mp3fallback.h"
#include "pathutil.h"

#ifndef __APPLE__
#include "discord_config.h"
#include "discordrpc.h"
#endif

#include <QSettings>

#include <SFML/Audio/PlaybackDevice.hpp>

#include <algorithm>
#include <cmath>
#include <complex>
#include <iostream>
#include <random>

namespace mish {

namespace {

constexpr float kPI = 3.14159265358979323846f;

using Complex = std::complex<float>;

void runFFT(std::vector<Complex>& a)
{
    const size_t n = a.size();
    if (n <= 1)
        return;

    std::vector<Complex> a0(n / 2), a1(n / 2);
    for (size_t i = 0; 2 * i < n; ++i) {
        a0[i] = a[2 * i];
        a1[i] = a[2 * i + 1];
    }

    runFFT(a0);
    runFFT(a1);

    const float angle = 2 * kPI / n;
    Complex w(1), wn(std::cos(angle), -std::sin(angle));
    for (size_t i = 0; 2 * i < n; ++i) {
        const Complex t = w * a1[i];
        a[i] = a0[i] + t;
        a[i + n / 2] = a0[i] - t;
        w *= wn;
    }
}

} // namespace

AudioPlayer::AudioPlayer(Library* library, QObject* parent)
    : QObject(parent), m_library(library), m_settings(QStringLiteral("mish"), QStringLiteral("mish"))
{
    m_volume = m_settings.value(QStringLiteral("volume"), 0.85).toDouble();
    m_volume = qBound(0.0, m_volume, 1.0);
    m_shuffle = m_settings.value(QStringLiteral("shuffle"), false).toBool();
    m_repeatMode = qBound(0, m_settings.value(QStringLiteral("repeat"), 0).toInt(), 2);
    m_calmMode = m_settings.value(QStringLiteral("calmMode"), false).toBool();

    // 5-band equalizer settings
    m_eqSettings = std::make_shared<eq::Settings>();
    m_eqEnabled = m_settings.value(QStringLiteral("eqEnabled"), false).toBool();
    const QVariantList eqStored = m_settings.value(QStringLiteral("eqBands")).toList();
    for (int i = 0; i < eq::kBandCount; ++i) {
        float gain = i < eqStored.size() ? eqStored.at(i).toFloat() : 0.0f;
        gain = qBound(-eq::kMaxGainDb, gain, eq::kMaxGainDb);
        m_eqGains[i] = gain;
        m_eqSettings->gains[i].store(gain, std::memory_order_relaxed);
    }
    m_eqSettings->enabled.store(m_eqEnabled, std::memory_order_relaxed);

    connect(m_library, &Library::libraryChanged, this, &AudioPlayer::onLibraryChanged);

#ifndef __APPLE__
    DiscordRPC::init(kDiscordAppId);
#endif

    connect(&m_timer, &QTimer::timeout, this, &AudioPlayer::tick);
    m_timer.setTimerType(Qt::PreciseTimer);
    m_timer.start(16);
}

AudioPlayer::~AudioPlayer()
{
#ifndef __APPLE__
    DiscordRPC::shutdown();
#endif
}

QString AudioPlayer::positionText() const
{
    return formatTime(m_position);
}

QString AudioPlayer::remainingText() const
{
    if (m_duration <= 0.0)
        return QStringLiteral("0:00");
    const double remain = qMax(0.0, m_duration - m_position);
    return QStringLiteral("-%1").arg(formatTime(remain));
}

int AudioPlayer::queueIndexOf(const QString& path) const
{
    return m_queue.indexOf(path);
}

QVariantMap AudioPlayer::queueEntry(const QString& path, int queuePos) const
{
    const int idx = m_library->indexOfPath(path);
    if (idx < 0)
        return {};
    const Track& t = m_library->tracks()[idx];
    return QVariantMap{
        {QStringLiteral("queuePos"), queuePos},
        {QStringLiteral("index"), idx},
        {QStringLiteral("title"), t.title},
        {QStringLiteral("artist"), t.artist},
        {QStringLiteral("album"), t.album},
        {QStringLiteral("artId"), t.artId},
        {QStringLiteral("duration"), t.duration},
        {QStringLiteral("durationText"), formatTime(t.duration)},
        {QStringLiteral("current"), path == m_currentPath}
    };
}

QVariantList AudioPlayer::upNext() const
{
    QVariantList list;
    if (m_queue.isEmpty())
        return list;
    const int start = qMax(0, m_queuePos);
    const int end = qMin(m_queue.size(), start + 200);
    for (int i = start; i < end; ++i) {
        const QVariantMap entry = queueEntry(m_queue[i], i);
        if (!entry.isEmpty())
            list.push_back(entry);
    }
    return list;
}

void AudioPlayer::syncMetadata()
{
    m_hasTrack = false;
    if (m_currentIndex >= 0 && m_currentIndex < m_library->tracks().size()) {
        const Track& t = m_library->tracks()[m_currentIndex];
        m_hasTrack = true;
        m_title = t.title;
        m_artist = t.artist;
        m_album = t.album;
        m_artId = t.artId;
        m_duration = t.duration;
    } else {
        m_title.clear();
        m_artist.clear();
        m_album.clear();
        m_artId.clear();
        m_duration = 0.0;
    }
}

void AudioPlayer::rebuildQueue(bool shuffle)
{
    const QString current = m_currentPath;
    if (m_baseQueue.isEmpty()) {
        m_queue.clear();
        m_queuePos = -1;
        emit queueChanged();
        return;
    }

    if (shuffle) {
        QVector<QString> rest = m_baseQueue;
        if (!current.isEmpty())
            rest.removeAll(current);
        std::random_device rd;
        std::mt19937 rng(rd());
        std::shuffle(rest.begin(), rest.end(), rng);
        m_queue.clear();
        if (!current.isEmpty())
            m_queue.push_back(current);
        m_queue.append(rest);
        m_queuePos = current.isEmpty() ? 0 : 0;
    } else {
        m_queue = m_baseQueue;
        m_queuePos = current.isEmpty() ? 0 : qMax(0, m_queue.indexOf(current));
    }
    emit queueChanged();
}

void AudioPlayer::onLibraryChanged()
{
    const auto& tracks = m_library->tracks();

    if (tracks.isEmpty()) {
        m_sound.reset();
        m_loaded = false;
        m_playing = false;
        m_currentPath.clear();
        m_currentIndex = -1;
        m_baseQueue.clear();
        m_queue.clear();
        m_queuePos = -1;
        m_position = 0.0;
        syncMetadata();
        emit currentChanged();
        emit playingChanged();
        emit positionChanged();
        emit queueChanged();
        updatePresence();
        return;
    }

    if (m_currentPath.isEmpty() || m_library->indexOfPath(m_currentPath) < 0) {
        // No track selected yet, or the playing file disappeared: pick the first track.
        m_baseQueue.clear();
        for (const Track& t : tracks)
            m_baseQueue.push_back(t.fullPath);
        m_currentPath = tracks.front().fullPath;
        m_currentIndex = 0;
        loadTrack(m_currentPath, false);
        return;
    }

    // Keep the current audio untouched; just re-map the queue paths to the new library.
    const QString current = m_currentPath;
    m_currentIndex = m_library->indexOfPath(current);

    QVector<QString> filtered;
    filtered.reserve(m_queue.size());
    for (const QString& path : m_queue) {
        if (m_library->indexOfPath(path) >= 0)
            filtered.push_back(path);
    }
    if (filtered.isEmpty() || !filtered.contains(current)) {
        // Queue was not usable: rebuild from the full library.
        m_baseQueue.clear();
        for (const Track& t : tracks)
            m_baseQueue.push_back(t.fullPath);
        rebuildQueue(m_shuffle);
    } else {
        m_queue = filtered;
        m_queuePos = m_queue.indexOf(current);
        // Drop paths from the base queue that no longer exist.
        QVector<QString> baseFiltered;
        for (const QString& path : m_baseQueue) {
            if (m_library->indexOfPath(path) >= 0)
                baseFiltered.push_back(path);
        }
        m_baseQueue = baseFiltered.isEmpty() ? m_queue : baseFiltered;
        emit queueChanged();
    }

    syncMetadata();
    emit currentChanged();
    emit positionChanged();
    updatePresence();
}

void AudioPlayer::loadTrack(const QString& path, bool autoPlay)
{
    const int index = m_library->indexOfPath(path);
    if (index < 0)
        return;

    m_sound.reset();
    m_currentPath = path;
    m_currentIndex = index;
    m_position = 0.0;
    m_loaded = m_buffer.loadFromFile(pathutil::fromUtf8(path.toUtf8().toStdString()));
    if (!m_loaded) {
        // Fallback for MP3 files SFML's own reader rejects.
        std::vector<std::int16_t> samples;
        unsigned int sampleRate = 0;
        unsigned int channelCount = 0;
        if (decodeMp3ToPcm(path, samples, sampleRate, channelCount)) {
            const std::vector<sf::SoundChannel> channelMap =
                channelCount == 1
                    ? std::vector<sf::SoundChannel>{sf::SoundChannel::Mono}
                    : std::vector<sf::SoundChannel>{sf::SoundChannel::SideLeft,
                                                    sf::SoundChannel::SideRight};
            m_loaded = m_buffer.loadFromSamples(samples.data(), samples.size(),
                                                channelCount, sampleRate, channelMap);
        }
    }
    if (!m_loaded)
        std::cerr << "[Audio] Could not load " << path.toStdString() << std::endl;
    if (m_loaded) {
        m_sound.emplace(m_buffer);
        m_sound->setVolume(float(m_volume * 100.0));
        attachEqualizer();
    }
    syncMetadata();
    emit currentChanged();
    emit positionChanged();

    if (autoPlay && m_loaded) {
        playInternal();
    } else {
        if (m_playing) {
            m_playing = false;
            emit playingChanged();
        }
        updatePresence();
    }
    emit queueChanged();
}

void AudioPlayer::attachEqualizer()
{
    if (!m_sound || !m_eqSettings)
        return;
    // The effect runs at the output device's sample rate, which may differ from the file.
    const unsigned int deviceRate = sf::PlaybackDevice::getDeviceSampleRate().value_or(48000u);
    auto processor = std::make_shared<eq::Processor>(m_eqSettings, static_cast<float>(deviceRate));
    m_sound->setEffectProcessor(
        [processor](const float* inputFrames, unsigned int& inputFrameCount, float* outputFrames,
                    unsigned int& outputFrameCount, unsigned int frameChannelCount) {
            processor->process(inputFrames, outputFrames, inputFrameCount, outputFrameCount,
                               frameChannelCount);
            inputFrameCount = outputFrameCount;
        });
}

void AudioPlayer::playInternal()
{
    if (!m_loaded || !m_sound)
        return;
    m_sound->play();
    const bool playingNow = m_sound->getStatus() == sf::SoundSource::Status::Playing;
    if (m_playing != playingNow) {
        m_playing = playingNow;
        emit playingChanged();
    }
    updatePresence();
}

void AudioPlayer::playIndex(int index)
{
    if (index < 0 || index >= m_library->tracks().size())
        return;
    const QString path = m_library->tracks()[index].fullPath;

    m_baseQueue.clear();
    for (const Track& t : m_library->tracks())
        m_baseQueue.push_back(t.fullPath);

    m_currentPath = path;
    if (m_shuffle) {
        rebuildQueue(true);
    } else {
        m_queue = m_baseQueue;
        m_queuePos = qMax(0, m_queue.indexOf(path));
        emit queueChanged();
    }
    loadTrack(path, true);
}

void AudioPlayer::playCollection(const QVariantList& indexes, int startIndex)
{
    const auto& tracks = m_library->tracks();
    if (startIndex < 0 || startIndex >= tracks.size())
        return;
    const QString startPath = tracks[startIndex].fullPath;

    m_baseQueue.clear();
    for (const QVariant& v : indexes) {
        const int i = v.toInt();
        if (i >= 0 && i < tracks.size())
            m_baseQueue.push_back(tracks[i].fullPath);
    }
    if (m_baseQueue.isEmpty())
        return;

    m_currentPath = startPath;
    if (m_shuffle) {
        rebuildQueue(true);
        m_queuePos = qMax(0, m_queue.indexOf(startPath));
    } else {
        m_queue = m_baseQueue;
        m_queuePos = qMax(0, m_queue.indexOf(startPath));
        emit queueChanged();
    }
    loadTrack(startPath, true);
}

void AudioPlayer::togglePlay()
{
    if (!m_loaded || !m_sound)
        return;
    if (m_playing) {
        m_sound->pause();
        m_playing = false;
        emit playingChanged();
        updatePresence();
    } else {
        if (m_duration > 0.0 && m_position >= m_duration - 0.05) {
            m_sound->setPlayingOffset(sf::seconds(0.0f));
            if (m_eqSettings)
                m_eqSettings->resetCounter.fetch_add(1, std::memory_order_relaxed);
            m_position = 0.0;
            emit positionChanged();
        }
        playInternal();
    }
}

void AudioPlayer::next()
{
    if (m_queue.isEmpty())
        return;
    if (m_queuePos + 1 < m_queue.size()) {
        m_queuePos++;
        loadTrack(m_queue[m_queuePos], true);
    } else if (m_repeatMode == 1) {
        m_queuePos = 0;
        loadTrack(m_queue[m_queuePos], true);
    }
}

void AudioPlayer::previous()
{
    if (m_queue.isEmpty())
        return;
    if (m_position > 3.0) {
        seek(0.0);
        return;
    }
    if (m_queuePos > 0) {
        m_queuePos--;
        loadTrack(m_queue[m_queuePos], true);
    } else if (m_repeatMode == 1 && !m_queue.isEmpty()) {
        m_queuePos = m_queue.size() - 1;
        loadTrack(m_queue[m_queuePos], true);
    } else {
        seek(0.0);
    }
}

void AudioPlayer::seek(double seconds)
{
    if (!m_loaded || !m_sound)
        return;
    const double target = qBound(0.0, seconds, qMax(0.0, m_duration));
    m_sound->setPlayingOffset(sf::seconds(float(target)));
    if (m_eqSettings)
        m_eqSettings->resetCounter.fetch_add(1, std::memory_order_relaxed);
    m_position = target;
    emit positionChanged();
    updatePresence();
}

void AudioPlayer::setVolume(double value)
{
    value = qBound(0.0, value, 1.0);
    if (qFuzzyCompare(value + 1.0, m_volume + 1.0))
        return;
    m_volume = value;
    if (m_sound)
        m_sound->setVolume(float(m_volume * 100.0));
    m_settings.setValue(QStringLiteral("volume"), m_volume);
    emit volumeChanged();
}

void AudioPlayer::setShuffle(bool enabled)
{
    if (m_shuffle == enabled)
        return;
    m_shuffle = enabled;
    m_settings.setValue(QStringLiteral("shuffle"), m_shuffle);
    if (!m_baseQueue.isEmpty() && !m_currentPath.isEmpty())
        rebuildQueue(m_shuffle);
    emit shuffleChanged();
}

void AudioPlayer::toggleShuffle()
{
    setShuffle(!m_shuffle);
}

void AudioPlayer::setRepeatMode(int mode)
{
    mode = qBound(0, mode, 2);
    if (m_repeatMode == mode)
        return;
    m_repeatMode = mode;
    m_settings.setValue(QStringLiteral("repeat"), m_repeatMode);
    emit repeatModeChanged();
}

void AudioPlayer::cycleRepeat()
{
    setRepeatMode((m_repeatMode + 1) % 3);
}

void AudioPlayer::setCalmMode(bool enabled)
{
    if (m_calmMode == enabled)
        return;
    m_calmMode = enabled;
    m_settings.setValue(QStringLiteral("calmMode"), m_calmMode);
    emit calmModeChanged();
}

QVariantList AudioPlayer::eqBands() const
{
    QVariantList list;
    list.reserve(eq::kBandCount);
    for (float g : m_eqGains)
        list.push_back(g);
    return list;
}

void AudioPlayer::setEqEnabled(bool enabled)
{
    if (m_eqEnabled == enabled || !m_eqSettings)
        return;
    m_eqEnabled = enabled;
    m_eqSettings->enabled.store(enabled, std::memory_order_relaxed);
    m_eqSettings->resetCounter.fetch_add(1, std::memory_order_relaxed);
    m_settings.setValue(QStringLiteral("eqEnabled"), m_eqEnabled);
    emit eqChanged();
}

void AudioPlayer::setEqBand(int band, double gainDb)
{
    if (!m_eqSettings || band < 0 || band >= eq::kBandCount)
        return;
    const float gain = static_cast<float>(qBound(double(-eq::kMaxGainDb), gainDb, double(eq::kMaxGainDb)));
    if (std::abs(gain - m_eqGains[band]) < 0.001f)
        return;
    m_eqGains[band] = gain;
    m_eqSettings->gains[band].store(gain, std::memory_order_relaxed);

    QVariantList stored;
    for (float g : m_eqGains)
        stored.push_back(g);
    m_settings.setValue(QStringLiteral("eqBands"), stored);
    emit eqChanged();
}

void AudioPlayer::resetEq()
{
    if (!m_eqSettings)
        return;
    QVariantList stored;
    for (int i = 0; i < eq::kBandCount; ++i) {
        m_eqGains[i] = 0.0f;
        m_eqSettings->gains[i].store(0.0f, std::memory_order_relaxed);
        stored.push_back(0.0f);
    }
    m_eqSettings->resetCounter.fetch_add(1, std::memory_order_relaxed);
    m_settings.setValue(QStringLiteral("eqBands"), stored);
    emit eqChanged();
}

void AudioPlayer::jumpToQueue(int queuePos)
{
    if (queuePos < 0 || queuePos >= m_queue.size())
        return;
    m_queuePos = queuePos;
    loadTrack(m_queue[m_queuePos], true);
}

void AudioPlayer::tick()
{
    ++m_tickCount;

    if (m_loaded && m_sound) {
        const auto status = m_sound->getStatus();
        if (m_playing && status == sf::SoundSource::Status::Stopped) {
            handleTrackEnd();
        } else if (m_playing && status == sf::SoundSource::Status::Playing) {
            const double pos = m_sound->getPlayingOffset().asSeconds();
            if (!qFuzzyCompare(pos + 1.0, m_position + 1.0)) {
                m_position = qBound(0.0, pos, m_duration);
                emit positionChanged();
            }
        }
    }

#ifndef __APPLE__
    if ((m_tickCount % 30) == 0)
        updatePresence();
#endif

    if (m_spectrumActive)
        updateSpectrum();
}

void AudioPlayer::handleTrackEnd()
{
    if (m_repeatMode == 2 && m_sound) {
        // Repeat one: restart the same song.
        m_sound->setPlayingOffset(sf::seconds(0.0f));
        if (m_eqSettings)
            m_eqSettings->resetCounter.fetch_add(1, std::memory_order_relaxed);
        m_sound->play();
        m_position = 0.0;
        emit positionChanged();
        return;
    }

    if (m_queue.isEmpty()) {
        m_playing = false;
        emit playingChanged();
        return;
    }

    if (m_queuePos + 1 < m_queue.size()) {
        m_queuePos++;
        loadTrack(m_queue[m_queuePos], true);
    } else if (m_repeatMode == 1) {
        m_queuePos = 0;
        loadTrack(m_queue[m_queuePos], true);
    } else {
        // End of the queue: stop, keep the last track selected.
        m_playing = false;
        m_position = m_duration;
        emit playingChanged();
        emit positionChanged();
        updatePresence();
    }
}

void AudioPlayer::updatePresence()
{
#ifndef __APPLE__
    DiscordRPC::Presence presence;
    if (m_hasTrack && m_loaded) {
        presence.title = m_title.toStdString();
        presence.artist = m_artist.toStdString();
        presence.album = m_album.toStdString();
        presence.filePath = m_currentPath.toStdString();
        presence.positionSeconds = m_position;
        presence.durationSeconds = m_duration;
        if (m_playing)
            presence.state = DiscordRPC::PlayState::Playing;
        else if (m_position > 0.0)
            presence.state = DiscordRPC::PlayState::Paused;
        else
            presence.state = DiscordRPC::PlayState::Stopped;
    }
    DiscordRPC::setPresence(presence);
#endif
}

void AudioPlayer::setSpectrumActive(bool active)
{
    if (m_spectrumActive == active)
        return;
    m_spectrumActive = active;
    if (!active) {
        m_magnitudes.fill(0.0f);
        m_bass = m_mid = m_treble = 0.0f;
    }
}

float AudioPlayer::visualizerTime() const
{
    return static_cast<float>(const_cast<sf::Clock&>(m_visualizerClock).getElapsedTime().asSeconds());
}

void AudioPlayer::updateSpectrum()
{
    if (m_loaded && m_playing && m_sound &&
        m_sound->getStatus() == sf::SoundSource::Status::Playing &&
        m_buffer.getSampleCount() > 0) {
        const unsigned int sampleRate = m_buffer.getSampleRate();
        const unsigned int channelCount = m_buffer.getChannelCount();
        const std::int16_t* samples = m_buffer.getSamples();

        const std::uint64_t currentSampleIdx =
            static_cast<std::uint64_t>(m_position * sampleRate * channelCount);
        const std::uint64_t totalSamples = m_buffer.getSampleCount();

        const size_t fftSize = 2048;
        std::vector<Complex> fftBuffer(fftSize, 0.0f);

        for (size_t i = 0; i < fftSize; ++i) {
            const std::uint64_t idx = currentSampleIdx + (i * channelCount);
            if (idx < totalSamples) {
                float monoSample = 0.0f;
                for (unsigned int c = 0; c < channelCount; ++c)
                    monoSample += samples[idx + c];
                monoSample /= (channelCount * 32768.0f);
                const float windowFactor = 0.5f * (1.0f - std::cos(2.0f * kPI * i / (fftSize - 1)));
                fftBuffer[i] = monoSample * windowFactor;
            } else {
                fftBuffer[i] = 0.0f;
            }
        }

        runFFT(fftBuffer);

        const float minFreq = 20.0f;
        const float maxFreq = 16000.0f;
        const float binWidth = static_cast<float>(sampleRate) / fftSize;

        float bass = 0.0f, mid = 0.0f, treble = 0.0f;

        for (unsigned int i = 0; i < 512; ++i) {
            const float normX = static_cast<float>(i) / 512.0f;
            const float targetFreq = minFreq * std::pow(maxFreq / minFreq, normX);
            const float binIndex = targetFreq / binWidth;

            const size_t lowIdx = std::clamp(static_cast<size_t>(std::floor(binIndex)), size_t(0), fftSize / 2 - 2);
            const size_t highIdx = lowIdx + 1;
            const float interpolation = binIndex - static_cast<float>(lowIdx);

            const float magLow = std::abs(fftBuffer[lowIdx]);
            const float magHigh = std::abs(fftBuffer[highIdx]);
            const float rawMagnitude = magLow + (magHigh - magLow) * interpolation;

            const float normalizedMag = rawMagnitude / (fftSize / 2.0f);
            const float processedMag = std::pow(normalizedMag * 100.0f, 0.6f);

            if (processedMag > m_magnitudes[i])
                m_magnitudes[i] = processedMag;
            else
                m_magnitudes[i] += (processedMag - m_magnitudes[i]) * 0.12f;

            if (i < 35)
                bass += m_magnitudes[i];
            else if (i < 220)
                mid += m_magnitudes[i];
            else
                treble += m_magnitudes[i];
        }
        m_bass = bass / 35.0f;
        m_mid = mid / 185.0f;
        m_treble = treble / 292.0f;
    } else {
        for (unsigned int i = 0; i < 512; ++i)
            m_magnitudes[i] += (0.0f - m_magnitudes[i]) * 0.08f;
        m_bass *= 0.92f;
        m_mid *= 0.92f;
        m_treble *= 0.92f;
    }
}

} // namespace mish
