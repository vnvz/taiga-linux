/**
 * Taiga
 * Copyright (C) 2010-2026, Eren Okka
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#pragma once

#include <anisthesia.hpp>
#include <string>
#include <vector>

#include "track/media.hpp"

// Platform-specific media player detection. Each platform provides its own
// implementation in media_platform_<platform>.cpp.

namespace track::media::platform {

// Returns false if detection is not available on this platform.
bool isSupported();

// Returns false if no enabled player is running.
bool getPlayerWindows(const std::vector<anisthesia::Player>& players,
                      std::vector<PlayerWindow>& windows);

// Returns true if the player identified by `id` has focus, or if there is no
// way to tell.
bool isPlayerFocused(const std::string& id);

}  // namespace track::media::platform
