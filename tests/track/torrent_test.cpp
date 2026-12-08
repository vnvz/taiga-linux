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

#include "track/torrent.hpp"

#include <QTest>
#include <optional>
#include <string>
#include <vector>

#include "media/anime.hpp"
#include "media/anime_db.hpp"
#include "media/anime_list.hpp"
#include "sync/settings.hpp"
#include "track/settings.hpp"
#include "track/torrent_history.hpp"
#include "utils/data_folder.hpp"

using namespace Qt::Literals::StringLiterals;
using anime::list::Status;
using track::torrents::Source;
using track::torrents::Torrent;

class TorrentTest : public QObject {
  Q_OBJECT

private slots:
  void initTestCase() {
    QVERIFY(dataFolder_.isValid());
    sync::settings::setService("anilist");

    anime::db()->init();
    anime::db()->updateItems({
        makeAnime(10, 12, "Series"),
        makeAnime(20, 1, "Movie"),
        makeAnime(30, 12, "Completed Show"),
        makeAnime(40, 12, "Planned"),
    });
    anime::db()->updateEntries({
        makeEntry(10, 3, Status::Watching),
        makeEntry(20, 0, Status::Watching),
        makeEntry(30, 12, Status::Completed),
        makeEntry(40, 0, Status::PlanToWatch),
    });
  }

  void init() {
    track::settings::setTorrentResolution({});
    track::settings::setTorrentUseMagnet(false);
  }

  void sourceFromHost_data() {
    QTest::addColumn<QString>("host");
    QTest::addColumn<Source>("source");

    QTest::newRow("nyaa") << "nyaa.si" << Source::NyaaSi;
    QTest::newRow("case") << "NYAA.SI" << Source::NyaaSi;
    QTest::newRow("subdomain") << "feed.animetosho.org" << Source::AnimeTosho;
    QTest::newRow("subsplease") << "subsplease.org" << Source::SubsPlease;
    QTest::newRow("tokyotosho") << "www.tokyotosho.info" << Source::TokyoToshokan;
    QTest::newRow("unknown") << "example.com" << Source::Unknown;
  }

  void sourceFromHost() {
    QFETCH(const QString, host);
    QFETCH(const Source, source);
    QCOMPARE(track::torrents::sourceFromHost(host.toStdString()), source);
  }

  void parseSize_data() {
    QTest::addColumn<QString>("text");
    QTest::addColumn<qint64>("size");

    QTest::newRow("bytes") << "512 B" << qint64{512};
    QTest::newRow("binary") << "387.5 MiB" << qint64{406323200};
    QTest::newRow("decimal unit, no space") << "654.08MB" << qint64{685852590};
    QTest::newRow("gigabytes") << "1.5 GiB" << qint64{1610612736};
    QTest::newRow("lowercase") << "2 kb" << qint64{2048};
    QTest::newRow("leading space") << " 1 KiB" << qint64{1024};
    QTest::newRow("no unit") << "123" << qint64{-1};
    QTest::newRow("unknown unit") << "1 PB" << qint64{-1};
    QTest::newRow("no number") << "MiB" << qint64{-1};
    QTest::newRow("empty") << "" << qint64{-1};
  }

  void parseSize() {
    QFETCH(const QString, text);
    QFETCH(const qint64, size);

    const auto parsed = track::torrents::parseSize(text.toStdString());
    if (size < 0) {
      QVERIFY(!parsed);
    } else {
      QCOMPARE(parsed, static_cast<std::uint64_t>(size));
    }
  }

  void normalizeResolution_data() {
    QTest::addColumn<QString>("resolution");
    QTest::addColumn<QString>("normalized");

    QTest::newRow("progressive") << "1080p" << "1080p";
    QTest::newRow("uppercase") << "720P" << "720p";
    QTest::newRow("dimensions") << "1920x1080" << "1080p";
    QTest::newRow("4K") << "4K" << "2160p";
    QTest::newRow("number") << "480" << "480p";
    QTest::newRow("empty") << "" << "";
    QTest::newRow("invalid") << "HD" << "";
  }

  void normalizeResolution() {
    QFETCH(const QString, resolution);
    QFETCH(const QString, normalized);
    QCOMPARE(track::torrents::normalizeResolution(resolution.toStdString()),
             normalized.toStdString());
  }

