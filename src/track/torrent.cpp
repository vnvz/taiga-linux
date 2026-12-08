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

#include "torrent.hpp"

#include <QString>
#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <utility>

#include "media/anime.hpp"
#include "media/anime_db.hpp"
#include "media/anime_list.hpp"
#include "track/recognition.hpp"
#include "track/settings.hpp"
#include "track/torrent_history.hpp"

namespace track::torrents {

namespace {

// The text between `begin` and `end`, or the rest of the text if `end` is empty
std::string_view between(std::string_view text, std::string_view begin, std::string_view end) {
  const auto first = text.find(begin);
  if (first == std::string_view::npos) return {};
  text.remove_prefix(first + begin.size());
  if (end.empty()) return text;
  const auto last = text.find(end);
  if (last == std::string_view::npos) return {};
  return text.substr(0, last);
}

std::optional<int> toCount(const rss::Item& item, const std::string& element) {
  const auto it = item.namespaceElements.find(element);
  if (it == item.namespaceElements.end()) return std::nullopt;
  int value = 0;
  const auto& text = it->second;
  const auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (ec != std::errc{} || ptr != text.data() + text.size()) return std::nullopt;
  return value;
}

std::optional<std::uint64_t> sizeElement(const rss::Item& item, const std::string& element) {
  const auto it = item.namespaceElements.find(element);
  if (it == item.namespaceElements.end()) return std::nullopt;
  return parseSize(it->second);
}

std::string findMagnetLink(const rss::Item& item) {
  if (isMagnetLink(item.enclosure.url)) return item.enclosure.url;
  const auto link = between(item.description, R"(<a href="magnet:?)", R"(">)");
  if (link.empty()) return {};
  return "magnet:?" + std::string{link};
}

std::optional<std::pair<int, int>> episodeRange(const Torrent& torrent, const Anime& anime) {
  if (auto range = torrent.episode.episodeNumberRange()) return range;
  // Movies and other single-episode anime are usually released without a number
  if (anime.episodeCount == 1) return std::pair{1, 1};
  return std::nullopt;
}

bool isNewEpisode(const Torrent& torrent, const std::string& resolution) {
  if (torrent.downloaded) return false;

  const auto id = torrent.episode.animeId();
  if (id == anime::kUnknownId) return false;

  const auto* entry = anime::db()->entry(id);
  const auto* anime = anime::db()->item(id);
  if (!entry || !anime || entry->status != anime::list::Status::Watching) return false;

  const auto range = episodeRange(torrent, *anime);
  if (!range || range->second <= entry->watchedEpisodes) return false;

  if (!resolution.empty()) {
    const auto torrentResolution =
        normalizeResolution(torrent.episode.element(anitomy::ElementKind::VideoResolution));
    if (!torrentResolution.empty() && torrentResolution != resolution) return false;
  }

  return true;
}

}  // namespace

Source sourceFromHost(std::string_view host) {
  static constexpr std::array<std::pair<std::string_view, Source>, 4> sources{{
      {"animetosho", Source::AnimeTosho},
      {"nyaa.si", Source::NyaaSi},
      {"subsplease", Source::SubsPlease},
      {"tokyotosho", Source::TokyoToshokan},
  }};

  std::string lowerHost{host};
  std::ranges::transform(lowerHost, lowerHost.begin(),
                         [](unsigned char c) { return std::tolower(c); });

  for (const auto& [name, source] : sources) {
    if (lowerHost.contains(name)) return source;
  }
  return Source::Unknown;
}

std::optional<std::uint64_t> parseSize(std::string_view text) {
  while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) {
    text.remove_prefix(1);
  }

  double number = 0;
  const auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), number);
  if (ec != std::errc{} || number < 0) return std::nullopt;
  text.remove_prefix(ptr - text.data());

  std::string unit;
  for (const char c : text) {
    if (std::isalpha(static_cast<unsigned char>(c))) {
      unit += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    } else if (!unit.empty()) {
      break;
    }
  }
  if (unit.size() == 3 && unit[1] == 'I') unit.erase(1, 1);  // KiB -> KB

  // Sites use the decimal units for binary sizes too
  static constexpr std::array<std::pair<std::string_view, int>, 5> units{{
      {"B", 0},
      {"KB", 1},
      {"MB", 2},
      {"GB", 3},
      {"TB", 4},
  }};
  const auto it = std::ranges::find(units, unit, &std::pair<std::string_view, int>::first);
  if (it == units.end()) return std::nullopt;

  for (int i = 0; i < it->second; ++i) number *= 1024;
  return static_cast<std::uint64_t>(number);
}

