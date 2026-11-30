// SPDX-License-Identifier: GPL-3.0-or-later
#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QSettings>
#include <QUrl>

#include <KAboutData>
#ifdef GUTTER_HAVE_I18NQML
#include <KLocalizedQmlContext>
#else
#include <KLocalizedContext>
#endif
#include <KLocalizedString>

#include "comicbook.h"
#include "coverimageprovider.h"
#include "library.h"
#include "libraryfilter.h"
#include "libraryshelf.h"
#include "pageimageprovider.h"
#include "panels.h"
#include "progressstore.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    // Use the Plasma style when nothing else was asked for, so Gutter looks
    // native on KDE while still running elsewhere.
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        QQuickStyle::setStyle(QStringLiteral("org.kde.desktop"));
    }

    KLocalizedString::setApplicationDomain("gutter");

    KAboutData about(QStringLiteral("gutter"),
                     i18nc("@title", "Gutter"),
                     QStringLiteral(GUTTER_VERSION),
                     i18n("A comic book reader for KDE"),
                     KAboutLicense::GPL_V3,
                     i18n("© 2026 The Gutter contributors"));
    about.setDesktopFileName(QStringLiteral("io.github.melspec975.Gutter"));
    about.setHomepage(QStringLiteral("https://github.com/MelSpec975/Gutter"));
    about.setBugAddress("https://github.com/MelSpec975/Gutter/issues");
    KAboutData::setApplicationData(about);
    // Prefer the installed icon so themes can restyle it, and fall back to
    // the copy built into the binary.
    QApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral("io.github.melspec975.Gutter"),
                                                 QIcon(QStringLiteral(":/icons/io.github.melspec975.Gutter.svg"))));

    QCommandLineParser parser;
    about.setupCommandLine(&parser);
    parser.addPositionalArgument(QStringLiteral("file"), i18n("Comic book to open"), QStringLiteral("[file]"));
    parser.process(app);
    about.processCommandLine(&parser);

    QQmlApplicationEngine engine;
#ifdef GUTTER_HAVE_I18NQML
    KLocalization::setupLocalizedContext(&engine);
#else
    engine.rootContext()->setContextObject(new KLocalizedContext(&engine));
#endif

    // The engine takes ownership of the provider.
    auto *provider = new PageImageProvider;
    engine.addImageProvider(QStringLiteral("pages"), provider);

    ProgressStore progress;
    ComicBook comic(provider, &progress);

    // Viewing preferences that apply to every book.
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("gutter"), QStringLiteral("gutter"));
    comic.setTwoPageMode(settings.value(QStringLiteral("View/twoPageMode"), false).toBool());
    QObject::connect(&comic, &ComicBook::twoPageModeChanged, &comic, [&comic, &settings] {
        settings.setValue(QStringLiteral("View/twoPageMode"), comic.twoPageMode());
    });
    qmlRegisterSingletonInstance("Gutter", 1, 0, "Comic", &comic);

    Panels panels(&comic);
    panels.setEnabled(settings.value(QStringLiteral("View/panelMode"), false).toBool());
    QObject::connect(&panels, &Panels::enabledChanged, &panels, [&panels, &settings] {
        settings.setValue(QStringLiteral("View/panelMode"), panels.enabled());
    });
    qmlRegisterSingletonInstance("Gutter", 1, 0, "Panels", &panels);

    engine.addImageProvider(QStringLiteral("covers"), new CoverImageProvider);
    Library library(&progress);
    LibraryFilter libraryView;
    libraryView.setSourceModel(&library);
    qmlRegisterSingletonInstance("Gutter", 1, 0, "Library", &library);
    qmlRegisterSingletonInstance("Gutter", 1, 0, "LibraryView", &libraryView);
    libraryView.setSortOrder(LibraryFilter::Sort(settings.value(QStringLiteral("Library/sort"), int(LibraryFilter::BySeries)).toInt()));
    libraryView.setState(LibraryFilter::State(settings.value(QStringLiteral("Library/show"), int(LibraryFilter::All)).toInt()));
    QObject::connect(&libraryView, &LibraryFilter::sortOrderChanged, &libraryView, [&libraryView, &settings] {
        settings.setValue(QStringLiteral("Library/sort"), int(libraryView.sortOrder()));
    });
    QObject::connect(&libraryView, &LibraryFilter::stateChanged, &libraryView, [&libraryView, &settings] {
        settings.setValue(QStringLiteral("Library/show"), int(libraryView.state()));
    });
    qmlRegisterUncreatableType<LibraryFilter>("Gutter", 1, 0, "LibraryFilter", QStringLiteral("Use LibraryView"));

    // How the grid arranges the books: series, every book, or folders.
    LibraryShelf shelf;
    shelf.setSourceModel(&libraryView);
    shelf.setView(LibraryShelf::View(settings.value(QStringLiteral("Library/view"), int(LibraryShelf::Series)).toInt()));
    QObject::connect(&shelf, &LibraryShelf::viewChanged, &shelf, [&shelf, &settings] {
        settings.setValue(QStringLiteral("Library/view"), int(shelf.view()));
    });
    qmlRegisterSingletonInstance("Gutter", 1, 0, "Shelf", &shelf);
    qmlRegisterUncreatableType<LibraryShelf>("Gutter", 1, 0, "LibraryShelf", QStringLiteral("Use Shelf"));
    // Show the cached library straight away and catch up with the disk.
    library.rescan();

    if (!parser.positionalArguments().isEmpty()) {
        comic.open(QUrl::fromUserInput(parser.positionalArguments().constFirst(), QDir::currentPath(), QUrl::AssumeLocalFile));
    }

    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (engine.rootObjects().isEmpty()) {
        return 1;
    }
    return app.exec();
}
