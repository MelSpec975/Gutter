# SPDX-License-Identifier: GPL-3.0-or-later

# Core logic lives in a static library so the tests can link it.
add_library(gutter_core STATIC
    archivereader.cpp
    archivereader.h
    archivesource.cpp
    archivesource.h
    bookinfo.cpp
    bookinfo.h
    comicbook.cpp
    comicbook.h
    coverimageprovider.cpp
    coverimageprovider.h
    epubsource.cpp
    epubsource.h
    imagedecoder.cpp
    imagedecoder.h
    library.cpp
    library.h
    libraryfilter.cpp
    libraryfilter.h
    libraryshelf.cpp
    libraryshelf.h
    pageimageprovider.cpp
    pageimageprovider.h
    paneldetector.cpp
    paneldetector.h
    panels.cpp
    panels.h
    pagesource.cpp
    pagesource.h
    pdfsource.cpp
    pdfsource.h
    progressstore.cpp
    progressstore.h
)
target_include_directories(gutter_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(gutter_core PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Quick
    Qt6::Concurrent
    LibArchive::LibArchive
    Poppler::Qt6
)

add_executable(gutter main.cpp)
# The version shown by --version and the About page comes from project().
target_compile_definitions(gutter PRIVATE GUTTER_VERSION="${PROJECT_VERSION}")

qt_add_resources(gutter "qml"
    PREFIX "/"
    FILES
        qml/Main.qml
        qml/ReaderPage.qml
        qml/LibraryPage.qml
        qml/BookCard.qml
        qml/FoldersDialog.qml
        qml/PanelEditor.qml
)

# Bundle the app icon too, so the window has it even when Gutter runs from
# the build folder without being installed.
qt_add_resources(gutter "icons"
    PREFIX "/icons"
    BASE "${CMAKE_SOURCE_DIR}/icons"
    FILES
        ${CMAKE_SOURCE_DIR}/icons/io.github.melspec975.Gutter.svg
)

target_link_libraries(gutter PRIVATE
    gutter_core
    Qt6::Qml
    Qt6::QuickControls2
    Qt6::Widgets
    KF6::I18n
    KF6::CoreAddons
)

# KDE Frameworks 6.8 moved QML translation support into KF6::I18nQml and
# deprecated KLocalizedContext. Use the new API where it exists.
if(TARGET KF6::I18nQml)
    target_link_libraries(gutter PRIVATE KF6::I18nQml)
    target_compile_definitions(gutter PRIVATE GUTTER_HAVE_I18NQML)
endif()

install(TARGETS gutter ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
