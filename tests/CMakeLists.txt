# SPDX-License-Identifier: GPL-3.0-or-later
include(ECMAddTests)

ecm_add_test(comicbooktest.cpp
    TEST_NAME comicbooktest
    LINK_LIBRARIES gutter_core Qt6::Test
)
