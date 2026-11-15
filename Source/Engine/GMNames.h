// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
#pragma once

namespace sc
{
/** General MIDI Level 1 program names (0..127). */
const char* gmProgramName (int program);
/** Standard GS drum set names by program number (nullptr when the number is not a standard set). */
const char* gsDrumSetName (int program);
/** GS tone map names for bank-select LSB (CC#32): 0 = default, 1 SC-55, 2 SC-88, 3 SC-88Pro, 4 SC-8850. */
const char* toneMapName (int lsb);
} // namespace sc
