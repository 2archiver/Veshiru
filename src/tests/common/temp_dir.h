// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// Lichii's tests include this header for Tests::TempDir. Veshiru already has one class of that
// name (tests/temp_path.h); a second definition broke the Windows link (duplicate symbols).
#include "tests/temp_path.h"
