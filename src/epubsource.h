// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "archivesource.h"

/**
 * Comic EPUBs: one image per page, in the order of the book's spine.
 *
 * Gutter is a comic reader, so text EPUBs (reflowable books with no page
 * images) and DRM-protected EPUBs are refused with a clear message.
 */
namespace EpubSource
{

std::shared_ptr<ArchiveSource> open(const QString &path, QString *error);

}
