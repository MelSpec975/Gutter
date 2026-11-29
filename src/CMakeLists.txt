# SPDX-License-Identifier: GPL-3.0-or-later

# Core logic lives in a static library so the tests can link it.
add_library(gutter_core STATIC
    comicbook.cpp
    comicbook.h
    archivereader.cpp
    archivereader.h
    pageimageprovider.cpp
    pageimageprovider.h
)
target_include_directories(gutter_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(gutter_core PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Quick
    LibArchive::LibArchive
)

add_executable(gutter main.cpp)

qt_add_resources(gutter "qml"
    PREFIX "/"
    FILES
        qml/Main.qml
        qml/ReaderPage.qml
)

target_link_libraries(gutter PRIVATE
    gutter_core
    Qt6::Qml
    Qt6::QuickControls2
    Qt6::Widgets
    KF6::I18n
    KF6::CoreAddons
)

install(TARGETS gutter ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
