#include "lyricsengine.h"
#include "audioplayer.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QStringList>
#include <QUrl>
#include <QVariantMap>
#include <QUrlQuery>

#include <algorithm>
#include <cmath>

namespace mish {

namespace {

double parseTimestamp(const QString& mm, const QString& ss, const QString& frac)
{
    double t = mm.toInt() * 60.0 + ss.toInt();
    if (!frac.isEmpty()) {
        QString f = frac;
        while (f.size() < 3)
            f += QLatin1Char('0');
        t += f.left(3).toInt() / 1000.0;
    }
    return t;
}

// Reads LRC text. Timed lines ([mm:ss.xx]) are sorted and marked synced;
// when no timestamps exist the plain text lines are kept as unsynced.
QVector<LyricsEngine::Line> parseLyrics(const QString& raw, bool& syncedOut)
{
    syncedOut = false;
    QVector<LyricsEngine::Line> pending;
    int offsetMs = 0;
    bool anyTime = false;

    static const QRegularExpression tagRe(
        QStringLiteral("^\\[(\\d{1,3}):(\\d{1,2})(?:[.:](\\d{1,3}))?\\]"));
    static const QRegularExpression offsetRe(
        QStringLiteral("^\\[offset:([+-]?\\d+)\\]"),
        QRegularExpression::CaseInsensitiveOption);

    const QStringList rows = raw.split(QRegularExpression(QStringLiteral("[\\r\\n]+")),
                                       Qt::SkipEmptyParts);
    for (const QString& rawRow : rows) {
        const QString row = rawRow.trimmed();
        if (row.isEmpty())
            continue;

        const auto om = offsetRe.match(row);
        if (om.hasMatch()) {
            offsetMs = om.captured(1).toInt();
            continue;
        }

        int pos = 0;
        QVector<double> times;
        for (;;) {
            const auto m = tagRe.match(row, pos);
            if (!m.hasMatch() || m.capturedStart() != pos)
                break;
            times.append(parseTimestamp(m.captured(1), m.captured(2), m.captured(3)));
            pos = m.capturedEnd();
        }

        const QString text = row.mid(pos).trimmed();
        if (!times.isEmpty()) {
            anyTime = true;
            if (text.isEmpty())
                continue;
            for (double t : times)
                pending.push_back({t, text});
        } else if (!row.startsWith(QLatin1Char('['))) {
            pending.push_back({-1.0, row});
        }
        // Other [tag:value] metadata rows are ignored.
    }

    if (anyTime) {
        QVector<LyricsEngine::Line> timed;
        for (const LyricsEngine::Line& l : pending) {
            if (l.time >= 0.0)
                timed.push_back({qMax(0.0, l.time - offsetMs / 1000.0), l.text});
        }
        std::sort(timed.begin(), timed.end(),
                  [](const LyricsEngine::Line& a, const LyricsEngine::Line& b) {
                      return a.time < b.time;
                  });
        syncedOut = !timed.isEmpty();
        return timed;
    }

    // Unsynced text: drop lines that held only metadata.
    QVector<LyricsEngine::Line> plain;
    for (const LyricsEngine::Line& l : pending) {
        if (!l.text.isEmpty())
            plain.push_back({-1.0, l.text});
    }
    return plain;
}

QString stripBom(QString text)
{
    if (text.startsWith(QChar(0xFEFF)))
        text.remove(0, 1);
    return text;
}

} // namespace

LyricsEngine::LyricsEngine(AudioPlayer* player, QObject* parent)
    : QObject(parent), m_player(player), m_net(new QNetworkAccessManager(this))
{
    connect(m_player, &AudioPlayer::currentChanged, this, &LyricsEngine::onTrackChanged);
    connect(m_player, &AudioPlayer::positionChanged, this, &LyricsEngine::onPositionChanged);
    onTrackChanged();
}

void LyricsEngine::onTrackChanged()
{
    if (!m_player->hasTrack()) {
        clearAll();
        return;
    }

    const QString path = m_player->filePath();
    if (path == m_loadedPath)
        return;

    m_loadedPath = path;
    m_pendingPath.clear();

    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }

