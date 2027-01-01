#pragma once

#include "track.h"

#include <QAbstractListModel>
#include <QHash>
#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

class ArtProvider;

namespace mish {

struct AlbumEntry {
    QString key;
    QString name;
    QString artist;
    QString artId;
    double duration = 0.0;
    int trackCount = 0;
    QVector<int> indexes;
};

struct ArtistEntry {
    QString name;
    QString artId;
    int trackCount = 0;
    int albumCount = 0;
};

QString formatTime(double seconds);
QString formatLongDuration(double seconds);

class TrackModel : public QAbstractListModel
{
    Q_OBJECT
public:
    enum Roles {
        TitleRole = Qt::UserRole + 1,
        ArtistRole,
        AlbumRole,
        DurationRole,
        DurationTextRole,
        ArtRole,
        FileNameRole,
        TrackNumberRole
    };
    explicit TrackModel(QObject* parent = nullptr);

    void setSource(const QVector<Track>* tracks);

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

private:
    const QVector<Track>* m_tracks = nullptr;
};

class AlbumModel : public QAbstractListModel
{
    Q_OBJECT
public:
    enum Roles {
        KeyRole = Qt::UserRole + 1,
        NameRole,
        ArtistRole,
        ArtRole,
        TrackCountRole,
        DurationTextRole
    };
    explicit AlbumModel(QObject* parent = nullptr);

    void setSource(const QVector<AlbumEntry>* albums);

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

private:
    const QVector<AlbumEntry>* m_albums = nullptr;
};

class ArtistModel : public QAbstractListModel
{
    Q_OBJECT
public:
    enum Roles {
        NameRole = Qt::UserRole + 1,
        ArtRole,
        TrackCountRole,
        AlbumCountRole
    };
    explicit ArtistModel(QObject* parent = nullptr);

    void setSource(const QVector<ArtistEntry>* artists);

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

private:
    const QVector<ArtistEntry>* m_artists = nullptr;
};

class Library : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString folder READ folder NOTIFY folderChanged)
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)
    Q_PROPERTY(bool initialized READ initialized NOTIFY initializedChanged)
    Q_PROPERTY(int trackCount READ trackCount NOTIFY libraryChanged)
    Q_PROPERTY(int albumCount READ albumCount NOTIFY libraryChanged)
    Q_PROPERTY(int artistCount READ artistCount NOTIFY libraryChanged)
    Q_PROPERTY(QString totalDurationText READ totalDurationText NOTIFY libraryChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)

public:
    explicit Library(ArtProvider* artProvider, QObject* parent = nullptr);

    void initialize();

    QString folder() const { return m_folder; }
    bool scanning() const { return m_scanning; }
    bool initialized() const { return m_initialized; }
    int trackCount() const { return m_tracks.size(); }
    int albumCount() const { return m_albums.size(); }
    int artistCount() const { return m_artists.size(); }
    QString totalDurationText() const;
    QString error() const { return m_error; }
    QString status() const { return m_status; }

    const QVector<Track>& tracks() const { return m_tracks; }
    int indexOfPath(const QString& fullPath) const;

    TrackModel* trackModel() { return &m_trackModel; }
    AlbumModel* albumModel() { return &m_albumModel; }
    ArtistModel* artistModel() { return &m_artistModel; }

    Q_INVOKABLE void setFolder(const QString& pathOrUrl);
    Q_INVOKABLE void rescan();
    Q_INVOKABLE void dismissError();

    Q_INVOKABLE QVariantMap albumInfo(const QString& key) const;
    Q_INVOKABLE QVariantList albumTracks(const QString& key) const;
    Q_INVOKABLE QVariantList albumIndexes(const QString& key) const;
    Q_INVOKABLE QVariantList allIndexes() const;

    // Three quick accent colours for a cover (empty list when the art is missing).
    Q_INVOKABLE QVariantList artPalette(const QString& artId) const;

    Q_INVOKABLE QVariantMap artistInfo(const QString& name) const;
    Q_INVOKABLE QVariantList artistTracks(const QString& name) const;
    Q_INVOKABLE QVariantList artistIndexes(const QString& name) const;
    Q_INVOKABLE QVariantList artistAlbums(const QString& name) const;

    Q_INVOKABLE QVariantMap search(const QString& query) const;
    Q_INVOKABLE QVariantList albumCards() const;

signals:
    void folderChanged();
    void scanningChanged();
    void initializedChanged();
    void libraryChanged();
    void errorChanged();
    void statusChanged();

private:
    struct ScanOutcome {
        QVector<Track> tracks;
    };

    void startScan(const QString& folder, bool initial, bool userVisible);
    void finishScan(const QString& folder, const QVector<Track>& tracks, bool initial);
    void applyTracks(QVector<Track> tracks);
    void rebuildIndexes();
    void setError(const QString& message);
    void setStatus(const QString& message);

    QString loadConfig() const;
    void saveConfig(const QString& path) const;

    ArtProvider* m_artProvider = nullptr;
    QString m_folder;
    QString m_error;
    QString m_status;
    bool m_scanning = false;
    bool m_initialized = false;
    int m_generation = 0;
    int m_scanToken = 0;

    QVector<Track> m_tracks;
    QVector<AlbumEntry> m_albums;
    QVector<ArtistEntry> m_artists;
    QHash<QString, int> m_albumByKey;
    QHash<QString, int> m_artistByName;

    TrackModel m_trackModel;
    AlbumModel m_albumModel;
    ArtistModel m_artistModel;

    QTimer m_autoScanTimer;
};

} // namespace mish
