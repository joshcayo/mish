#include "core/artprovider.h"
#include "core/audioplayer.h"
#include "core/library.h"
#include "core/lyricsengine.h"
#include "core/specialmedia.h"
#include "core/visualizeritem.h"

#include <QFile>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QImage>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QRandomGenerator>
#include <QStringList>
#include <QTextStream>
#include <QTimer>
#include <QVariant>

#include <iostream>

// Gives HomePage.qml one random line from the bundled sayings file.
class SayingHelper : public QObject
{
    Q_OBJECT
public:
    explicit SayingHelper(QObject* parent = nullptr) : QObject(parent) {}

    Q_INVOKABLE QString randomSaying()
    {
        QFile file(QStringLiteral(":/homepagesayings.txt"));
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
            return QString();

        QStringList lines;
        QTextStream in(&file);
        while (!in.atEnd()) {
            QString line = in.readLine().trimmed();
            if (line.length() >= 2 && line.startsWith(QLatin1Char('"')) && line.endsWith(QLatin1Char('"')))
                line = line.mid(1, line.length() - 2);
            if (!line.isEmpty())
                lines.append(line);
        }
        if (lines.isEmpty())
            return QString();
        return lines.at(QRandomGenerator::global()->bounded(lines.size()));
    }
};

int main(int argc, char* argv[])
{
    // Keep fractional display scaling (for example 125% on Windows) crisp.
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(
        Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("mish"));
    QCoreApplication::setApplicationName(QStringLiteral("mish"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.2.0"));

    app.setWindowIcon(QIcon(QStringLiteral(":/mishicon.png")));
    // Use the platform text engine so glyphs stay sharp at every DPI scale.
    QQuickWindow::setTextRenderType(QQuickWindow::NativeTextRendering);

    // Bundle the UI font so every OS renders the same thing.
    const QStringList fontFiles = {
        QStringLiteral(":/fonts/Inter-Regular.ttf"),
        QStringLiteral(":/fonts/Inter-Medium.ttf"),
        QStringLiteral(":/fonts/Inter-SemiBold.ttf"),
        QStringLiteral(":/fonts/Inter-Bold.ttf"),
        QStringLiteral(":/fonts/DelaGothicOne-Regular.ttf")
    };
    for (const QString& file : fontFiles) {
        const int id = QFontDatabase::addApplicationFont(file);
        if (id < 0)
            std::cerr << "[Font] Failed to load " << file.toStdString() << '\n';
    }

    auto* artProvider = new ArtProvider(); // owned by the QML engine below
    mish::Library library(artProvider);
    mish::AudioPlayer player(&library);
    mish::SpecialMedia special(&player);
    mish::LyricsEngine lyrics(&player);
    SayingHelper sayingHelper;

    qmlRegisterUncreatableType<mish::AudioPlayer>("MishCore", 1, 0, "AudioPlayer",
                                                  QStringLiteral("AudioPlayer is exposed as 'player'"));
    qmlRegisterUncreatableType<mish::SpecialMedia>("MishCore", 1, 0, "SpecialMedia",
                                                   QStringLiteral("SpecialMedia is exposed as 'special'"));
    qmlRegisterType<mish::VisualizerItem>("MishCore", 1, 0, "Visualizer");

    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("art"), artProvider);
    engine.addImageProvider(QStringLiteral("special"), new mish::SpecialImageProvider(&special));
    engine.rootContext()->setContextProperty(QStringLiteral("library"), &library);
    engine.rootContext()->setContextProperty(QStringLiteral("player"), &player);
    engine.rootContext()->setContextProperty(QStringLiteral("special"), &special);
    engine.rootContext()->setContextProperty(QStringLiteral("lyrics"), &lyrics);
    engine.rootContext()->setContextProperty(QStringLiteral("trackModel"), library.trackModel());
    engine.rootContext()->setContextProperty(QStringLiteral("albumModel"), library.albumModel());
    engine.rootContext()->setContextProperty(QStringLiteral("artistModel"), library.artistModel());
    engine.rootContext()->setContextProperty(QStringLiteral("SayingHelper"), &sayingHelper);

    engine.loadFromModule("Mish", "Main");
    if (engine.rootObjects().isEmpty())
        return 1;

    library.initialize();

    QObject* root = engine.rootObjects().first();

    // Test hooks (CI / remote GUI sessions): MISH_TEST_VIEW + MISH_SCREENSHOT, MISH_TEST_AUTOPLAY.
    const QByteArray testAutoplay = qgetenv("MISH_TEST_AUTOPLAY");
    if (testAutoplay == "1") {
        QTimer::singleShot(400, &player, [&player, &library]() {
            if (library.trackCount() > 0)
                player.playIndex(0);
        });
    }

    const QString testPlay = QString::fromUtf8(qgetenv("MISH_TEST_PLAY"));
    if (!testPlay.isEmpty()) {
        QTimer::singleShot(400, &player, [&player, &library, testPlay]() {
            const QString needle = testPlay.toLower();
            for (int i = 0; i < library.trackCount(); ++i) {
                const mish::Track& t = library.tracks()[i];
                const QString hay = (t.title + QLatin1Char(' ') + t.artist + QLatin1Char(' ') + t.album).toLower();
                if (hay.contains(needle)) {
                    player.playIndex(i);
                    return;
                }
            }
        });
    }

    const QString view = QString::fromUtf8(qgetenv("MISH_TEST_VIEW"));
    if (!view.isEmpty()) {
        QString name = view;
        QString key;
        const int sep = view.indexOf(QLatin1Char(':'));
        if (sep > 0) {
            name = view.left(sep);
            key = view.mid(sep + 1);
        }
        QTimer::singleShot(250, root, [root, name, key]() {
            QMetaObject::invokeMethod(root, "showView", Q_ARG(QVariant, QVariant(name)),
                                      Q_ARG(QVariant, QVariant(key)));
        });
    }

    const QString screenshot = QString::fromUtf8(qgetenv("MISH_SCREENSHOT"));
    if (!screenshot.isEmpty()) {
        const int delay = qEnvironmentVariableIntValue("MISH_SCREENSHOT_DELAY") > 0
                              ? qEnvironmentVariableIntValue("MISH_SCREENSHOT_DELAY")
                              : 1100;
        QTimer::singleShot(delay, root, [root, screenshot]() {
            if (auto* window = qobject_cast<QQuickWindow*>(root)) {
                const QImage image = window->grabWindow();
                if (!image.isNull()) {
                    if (image.save(screenshot))
                        std::cout << "[Test] Screenshot saved: " << screenshot.toStdString() << std::endl;
                    else
                        std::cerr << "[Test] Could not save screenshot\n";
                } else {
                    std::cerr << "[Test] grabWindow returned an empty image\n";
                }
            }
            QCoreApplication::exit(0);
        });
    }

    return app.exec();
}

#include "main.moc"