    setLines({}, false);

    // 1. A dropped .lrc next to the song always wins.
    if (loadLocalLrc(path))
        return;

    // 2. Cached online result.
    if (m_onlineCache.contains(path)) {
        parseOnlineBody(m_onlineCache.value(path));
        return;
    }
    if (m_onlineMiss.contains(path)) {
        setStatus(QStringLiteral("none"));
        return;
    }

    // 3. Search the internet.
    requestOnline();
}

bool LyricsEngine::loadLocalLrc(const QString& audioPath)
{
    if (audioPath.isEmpty())
        return false;
    const QFileInfo fi(audioPath);
    const QString folder = fi.absolutePath();
    const QString base = fi.completeBaseName();
    const QStringList names = {base + QStringLiteral(".lrc"), base + QStringLiteral(".LRC")};

    for (const QString& name : names) {
        QFile file(folder + QLatin1Char('/') + name);
        if (!file.exists() || !file.open(QIODevice::ReadOnly))
            continue;
        const QString text = stripBom(QString::fromUtf8(file.readAll()));
        file.close();
        bool synced = false;
        const QVector<Line> parsed = parseLyrics(text, synced);
        if (parsed.isEmpty())
            continue;
        setLines(parsed, synced);
        setStatus(synced ? QStringLiteral("synced") : QStringLiteral("plain"));
        return true;
    }
    return false;
}

void LyricsEngine::requestOnline()
{
    const QString title = m_player->title().trimmed();
    const QString artist = m_player->artist().trimmed();
    const QString album = m_player->album().trimmed();
    if (title.isEmpty()) {
        m_onlineMiss.insert(m_loadedPath);
        setStatus(QStringLiteral("none"));
        return;
    }

    QUrl url(QStringLiteral("https://lrclib.net/api/search"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("track_name"), title);
    if (!artist.isEmpty() && artist.compare(QStringLiteral("Unknown Artist"), Qt::CaseInsensitive) != 0)
        query.addQueryItem(QStringLiteral("artist_name"), artist);
    if (!album.isEmpty() && album.compare(QStringLiteral("Unknown Album"), Qt::CaseInsensitive) != 0)
        query.addQueryItem(QStringLiteral("album_name"), album);
    url.setQuery(query);

    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("mish/1.0 (https://github.com/joshcayo/mish)"));
    request.setTransferTimeout(9000);

    m_pendingPath = m_loadedPath;
    setStatus(QStringLiteral("loading"));
    m_reply = m_net->get(request);
    connect(m_reply, &QNetworkReply::finished, this, &LyricsEngine::onReplyFinished);
}

void LyricsEngine::onReplyFinished()
{
    QNetworkReply* reply = qobject_cast<QNetworkReply*>(sender());
    if (!reply)
        return;
    if (reply == m_reply)
        m_reply = nullptr;
    reply->deleteLater();

    if (m_pendingPath != m_loadedPath)
        return; // the track changed while the request was running

    if (reply->error() != QNetworkReply::NoError) {
        setStatus(QStringLiteral("none"));
        return;
    }

    const QByteArray body = reply->readAll();
    const bool hadLyrics = [this, body]() {
        const QJsonDocument doc = QJsonDocument::fromJson(body);
        if (!doc.isArray())
            return false;
        for (const QJsonValue& v : doc.array()) {
            const QJsonObject o = v.toObject();
            if (!o.value(QStringLiteral("syncedLyrics")).toString().trimmed().isEmpty()
                || !o.value(QStringLiteral("plainLyrics")).toString().trimmed().isEmpty())
                return true;
        }
        return false;
    }();

    if (!hadLyrics) {
        m_onlineMiss.insert(m_loadedPath);
        setLines({}, false);
        setStatus(QStringLiteral("none"));
        return;
    }

    m_onlineCache.insert(m_loadedPath, body);
    parseOnlineBody(body);
}

