#include "library.h"
#include "artprovider.h"
#include "pathutil.h"

#include <QCollator>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QSet>
#include <QTextStream>
#include <QUrl>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <iostream>

#include <taglib/attachedpictureframe.h>
#include <taglib/audioproperties.h>
#include <taglib/tfile.h>
#include <taglib/tpropertymap.h>
#include <taglib/fileref.h>
#include <taglib/flacfile.h>
#include <taglib/flacpicture.h>
#include <taglib/id3v2tag.h>
#include <taglib/mpegfile.h>
#include <taglib/tag.h>

namespace fs = std::filesystem;

namespace mish {

namespace {

constexpr int kAutoScanIntervalMs = 120 * 1000;

QString lowerAscii(QString s)
{
    return s.toLower();
}

void extractMetadata(Track& track)
{
    track.title = track.filename;
    track.artist = QStringLiteral("Unknown Artist");
    track.album = QStringLiteral("Unknown Album");
    track.cover = QImage();

    TagLib::FileRef f(track.path.c_str());
    if (f.isNull() || !f.tag())
        return;

    TagLib::Tag* tag = f.tag();
    if (!tag->title().isEmpty())
        track.title = QString::fromStdString(tag->title().to8Bit(true));
    if (!tag->artist().isEmpty())
        track.artist = QString::fromStdString(tag->artist().to8Bit(true));
    if (!tag->album().isEmpty())
        track.album = QString::fromStdString(tag->album().to8Bit(true));

    if (const auto* props = f.audioProperties())
        track.duration = double(props->lengthInMilliseconds()) / 1000.0;

    // Track number, when the file has one.
    if (TagLib::File* file = f.file()) {
        const TagLib::PropertyMap props = file->properties();
        auto it = props.find("TRACKNUMBER");
        if (it != props.end() && !it->second.isEmpty())
            track.trackNumber = QString::fromStdString(it->second.toString().to8Bit(true)).toInt();
    }

    const QString ext = QFileInfo(track.fullPath).suffix().toLower();

    if (ext == QStringLiteral("mp3")) {
        auto* mpeg = dynamic_cast<TagLib::MPEG::File*>(f.file());
        if (!mpeg)
            return;
        TagLib::ID3v2::Tag* id3 = mpeg->ID3v2Tag();
        if (!id3)
            return;

        TagLib::ID3v2::AttachedPictureFrame* best = nullptr;
        for (auto* frame : id3->frameList(TagLib::ByteVector("APIC"))) {
            auto* picture = dynamic_cast<TagLib::ID3v2::AttachedPictureFrame*>(frame);
            if (!picture)
                continue;
            if (!best)
                best = picture;
            if (picture->type() == TagLib::ID3v2::AttachedPictureFrame::FrontCover) {
                best = picture;
                break;
            }
        }
        if (best) {
            const TagLib::ByteVector data = best->picture();
            QImage image;
            if (image.loadFromData(reinterpret_cast<const uchar*>(data.data()), int(data.size())))
                track.cover = image;
        }
    } else if (ext == QStringLiteral("flac")) {
        auto* flac = dynamic_cast<TagLib::FLAC::File*>(f.file());
        if (!flac)
            return;
        const auto pictures = flac->pictureList();
        if (pictures.isEmpty())
            return;

        TagLib::FLAC::Picture* best = pictures.front();
        for (auto* pic : pictures) {
            if (pic->type() == TagLib::FLAC::Picture::FrontCover) {
                best = pic;
                break;
            }
        }
        const TagLib::ByteVector data = best->data();
        QImage image;
        if (image.loadFromData(reinterpret_cast<const uchar*>(data.data()), int(data.size())))
            track.cover = image;
    }
}

QVector<Track> scanMusicFolder(const QString& folderPath)
{
    QVector<Track> playlist;
    const fs::path root = pathutil::fromUtf8(folderPath.toUtf8().toStdString());
    std::error_code ec;
    if (!fs::exists(root, ec) || !fs::is_directory(root, ec))
        return playlist;

    try {
        for (const auto& entry : fs::recursive_directory_iterator(
                 root, fs::directory_options::skip_permission_denied)) {
            if (!entry.is_regular_file())
                continue;

            const QString ext = QString::fromStdString(pathutil::toUtf8(entry.path().extension())).toLower();
            if (ext != QStringLiteral(".mp3") && ext != QStringLiteral(".ogg") &&
                ext != QStringLiteral(".wav") && ext != QStringLiteral(".flac"))
                continue;

            Track track;
            track.path = entry.path();
            track.fullPath = QString::fromStdString(pathutil::toUtf8(entry.path()));
            track.filename = QString::fromStdString(pathutil::toUtf8(entry.path().filename()));
            extractMetadata(track);
            playlist.push_back(std::move(track));
        }
    } catch (const fs::filesystem_error& e) {
        std::cerr << "[Filesystem Error during scan]: " << e.what() << '\n';
    }

    // Stable order on every platform: grouped by folder path.
    std::sort(playlist.begin(), playlist.end(), [](const Track& a, const Track& b) {
        return QString::compare(a.fullPath, b.fullPath, Qt::CaseInsensitive) < 0;
    });

    return playlist;
}

} // namespace

QString formatTime(double seconds)
{
    if (!(seconds > 0.0) || !std::isfinite(seconds))
        return QStringLiteral("0:00");
    const int total = int(seconds);
    return QStringLiteral("%1:%2").arg(total / 60).arg(total % 60, 2, 10, QLatin1Char('0'));
}

QString formatLongDuration(double seconds)
{
    if (!(seconds > 0.0))
        return QStringLiteral("0 min");
    const int minutes = int(seconds / 60.0 + 0.5);
    const int hours = minutes / 60;
    const int mins = minutes % 60;
    if (hours > 0)
        return QStringLiteral("%1 hr %2 min").arg(hours).arg(mins);
    return QStringLiteral("%1 min").arg(mins);
}

// ---------------------------------------------------------------------------
// Models
// ---------------------------------------------------------------------------

TrackModel::TrackModel(QObject* parent) : QAbstractListModel(parent) {}

void TrackModel::setSource(const QVector<Track>* tracks)
{
    beginResetModel();
    m_tracks = tracks;
    endResetModel();
}

int TrackModel::rowCount(const QModelIndex& parent) const
{
    if (parent.isValid() || !m_tracks)
        return 0;
    return m_tracks->size();
}

QVariant TrackModel::data(const QModelIndex& index, int role) const
{
    if (!m_tracks || !index.isValid() || index.row() < 0 || index.row() >= m_tracks->size())
        return {};
    const Track& t = (*m_tracks)[index.row()];
    switch (role) {
    case TitleRole:       return t.title;
    case ArtistRole:      return t.artist;
    case AlbumRole:       return t.album;
    case DurationRole:    return t.duration;
    case DurationTextRole:return formatTime(t.duration);
    case ArtRole:         return t.artId;
    case FileNameRole:    return t.filename;
    case TrackNumberRole: return t.trackNumber;
    default:              return {};
    }
}

QHash<int, QByteArray> TrackModel::roleNames() const
{
    return {
        {TitleRole, "title"},
        {ArtistRole, "artist"},
        {AlbumRole, "album"},
        {DurationRole, "duration"},
        {DurationTextRole, "durationText"},
        {ArtRole, "artId"},
        {FileNameRole, "fileName"},
        {TrackNumberRole, "trackNumber"}
    };
}

AlbumModel::AlbumModel(QObject* parent) : QAbstractListModel(parent) {}

void AlbumModel::setSource(const QVector<AlbumEntry>* albums)
{
    beginResetModel();
    m_albums = albums;
    endResetModel();
}

int AlbumModel::rowCount(const QModelIndex& parent) const
{
    if (parent.isValid() || !m_albums)
        return 0;
    return m_albums->size();
}

QVariant AlbumModel::data(const QModelIndex& index, int role) const
{
    if (!m_albums || !index.isValid() || index.row() < 0 || index.row() >= m_albums->size())
        return {};
    const AlbumEntry& a = (*m_albums)[index.row()];
    switch (role) {
    case KeyRole:        return a.key;
    case NameRole:       return a.name;
    case ArtistRole:     return a.artist;
    case ArtRole:        return a.artId;
    case TrackCountRole: return a.trackCount;
    case DurationTextRole: return formatLongDuration(a.duration);
    default:             return {};
    }
}

QHash<int, QByteArray> AlbumModel::roleNames() const
{
    return {
        {KeyRole, "albumKey"},
        {NameRole, "name"},
        {ArtistRole, "artist"},
        {ArtRole, "artId"},
        {TrackCountRole, "trackCount"},
        {DurationTextRole, "durationText"}
    };
}

ArtistModel::ArtistModel(QObject* parent) : QAbstractListModel(parent) {}

void ArtistModel::setSource(const QVector<ArtistEntry>* artists)
{
    beginResetModel();
    m_artists = artists;
    endResetModel();
}

int ArtistModel::rowCount(const QModelIndex& parent) const
{
    if (parent.isValid() || !m_artists)
        return 0;
    return m_artists->size();
}

QVariant ArtistModel::data(const QModelIndex& index, int role) const
{
    if (!m_artists || !index.isValid() || index.row() < 0 || index.row() >= m_artists->size())
        return {};
    const ArtistEntry& a = (*m_artists)[index.row()];
    switch (role) {
    case NameRole:       return a.name;
    case ArtRole:        return a.artId;
    case TrackCountRole: return a.trackCount;
    case AlbumCountRole: return a.albumCount;
    default:             return {};
    }
}

QHash<int, QByteArray> ArtistModel::roleNames() const
{
    return {
        {NameRole, "name"},
        {ArtRole, "artId"},
        {TrackCountRole, "trackCount"},
        {AlbumCountRole, "albumCount"}
    };
}

// ---------------------------------------------------------------------------
// Library
// ---------------------------------------------------------------------------

Library::Library(ArtProvider* artProvider, QObject* parent)
    : QObject(parent), m_artProvider(artProvider)
{
    m_autoScanTimer.setInterval(kAutoScanIntervalMs);
    connect(&m_autoScanTimer, &QTimer::timeout, this, [this]() {
        if (!m_scanning && !m_folder.isEmpty())
            startScan(m_folder, false, false);
    });
}

void Library::initialize()
{
    const QString saved = loadConfig();
    if (!saved.isEmpty()) {
        const fs::path p = pathutil::fromUtf8(saved.toUtf8().toStdString());
        std::error_code ec;
        if (fs::exists(p, ec) && fs::is_directory(p, ec)) {
            m_folder = saved;
            emit folderChanged();
            startScan(saved, true, true);
            return;
        }
        setError(QStringLiteral("Your music folder is missing. Choose a new folder."));
    }
    m_initialized = true;
    emit initializedChanged();
}

QString Library::totalDurationText() const
{
    double total = 0.0;
    for (const Track& t : m_tracks)
        total += t.duration;
    return formatLongDuration(total);
}

QVariantList Library::artPalette(const QString& artId) const
{
    if (!m_artProvider || artId.isEmpty())
        return {};
    return m_artProvider->palette(artId);
}

int Library::indexOfPath(const QString& fullPath) const
{
    for (int i = 0; i < m_tracks.size(); ++i) {
        if (m_tracks[i].fullPath == fullPath)
            return i;
    }
    return -1;
}

void Library::setError(const QString& message)
{
    if (m_error == message)
        return;
    m_error = message;
    emit errorChanged();
}

void Library::setStatus(const QString& message)
{
    if (m_status == message)
        return;
    m_status = message;
    emit statusChanged();
}

void Library::dismissError()
{
    setError(QString());
}

void Library::setFolder(const QString& pathOrUrl)
{
    if (m_scanning)
        return;

    QString path = pathOrUrl;
    if (pathOrUrl.startsWith(QStringLiteral("file:"))) {
        const QUrl url(pathOrUrl);
        if (url.isLocalFile())
            path = url.toLocalFile();
    }
    path = QDir::cleanPath(path);

    const fs::path p = pathutil::fromUtf8(path.toUtf8().toStdString());
    std::error_code ec;
    if (path.isEmpty() || !fs::exists(p, ec) || !fs::is_directory(p, ec)) {
        setError(QStringLiteral("That folder does not exist."));
        return;
    }

    setError(QString());
    startScan(path, false, true);
}

void Library::rescan()
{
    if (m_scanning || m_folder.isEmpty())
        return;
    const QString folder = m_folder;
    startScan(folder, false, true);
}

void Library::startScan(const QString& folder, bool initial, bool userVisible)
{
    const int token = ++m_scanToken;
    if (userVisible) {
        m_autoScanTimer.stop();
        setError(QString());
    }

    m_scanning = true;
    emit scanningChanged();

    auto* watcher = new QFutureWatcher<ScanOutcome>(this);
    connect(watcher, &QFutureWatcher<ScanOutcome>::finished, this, [this, watcher, folder, initial, token]() {
        const ScanOutcome outcome = watcher->result();
        watcher->deleteLater();
        if (token != m_scanToken)
            return;
        finishScan(folder, outcome.tracks, initial);
    });
    watcher->setFuture(QtConcurrent::run([folder]() {
        ScanOutcome outcome;
        outcome.tracks = scanMusicFolder(folder);
        return outcome;
    }));
}

void Library::finishScan(const QString& folder, const QVector<Track>& tracks, bool initial)
{
    m_scanning = false;
    emit scanningChanged();

    const bool isNewFolder = (folder != m_folder);

    if (tracks.isEmpty()) {
        if (isNewFolder && !m_folder.isEmpty()) {
            // Tried to switch to an empty folder: keep the current library.
            setError(QStringLiteral("No playable music files were found in that folder."));
        } else {
            // First run or the current folder became empty.
            applyTracks({});
            if (!folder.isEmpty())
                setError(QStringLiteral("No playable music files were found in that folder. Add .mp3, .wav, .ogg or .flac files."));
        }
        if (!m_initialized) {
            m_initialized = true;
            emit initializedChanged();
        }
        return;
    }

    m_folder = folder;
    saveConfig(folder);
    emit folderChanged();

    applyTracks(tracks);
    setError(QString());
    setStatus(QStringLiteral("%1 songs scanned").arg(m_tracks.size()));

    if (!m_initialized) {
        m_initialized = true;
        emit initializedChanged();
    }
    m_autoScanTimer.start();
    Q_UNUSED(initial);
}

void Library::applyTracks(QVector<Track> tracks)
{
    ++m_generation;
    if (m_artProvider)
        m_artProvider->clear();

    for (int i = 0; i < tracks.size(); ++i) {
        Track& t = tracks[i];
        if (!t.cover.isNull() && m_artProvider) {
            const QString id = QStringLiteral("a%1_%2").arg(m_generation).arg(i);
            m_artProvider->setCover(id, t.cover);
            t.artId = id;
        } else {
            t.artId.clear();
        }
    }

    m_tracks = std::move(tracks);
    rebuildIndexes();

    m_trackModel.setSource(&m_tracks);
    m_albumModel.setSource(&m_albums);
    m_artistModel.setSource(&m_artists);

    emit libraryChanged();
}

void Library::rebuildIndexes()
{
    m_albums.clear();
    m_artists.clear();
    m_albumByKey.clear();
    m_artistByName.clear();

    QSet<QString> countedAlbums;

    for (int i = 0; i < m_tracks.size(); ++i) {
        const Track& t = m_tracks[i];

        const QString albumKey = t.album + QChar(0x1f) + t.artist;
        int albumIndex = m_albumByKey.value(albumKey, -1);
        if (albumIndex < 0) {
            AlbumEntry entry;
            entry.key = albumKey;
            entry.name = t.album;
            entry.artist = t.artist;
            albumIndex = m_albums.size();
            m_albums.push_back(entry);
            m_albumByKey.insert(albumKey, albumIndex);
        }
        AlbumEntry& album = m_albums[albumIndex];
        album.indexes.push_back(i);
        album.trackCount++;
        album.duration += t.duration;
        if (album.artId.isEmpty() && !t.artId.isEmpty())
            album.artId = t.artId;

        int artistIndex = m_artistByName.value(t.artist, -1);
        if (artistIndex < 0) {
            ArtistEntry entry;
            entry.name = t.artist;
            artistIndex = m_artists.size();
            m_artists.push_back(entry);
            m_artistByName.insert(t.artist, artistIndex);
        }
        ArtistEntry& artist = m_artists[artistIndex];
        artist.trackCount++;
        if (artist.artId.isEmpty() && !t.artId.isEmpty())
            artist.artId = t.artId;
        const QString artistAlbumKey = t.artist + QChar(0x1f) + albumKey;
        if (!countedAlbums.contains(artistAlbumKey)) {
            countedAlbums.insert(artistAlbumKey);
            artist.albumCount++;
        }
    }

    auto albumLess = [](const AlbumEntry& a, const AlbumEntry& b) {
        const int c = QString::compare(a.name, b.name, Qt::CaseInsensitive);
        if (c != 0)
            return c < 0;
        return QString::compare(a.artist, b.artist, Qt::CaseInsensitive) < 0;
    };
    std::sort(m_albums.begin(), m_albums.end(), albumLess);
    m_albumByKey.clear();
    for (int i = 0; i < m_albums.size(); ++i)
        m_albumByKey.insert(m_albums[i].key, i);

    std::sort(m_artists.begin(), m_artists.end(), [](const ArtistEntry& a, const ArtistEntry& b) {
        return QString::compare(a.name, b.name, Qt::CaseInsensitive) < 0;
    });
    m_artistByName.clear();
    for (int i = 0; i < m_artists.size(); ++i)
        m_artistByName.insert(m_artists[i].name, i);
}

QVariantMap Library::albumInfo(const QString& key) const
{
    const int idx = m_albumByKey.value(key, -1);
    if (idx < 0)
        return {};
    const AlbumEntry& a = m_albums[idx];
    return {
        {QStringLiteral("key"), a.key},
        {QStringLiteral("name"), a.name},
        {QStringLiteral("artist"), a.artist},
        {QStringLiteral("artId"), a.artId},
        {QStringLiteral("trackCount"), a.trackCount},
        {QStringLiteral("durationText"), formatLongDuration(a.duration)},
        {QStringLiteral("duration"), a.duration}
    };
}

QVariantList Library::albumTracks(const QString& key) const
{
    QVariantList list;
    const int idx = m_albumByKey.value(key, -1);
    if (idx < 0)
        return list;
    for (int i : m_albums[idx].indexes) {
        const Track& t = m_tracks[i];
        list.push_back(QVariantMap{
            {QStringLiteral("index"), i},
            {QStringLiteral("title"), t.title},
            {QStringLiteral("artist"), t.artist},
            {QStringLiteral("album"), t.album},
            {QStringLiteral("durationText"), formatTime(t.duration)},
            {QStringLiteral("duration"), t.duration},
            {QStringLiteral("artId"), t.artId},
            {QStringLiteral("trackNumber"), t.trackNumber}
        });
    }
    return list;
}

QVariantList Library::albumIndexes(const QString& key) const
{
    QVariantList list;
    const int idx = m_albumByKey.value(key, -1);
    if (idx < 0)
        return list;
    for (int i : m_albums[idx].indexes)
        list.push_back(i);
    return list;
}

QVariantList Library::allIndexes() const
{
    QVariantList list;
    list.reserve(m_tracks.size());
    for (int i = 0; i < m_tracks.size(); ++i)
        list.push_back(i);
    return list;
}

QVariantMap Library::artistInfo(const QString& name) const
{
    const int idx = m_artistByName.value(name, -1);
    if (idx < 0)
        return {};
    const ArtistEntry& a = m_artists[idx];
    double total = 0.0;
    for (const Track& t : m_tracks) {
        if (t.artist == name)
            total += t.duration;
    }
    return {
        {QStringLiteral("name"), a.name},
        {QStringLiteral("artId"), a.artId},
        {QStringLiteral("trackCount"), a.trackCount},
        {QStringLiteral("albumCount"), a.albumCount},
        {QStringLiteral("durationText"), formatLongDuration(total)}
    };
}

QVariantList Library::artistTracks(const QString& name) const
{
    QVariantList list;
    for (int i = 0; i < m_tracks.size(); ++i) {
        const Track& t = m_tracks[i];
        if (t.artist != name)
            continue;
        list.push_back(QVariantMap{
            {QStringLiteral("index"), i},
            {QStringLiteral("title"), t.title},
            {QStringLiteral("artist"), t.artist},
            {QStringLiteral("album"), t.album},
            {QStringLiteral("durationText"), formatTime(t.duration)},
            {QStringLiteral("duration"), t.duration},
            {QStringLiteral("artId"), t.artId},
            {QStringLiteral("trackNumber"), t.trackNumber}
        });
    }
    return list;
}

QVariantList Library::artistIndexes(const QString& name) const
{
    QVariantList list;
    for (int i = 0; i < m_tracks.size(); ++i) {
        if (m_tracks[i].artist == name)
            list.push_back(i);
    }
    return list;
}

QVariantList Library::artistAlbums(const QString& name) const
{
    QVariantList list;
    for (const AlbumEntry& a : m_albums) {
        if (a.artist != name)
            continue;
        list.push_back(QVariantMap{
            {QStringLiteral("key"), a.key},
            {QStringLiteral("name"), a.name},
            {QStringLiteral("artist"), a.artist},
            {QStringLiteral("artId"), a.artId},
            {QStringLiteral("trackCount"), a.trackCount},
            {QStringLiteral("durationText"), formatLongDuration(a.duration)}
        });
    }
    return list;
}

QVariantList Library::albumCards() const
{
    QVariantList list;
    list.reserve(m_albums.size());
    for (const AlbumEntry& a : m_albums) {
        list.push_back(QVariantMap{
            {QStringLiteral("key"), a.key},
            {QStringLiteral("name"), a.name},
            {QStringLiteral("artist"), a.artist},
            {QStringLiteral("artId"), a.artId},
            {QStringLiteral("trackCount"), a.trackCount},
            {QStringLiteral("durationText"), formatLongDuration(a.duration)}
        });
    }
    return list;
}

QVariantMap Library::search(const QString& query) const
{
    const QString q = query.trimmed();
    QVariantMap result;
    QVariantList songs;
    QVariantList albums;
    QVariantList artists;
    if (q.isEmpty()) {
        result.insert(QStringLiteral("songs"), songs);
        result.insert(QStringLiteral("albums"), albums);
        result.insert(QStringLiteral("artists"), artists);
        return result;
    }

    for (int i = 0; i < m_tracks.size(); ++i) {
        const Track& t = m_tracks[i];
        if (t.title.contains(q, Qt::CaseInsensitive) ||
            t.artist.contains(q, Qt::CaseInsensitive) ||
            t.album.contains(q, Qt::CaseInsensitive)) {
            songs.push_back(QVariantMap{
                {QStringLiteral("index"), i},
                {QStringLiteral("title"), t.title},
                {QStringLiteral("artist"), t.artist},
                {QStringLiteral("album"), t.album},
                {QStringLiteral("durationText"), formatTime(t.duration)},
                {QStringLiteral("artId"), t.artId}
            });
            if (songs.size() >= 30)
                break;
        }
    }
    for (const AlbumEntry& a : m_albums) {
        if (a.name.contains(q, Qt::CaseInsensitive) || a.artist.contains(q, Qt::CaseInsensitive)) {
            albums.push_back(QVariantMap{
                {QStringLiteral("key"), a.key},
                {QStringLiteral("name"), a.name},
                {QStringLiteral("artist"), a.artist},
                {QStringLiteral("artId"), a.artId},
                {QStringLiteral("trackCount"), a.trackCount},
                {QStringLiteral("durationText"), formatLongDuration(a.duration)}
            });
        }
    }
    for (const ArtistEntry& a : m_artists) {
        if (a.name.contains(q, Qt::CaseInsensitive)) {
            artists.push_back(QVariantMap{
                {QStringLiteral("name"), a.name},
                {QStringLiteral("artId"), a.artId},
                {QStringLiteral("trackCount"), a.trackCount},
                {QStringLiteral("albumCount"), a.albumCount}
            });
        }
    }

    result.insert(QStringLiteral("songs"), songs);
    result.insert(QStringLiteral("albums"), albums);
    result.insert(QStringLiteral("artists"), artists);
    return result;
}

QString Library::loadConfig() const
{
    QFile file(QStringLiteral("mish_config.txt"));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    QTextStream in(&file);
    in.setEncoding(QStringConverter::Utf8);
    const QString path = in.readLine().trimmed();
    file.close();
    return path;
}

void Library::saveConfig(const QString& path) const
{
    QFile file(QStringLiteral("mish_config.txt"));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate))
        return;
    QTextStream out(&file);
    out.setEncoding(QStringConverter::Utf8);
    out << path << '\n';
    file.close();
}

} // namespace mish