  void fromItemNyaa() {
    rss::Item item;
    item.title = "[Group] Series - 04 [1080p].mkv";
    item.link = "https://nyaa.si/download/1.torrent";
    item.guid.value = "https://nyaa.si/view/1";
    item.namespaceElements = {
        {"nyaa:size", "387.5 MiB"},
        {"nyaa:seeders", "7"},
        {"nyaa:leechers", "1"},
        {"nyaa:downloads", "26"},
    };

    const auto torrent = track::torrents::fromItem(item, Source::NyaaSi);
    QCOMPARE(torrent.title, item.title);
    QCOMPARE(torrent.link, "https://nyaa.si/download/1.torrent");
    QCOMPARE(torrent.infoLink, "https://nyaa.si/view/1");
    QCOMPARE(torrent.size, std::uint64_t{406323200});
    QCOMPARE(torrent.seeders, 7);
    QCOMPARE(torrent.leechers, 1);
    QCOMPARE(torrent.downloads, 26);
    QVERIFY(torrent.magnetLink.empty());
  }

  void fromItemTokyoToshokan() {
    rss::Item item;
    item.title = "[Group] Series - 04 [1080p].mkv";
    item.link = "https://nyaa.si/download/1.torrent";
    item.guid.value = "https://www.tokyotosho.info/details.php?id=1";
    item.description =
        "<a href=\"https://nyaa.si/download/1.torrent\">Torrent Link</a><br />"
        "<a href=\"magnet:?xt=urn:btih:ABC&tr=udp://tracker:80/announce\">Magnet Link</a><br />"
        "Size: 654.08MB<br />Comment: Text";

    const auto torrent = track::torrents::fromItem(item, Source::TokyoToshokan);
    QCOMPARE(torrent.link, "https://nyaa.si/download/1.torrent");
    QCOMPARE(torrent.magnetLink, "magnet:?xt=urn:btih:ABC&tr=udp://tracker:80/announce");
    QCOMPARE(torrent.infoLink, "https://www.tokyotosho.info/details.php?id=1");
    QCOMPARE(torrent.size, std::uint64_t{685852590});
  }

  void fromItemSubsPlease() {
    rss::Item item;
    item.title = "[SubsPlease] Series - 04 (1080p) [ABCDEF01].mkv";
    item.link = "magnet:?xt=urn:btih:ABC";
    item.namespaceElements = {{"subsplease:size", "946.84 MiB"}};

    const auto torrent = track::torrents::fromItem(item, Source::SubsPlease);
    QCOMPARE(torrent.link, "magnet:?xt=urn:btih:ABC");
    QCOMPARE(torrent.magnetLink, "magnet:?xt=urn:btih:ABC");
    QVERIFY(torrent.size.has_value());
  }

  void fromItemAnimeTosho() {
    rss::Item item;
    item.title = "[Group] Series - 04.mkv";
    item.link = "https://animetosho.org/view/1";
    item.guid.value = "https://animetosho.org/view/1";
    item.enclosure.url = "https://animetosho.org/storage/torrent/1.torrent";
    item.description = "<strong>Total Size</strong>: 1.5 GiB<br/>";

    const auto torrent = track::torrents::fromItem(item, Source::AnimeTosho);
    QCOMPARE(torrent.link, "https://animetosho.org/storage/torrent/1.torrent");
    QCOMPARE(torrent.infoLink, "https://animetosho.org/view/1");
    QCOMPARE(torrent.size, std::uint64_t{1610612736});
  }

  void fromItemUnknownWithEnclosure() {
    rss::Item item;
    item.title = "Series - 04";
    item.enclosure.url = "magnet:?xt=urn:btih:ABC";

    const auto torrent = track::torrents::fromItem(item, Source::Unknown);
    QCOMPARE(torrent.link, "magnet:?xt=urn:btih:ABC");
    QCOMPARE(torrent.magnetLink, "magnet:?xt=urn:btih:ABC");
  }

  void examine_data() {
    QTest::addColumn<QString>("title");
    QTest::addColumn<int>("id");
    QTest::addColumn<bool>("newEpisode");
    QTest::addColumn<bool>("batch");

    QTest::newRow("next episode") << "[Group] Series - 04 [1080p].mkv" << 10 << true << false;
    QTest::newRow("watched episode") << "[Group] Series - 03 [1080p].mkv" << 10 << false << false;
    QTest::newRow("batch with new episodes")
        << "[Group] Series (01-12) [1080p] [Batch]" << 10 << true << true;
    QTest::newRow("movie without number") << "[Group] Movie [1080p].mkv" << 20 << true << false;
    QTest::newRow("completed anime") << "[Group] Completed Show - 05.mkv" << 30 << false << false;
    QTest::newRow("planned anime") << "[Group] Planned - 01.mkv" << 40 << false << false;
    QTest::newRow("unknown anime") << "[Group] Unknown Show - 01.mkv" << 0 << false << false;
  }

