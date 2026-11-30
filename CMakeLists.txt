# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.20)

project(gutter VERSION 0.1.0 LANGUAGES CXX)

set(QT_MIN_VERSION "6.6.0")
set(KF_MIN_VERSION "6.0.0")

find_package(ECM ${KF_MIN_VERSION} REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

include(KDEInstallDirs)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)
include(ECMQmlModule)
include(FeatureSummary)

find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 Widgets Concurrent Test)
find_package(KF6 ${KF_MIN_VERSION} REQUIRED COMPONENTS Kirigami I18n CoreAddons)
find_package(LibArchive 3.2 REQUIRED)
find_package(Poppler 22.02 REQUIRED COMPONENTS Qt6)

set_package_properties(LibArchive PROPERTIES
    DESCRIPTION "Reads CBZ (zip), CBR (rar), CB7 and CBT archives"
    TYPE REQUIRED)
set_package_properties(Poppler PROPERTIES
    DESCRIPTION "Renders PDF comics"
    TYPE REQUIRED)

add_subdirectory(src)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

install(FILES io.github.melspec975.Gutter.desktop DESTINATION ${KDE_INSTALL_APPDIR})
install(FILES io.github.melspec975.Gutter.metainfo.xml DESTINATION ${KDE_INSTALL_METAINFODIR})
install(FILES icons/io.github.melspec975.Gutter.svg DESTINATION ${KDE_INSTALL_ICONDIR}/hicolor/scalable/apps)

feature_summary(WHAT ALL INCLUDE_QUIET_PACKAGES FATAL_ON_MISSING_REQUIRED_PACKAGES)
