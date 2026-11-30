# SPDX-License-Identifier: GPL-3.0-or-later
include(ECMAddTests)

ecm_add_tests(
    comicbooktest.cpp
    formatstest.cpp
    readingmodestest.cpp
    librarytest.cpp
    shelftest.cpp
    panelstest.cpp
    LINK_LIBRARIES gutter_core Qt6::Test
)

# formatstest and librarytest draw PDFs with QPainter, which needs a GUI application; run it
# without a display.
set_tests_properties(formatstest librarytest shelftest panelstest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# A tool for checking panel detection on real pages: draws the panels it
# finds on each image. See tools/paneldebug.cpp.
add_executable(paneldebug ${CMAKE_SOURCE_DIR}/tools/paneldebug.cpp)
target_link_libraries(paneldebug PRIVATE gutter_core)