std::string normalizeResolution(std::string_view resolution) {
  const QString text = QString::fromUtf8(resolution).trimmed().toLower();
  if (text == u"4k") return "2160p";

  // e.g. "1920x1080"
  const auto separator = text.indexOf(u'x');
  auto height = separator > -1 ? text.sliced(separator + 1) : text;
  if (height.endsWith(u'p')) height.chop(1);

  bool ok = false;
  const auto number = height.toInt(&ok);
  if (!ok || number <= 0) return {};
  return std::to_string(number) + "p";
}

bool isMagnetLink(std::string_view link) {
  return link.starts_with("magnet:");
}

Torrent fromItem(const rss::Item& item, const Source source) {
  Torrent torrent;
  torrent.title = item.title;
  torrent.link = !item.link.empty() ? item.link : item.enclosure.url;
  torrent.pubDate = item.pubDate;

  switch (source) {
    case Source::AnimeTosho:
      // The link is the info page, and the enclosure is the torrent
      if (torrent.link.contains("/view/") && !item.enclosure.url.empty()) {
        torrent.link = item.enclosure.url;
      }
      torrent.infoLink = item.guid.value;
      torrent.size = parseSize(between(item.description, "<strong>Total Size</strong>: ", "<"));
      torrent.magnetLink = findMagnetLink(item);
      break;

    case Source::NyaaSi:
      torrent.infoLink = item.guid.value;
      torrent.size = sizeElement(item, "nyaa:size");
      torrent.seeders = toCount(item, "nyaa:seeders");
      torrent.leechers = toCount(item, "nyaa:leechers");
      torrent.downloads = toCount(item, "nyaa:downloads");
      break;

    case Source::SubsPlease:
      torrent.size = sizeElement(item, "subsplease:size");
      break;

    case Source::TokyoToshokan:
      torrent.infoLink = item.guid.value;
      torrent.size = parseSize(between(item.description, "Size: ", "<"));
      torrent.magnetLink = findMagnetLink(item);
      break;

    case Source::Unknown:
      torrent.magnetLink = findMagnetLink(item);
      break;
  }

  if (torrent.magnetLink.empty() && isMagnetLink(torrent.link)) {
    torrent.magnetLink = torrent.link;
  }

  return torrent;
}

std::vector<Torrent> fromFeed(const rss::Feed& feed, const Source source) {
  std::vector<Torrent> torrents;
  torrents.reserve(feed.items.size());
  for (const auto& item : feed.items) {
    torrents.push_back(fromItem(item, source));
  }
  return torrents;
}

void examine(std::vector<Torrent>& torrents) {
  const auto resolution = normalizeResolution(settings::torrentResolution());

  for (auto& torrent : torrents) {
    torrent.episode = recognition::parse(torrent.title);
    torrent.episode.setAnimeId(recognition::identify(torrent.episode));

    const auto range = torrent.episode.episodeNumberRange();
    torrent.batch = (range && range->second > range->first) ||
                    QString::fromStdString(torrent.title).contains(u"batch", Qt::CaseInsensitive);

    torrent.downloaded = history::contains(torrent.title);
    torrent.newEpisode = isNewEpisode(torrent, resolution);
  }
}

std::vector<Torrent> selectNewEpisodes(const std::vector<Torrent>& torrents) {
  std::vector<Torrent> selected;

  for (const auto& torrent : torrents) {
    if (!torrent.newEpisode || torrent.batch) continue;

    const auto sameEpisode = [&torrent](const Torrent& other) {
      return other.episode.animeId() == torrent.episode.animeId() &&
             other.episode.episodeNumberRange() == torrent.episode.episodeNumberRange();
    };
    const auto it = std::ranges::find_if(selected, sameEpisode);

    if (it == selected.end()) {
      selected.push_back(torrent);
    } else if (torrent.seeders.value_or(0) > it->seeders.value_or(0)) {
      *it = torrent;
    }
  }

  return selected;
}

std::string downloadLink(const Torrent& torrent) {
  if (settings::torrentUseMagnet() && !torrent.magnetLink.empty()) return torrent.magnetLink;
  return torrent.link;
}

}  // namespace track::torrents