  void examine() {
    QFETCH(const QString, title);
    QFETCH(const int, id);
    QFETCH(const bool, newEpisode);
    QFETCH(const bool, batch);

    std::vector<Torrent> torrents{makeTorrent(title)};
    track::torrents::examine(torrents);

    QCOMPARE(torrents.front().episode.animeId(), id);
    QCOMPARE(torrents.front().newEpisode, newEpisode);
    QCOMPARE(torrents.front().batch, batch);
  }

  void examineResolution_data() {
    QTest::addColumn<QString>("title");
    QTest::addColumn<bool>("newEpisode");

    QTest::newRow("preferred") << "[Group] Series - 04 [1080p].mkv" << true;
    QTest::newRow("dimensions") << "[Group] Series - 04 [1920x1080].mkv" << true;
    QTest::newRow("other") << "[Group] Series - 04 [720p].mkv" << false;
    QTest::newRow("unknown resolution") << "[Group] Series - 04.mkv" << true;
  }

  void examineResolution() {
    QFETCH(const QString, title);
    QFETCH(const bool, newEpisode);

    track::settings::setTorrentResolution("1920x1080");

    std::vector<Torrent> torrents{makeTorrent(title)};
    track::torrents::examine(torrents);

    QCOMPARE(torrents.front().newEpisode, newEpisode);
  }

  void examineDownloaded() {
    const auto title = u"[Group] Series - 05 [1080p].mkv"_s;
    track::torrents::history::add(title.toStdString());

    std::vector<Torrent> torrents{makeTorrent(title)};
    track::torrents::examine(torrents);

    QVERIFY(torrents.front().downloaded);
    QVERIFY(!torrents.front().newEpisode);
  }

  void selectNewEpisodes() {
    std::vector<Torrent> torrents{
        makeTorrent(u"[A] Series - 04 [1080p].mkv"_s, 5),
        makeTorrent(u"[B] Series - 04 [1080p].mkv"_s, 50),
        makeTorrent(u"[C] Series - 04 [1080p].mkv"_s, 10),
        makeTorrent(u"[A] Series - 05 [1080p].mkv"_s),
        makeTorrent(u"[A] Series - 03 [1080p].mkv"_s, 100),
        makeTorrent(u"[A] Series (01-12) [1080p] [Batch]"_s, 100),
        makeTorrent(u"[A] Movie [1080p].mkv"_s),
    };
    track::torrents::examine(torrents);

    const auto selected = track::torrents::selectNewEpisodes(torrents);

    QCOMPARE(selected.size(), 3);
    QCOMPARE(selected.at(0).title, "[B] Series - 04 [1080p].mkv");
    QCOMPARE(selected.at(1).title, "[A] Series - 05 [1080p].mkv");
    QCOMPARE(selected.at(2).title, "[A] Movie [1080p].mkv");
  }

  void downloadLink() {
    Torrent torrent;
    torrent.link = "https://nyaa.si/download/1.torrent";
    torrent.magnetLink = "magnet:?xt=urn:btih:ABC";

    QCOMPARE(track::torrents::downloadLink(torrent), torrent.link);
    track::settings::setTorrentUseMagnet(true);
    QCOMPARE(track::torrents::downloadLink(torrent), torrent.magnetLink);

    torrent.magnetLink.clear();
    QCOMPARE(track::torrents::downloadLink(torrent), torrent.link);
  }

private:
  static Anime makeAnime(const int id, const int episodeCount, const std::string& title) {
    Anime anime;
    anime.id = id;
    anime.episodeCount = episodeCount;
    anime.titles.romaji = title;
    return anime;
  }

  static ListEntry makeEntry(const int id, const int watchedEpisodes, const Status status) {
    ListEntry entry;
    entry.animeId = id;
    entry.watchedEpisodes = watchedEpisodes;
    entry.status = status;
    return entry;
  }

  static Torrent makeTorrent(const QString& title, const std::optional<int> seeders = {}) {
    Torrent torrent;
    torrent.title = title.toStdString();
    torrent.seeders = seeders;
    return torrent;
  }

  test::DataFolder dataFolder_;
};

QTEST_GUILESS_MAIN(TorrentTest)
#include "torrent_test.moc"