void LyricsEngine::parseOnlineBody(const QByteArray& body)
{
    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(body, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isArray()) {
        setStatus(QStringLiteral("none"));
        return;
    }

    const double wantDuration = m_player->duration();
    QString bestSynced;
    QString bestPlain;
    double syncedScore = -1.0;
    double plainScore = -1.0;

    for (const QJsonValue& value : doc.array()) {
        const QJsonObject o = value.toObject();
        if (o.value(QStringLiteral("instrumental")).toBool())
            continue;
        const QString synced = o.value(QStringLiteral("syncedLyrics")).toString();
        const QString plain = o.value(QStringLiteral("plainLyrics")).toString();
        const bool haveSynced = !synced.trimmed().isEmpty();
        const bool havePlain = !plain.trimmed().isEmpty();
        if (!haveSynced && !havePlain)
            continue;

        const double duration = o.value(QStringLiteral("duration")).toDouble();
        double score = haveSynced ? 2.0 : 1.0;
        if (wantDuration > 0.0 && duration > 0.0) {
            const double diff = std::abs(duration - wantDuration);
            if (diff <= 2.5)
                score += 2.0;
            else if (diff <= 6.0)
                score += 1.0;
        }

        if (haveSynced && score > syncedScore) {
            syncedScore = score;
            bestSynced = synced;
        }
        if (havePlain && score > plainScore) {
            plainScore = score;
            bestPlain = plain;
        }
    }

    bool synced = false;
    if (!bestSynced.isEmpty()) {
        QVector<Line> parsed = parseLyrics(bestSynced, synced);
        if (!parsed.isEmpty()) {
            setLines(parsed, true);
            setStatus(QStringLiteral("synced"));
            return;
        }
    }
    if (!bestPlain.isEmpty()) {
        QVector<Line> parsed = parseLyrics(bestPlain, synced);
        if (!parsed.isEmpty()) {
            setLines(parsed, false);
            setStatus(QStringLiteral("plain"));
            return;
        }
    }
    setLines({}, false);
    setStatus(QStringLiteral("none"));
}

void LyricsEngine::setLines(const QVector<Line>& parsed, bool synced)
{
    m_parsed = parsed;
    m_synced = synced && !parsed.isEmpty();
    m_lines.clear();
    m_lines.reserve(parsed.size());
    for (const Line& line : parsed) {
        QVariantMap entry;
        entry.insert(QStringLiteral("time"), line.time);
        entry.insert(QStringLiteral("text"), line.text);
        m_lines.append(entry);
    }
    emit linesChanged();
    applyActiveLine(true);
}

void LyricsEngine::setStatus(const QString& status)
{
    if (m_status == status)
        return;
    m_status = status;
    emit statusChanged();
}

void LyricsEngine::clearAll()
{
    m_loadedPath.clear();
    m_pendingPath.clear();
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }
    if (!m_parsed.isEmpty() || !m_lines.isEmpty()) {
        m_parsed.clear();
        m_lines.clear();
        emit linesChanged();
    }
    if (m_activeLine != -1) {
        m_activeLine = -1;
        emit activeLineChanged();
    }
    setStatus(QStringLiteral("idle"));
}

void LyricsEngine::onPositionChanged()
{
    applyActiveLine();
}

void LyricsEngine::applyActiveLine(bool force)
{
    int index = -1;
    if (m_synced && !m_parsed.isEmpty()) {
        const double position = m_player->position() + 0.12;
        for (int i = 0; i < m_parsed.size(); ++i) {
            if (m_parsed[i].time <= position)
                index = i;
            else
                break;
        }
        if (index < 0)
            index = 0;
    }
    if (force || index != m_activeLine) {
        m_activeLine = index;
        emit activeLineChanged();
    }
}

} // namespace mish
