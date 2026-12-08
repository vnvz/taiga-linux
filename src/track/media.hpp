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

#include <QObject>
#include <QTimer>
#include <anisthesia.hpp>
#include <chrono>
#include <optional>
#include <string>
#include <vector>

#include "track/episode.hpp"

namespace track::media {

struct PlayerWindow {
  anisthesia::Player player;
  // Opaque identifier used to keep following the same player between polls
  // (a window handle on Windows, an MPRIS bus name on Linux)
  std::string id;
  anisthesia::Media media;
};

struct DetectedMedia {
  PlayerWindow window;
  Episode episode;
  std::optional<std::string> file;
};

// Returns the media of the first player whose media resolves to an episode,
// checking players in this order:
// 1. ones that are playing (e.g. not a browser tab paused hours ago),
// 2. the previous one (`previousId`), to avoid switching back and forth,
// 3. ones with a local file, which is a stronger signal than a page title,
// 4. the rest, in the order that the platform reported them.
std::optional<DetectedMedia> detectMedia(std::vector<PlayerWindow> windows,
                                         const std::string& previousId);

class Detection final : public QObject {
  Q_OBJECT
  Q_DISABLE_COPY_MOVE(Detection)

public:
  using media_t = anisthesia::Media;
  using player_t = anisthesia::Player;

  Detection(QObject* parent);

  const std::optional<Episode> getCurrentEpisode() const;
  const std::optional<std::string> getCurrentFile() const;
  const std::optional<media_t> getCurrentMedia() const;
  const std::optional<player_t> getCurrentPlayer() const;

  bool init();

  bool isEnabled() const;

  bool isMediaIdentified() const;
  bool isPlayerFocused() const;
  void setCurrentEpisodeAnimeId(int animeId);

signals:
  void currentEpisodeChanged(std::optional<track::Episode> media);

private:
  void setPollingEnabled(bool enabled);
  void poll();
  void reset();

  bool hasEpisodeChanged(const Episode& episode) const;

  std::optional<Episode> currentEpisode_;
  std::optional<media_t> currentMedia_;
  std::optional<std::string> currentFile_;
  std::optional<player_t> currentPlayer_;
  std::string currentPlayerId_;
  std::vector<player_t> players_;

  QTimer* pollTimer_;
};

Detection* detection();

}  // namespace track::media
