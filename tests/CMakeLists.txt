# SPDX-License-Identifier: GPL-3.0-or-later
include(ECMAddTests)

ecm_add_tests(
    comicbooktest.cpp
    formatstest.cpp
    readingmodestest.cpp
    LINK_LIBRARIES gutter_core Qt6::Test
)

# formatstest draws PDFs with QPainter, which needs a GUI application; run it
# without a display.
set_tests_properties(formatstest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
