# SPDX-License-Identifier: GPL-3.0-or-later
include(ECMAddTests)

ecm_add_tests(
    comicbooktest.cpp
    formatstest.cpp
    readingmodestest.cpp
    librarytest.cpp
    panelstest.cpp
    LINK_LIBRARIES gutter_core Qt6::Test
)

# formatstest and librarytest draw PDFs with QPainter, which needs a GUI application; run it
# without a display.
set_tests_properties(formatstest librarytest panelstest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
