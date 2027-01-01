#pragma once

#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>
#include <QVariantList>
#include <QVector>

class QNetworkAccessManager;
class QNetworkReply;

namespace mish {

class AudioPlayer;

// Finds lyrics for the playing track:
//   1. a .lrc file next to the audio file (synced when it has timestamps),
//   2. otherwise a search on lrclib.net (free, no key).
// Lines are exposed to QML and the current line is tracked against playback.
class LyricsEngine : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList lines READ lines NOTIFY linesChanged) // [{time, text}]
    Q_PROPERTY(bool synced READ synced NOTIFY linesChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged) // idle/loading/synced/plain/none
    Q_PROPERTY(int activeLine READ activeLine NOTIFY activeLineChanged)

public:
    struct Line {
        double time = -1.0; // seconds; < 0 for unsynced text
        QString text;
    };

    explicit LyricsEngine(AudioPlayer* player, QObject* parent = nullptr);

    QVariantList lines() const { return m_lines; }
    bool synced() const { return m_synced; }
    QString status() const { return m_status; }
    int activeLine() const { return m_activeLine; }

signals:
    void linesChanged();
    void statusChanged();
    void activeLineChanged();

private slots:
    void onTrackChanged();
    void onPositionChanged();
    void onReplyFinished();

private:
    void clearAll();
    bool loadLocalLrc(const QString& audioPath);
    void requestOnline();
    void parseOnlineBody(const QByteArray& body);
    void setLines(const QVector<Line>& parsed, bool synced);
    void setStatus(const QString& status);
    void applyActiveLine(bool force = false);

    AudioPlayer* m_player = nullptr;
    QNetworkAccessManager* m_net = nullptr;
    QNetworkReply* m_reply = nullptr;
    QString m_loadedPath;
    QString m_pendingPath;

    QVector<Line> m_parsed;
    QVariantList m_lines;
    bool m_synced = false;
    QString m_status = QStringLiteral("idle");
    int m_activeLine = -1;

    QHash<QString, QByteArray> m_onlineCache; // track path -> lrclib response
    QSet<QString> m_onlineMiss;               // track path -> no result
};

} // namespace mish
