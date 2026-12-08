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

#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

#include "media_platform.hpp"

namespace track::media::platform {

namespace {

std::string toId(HWND handle) {
  if (!handle) return {};
  return std::to_string(reinterpret_cast<std::uintptr_t>(handle));
}

PlayerWindow toPlayerWindow(const anisthesia::win::Result& result) {
  PlayerWindow window{
      .player = result.player,
      .id = toId(result.window.handle),
  };

  for (const auto& item : result.media) {
    window.media.information.append_range(item.information);
  }

  return window;
}

}  // namespace

bool isSupported() {
  return true;
}

bool getPlayerWindows(const std::vector<anisthesia::Player>& players,
                      std::vector<PlayerWindow>& windows) {
  static const auto mediaProc = [](const anisthesia::MediaInfo&) {
    return true;  // Accept all media
  };

  std::vector<anisthesia::win::Result> results;
  if (!anisthesia::win::GetResults(players, mediaProc, results)) {
    return false;
  }

  for (const auto& result : results) {
    windows.push_back(toPlayerWindow(result));
  }

  return !windows.empty();
}

bool isPlayerFocused(const std::string& id) {
  return !id.empty() && id == toId(GetForegroundWindow());
}

}  // namespace track::media::platform
