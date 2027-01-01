#pragma once

#include <QImage>
#include <QString>
#include <filesystem>

namespace mish {

// One song in the library. The real filesystem path is kept so non-ASCII paths
// still open on Windows; fullPath is the UTF-8 copy used for display and matching.
struct Track {
    QString filename;
    QString fullPath;
    std::filesystem::path path;

    QString title;
    QString artist;
    QString album;

    double duration = 0.0;   // seconds
    int trackNumber = 0;
    QString artId;           // key in the image provider, empty when there is no cover
    QImage cover;            // embedded cover, if any
};

} // namespace mish
