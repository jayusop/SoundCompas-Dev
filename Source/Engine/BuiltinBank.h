// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
#pragma once

#include "SoundBank.h"

namespace sc
{
/** A small GM bank synthesised at start-up (band-limited multi-zone wavetables + a synthesised drum kit),
    so the module is never silent before a SoundFont is loaded. Original sounds; no sample data shipped. */
std::shared_ptr<SoundBank> makeBuiltinBank();
} // namespace sc
