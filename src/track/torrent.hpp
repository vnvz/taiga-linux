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

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/rss.hpp"
#include "track/episode.hpp"

namespace track::torrents {

// Sites whose feeds carry more than the RSS standard (e.g. file size, seeders)
enum class Source {
  Unknown,
  AnimeTosho,
  NyaaSi,
  SubsPlease,
  TokyoToshokan,
};

struct Torrent {
  std::string title;
  std::string link;        // .torrent file, or a magnet link for some sources
  std::string magnetLink;  // Alternative to `link`, if the source has one
  std::string infoLink;    // Page with details about the torrent
  std::string pubDate;     // RFC 822

  std::optional<std::uint64_t> size;  // in bytes
  std::optional<int> seeders;
  std::optional<int> leechers;
  std::optional<int> downloads;

  Episode episode;  // Its anime ID is set if recognized
  bool batch = false;
  bool downloaded = false;
  bool newEpisode = false;  // An episode that we want, of an anime that's being watched
};

Source sourceFromHost(std::string_view host);

// e.g. "387.5 MiB", "654.08MB"
std::optional<std::uint64_t> parseSize(std::string_view text);

// Uses the height, so that "1920x1080" and "1080p" are the same (e.g. "1080p")
std::string normalizeResolution(std::string_view resolution);

bool isMagnetLink(std::string_view link);

Torrent fromItem(const rss::Item& item, Source source);
std::vector<Torrent> fromFeed(const rss::Feed& feed, Source source);

// Recognizes the anime and the episode of each torrent, and marks the new episodes
void examine(std::vector<Torrent>& torrents);

// One torrent for each new episode: the one with the most seeders, or the first one in the feed.
// Batches are left out, since they would download episodes that other torrents have too.
std::vector<Torrent> selectNewEpisodes(const std::vector<Torrent>& torrents);

// What to hand over to the BitTorrent client: the magnet link if preferred and available
std::string downloadLink(const Torrent& torrent);

}  // namespace track::torrents
