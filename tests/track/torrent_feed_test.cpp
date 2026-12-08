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

#include "track/torrent_feed.hpp"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

#include "media/anime.hpp"
#include "media/anime_db.hpp"
#include "media/anime_list.hpp"
#include "sync/settings.hpp"
#include "taiga/network.hpp"
#include "track/settings.hpp"
#include "track/torrent_history.hpp"
#include "utils/data_folder.hpp"
#include "utils/fake_network.hpp"

using namespace Qt::Literals::StringLiterals;
using track::torrents::Feed;
using track::torrents::Torrent;

namespace {

QByteArray nyaaFeed() {
  QFile file{TAIGA_TEST_DATA_DIR "/rss/nyaa.xml"};
  if (!file.open(QIODevice::ReadOnly)) return {};
  return file.readAll();
}

}  // namespace

class TorrentFeedTest : public QObject {
  Q_OBJECT

private slots:
  void initTestCase() {
    QVERIFY(dataFolder_.isValid());
    taiga::setNetwork(&network_);
    sync::settings::setService("anilist");

    anime::db()->init();
    Anime anime;
    anime.id = 10;
    anime.episodeCount = 12;
    anime.titles.romaji = "Series";
    anime::db()->updateItem(anime);

    ListEntry entry;
    entry.animeId = 10;
    entry.watchedEpisodes = 3;
    entry.status = anime::list::Status::Watching;
    anime::db()->updateEntry(entry);

    // Never opens a real application
    const auto program = QStandardPaths::findExecutable(u"true"_s);
    if (program.isEmpty()) QSKIP("No harmless program to stand in for a BitTorrent client");
    track::settings::setTorrentApplication(program.toStdString());
    track::settings::setTorrentSource("https://nyaa.si/?page=rss");
  }

  void init() {
    network_.reset();
  }

  void check() {
    Feed feed{nullptr};
    QSignalSpy started{&feed, &Feed::checkStarted};
    QSignalSpy finished{&feed, &Feed::checkFinished};

    network_.respond(200, nyaaFeed());
    feed.check();

    QVERIFY(finished.wait());
    QCOMPARE(started.size(), 1);
    QCOMPARE(started.front().front().toString(), u"nyaa.si"_s);
    QCOMPARE(network_.requests().front().url, QUrl{u"https://nyaa.si/?page=rss"_s});

    QCOMPARE(feed.torrents().size(), 2);
    const auto& torrent = feed.torrents().front();
    QCOMPARE(torrent.episode.animeId(), 10);
    QCOMPARE(torrent.seeders, 7);
    QVERIFY(torrent.newEpisode);
    QVERIFY(!feed.torrents().back().newEpisode);
  }

  void checkErrors_data() {
    QTest::addColumn<int>("status");
    QTest::addColumn<QByteArray>("body");

    QTest::newRow("server error") << 503 << QByteArray{"Service Unavailable"};
    QTest::newRow("not a feed") << 200 << QByteArray{"<!DOCTYPE html><html></html>"};
  }

  void checkErrors() {
    QFETCH(const int, status);
    QFETCH(const QByteArray, body);

    Feed feed{nullptr};
    QSignalSpy failed{&feed, &Feed::checkFailed};

    network_.respond(status, body);
    feed.check();

    QVERIFY(failed.wait());
    QVERIFY(feed.torrents().empty());
  }

  void invalidSource() {
    track::settings::setTorrentSource("file:///etc/passwd");
    Feed feed{nullptr};
    const QSignalSpy failed{&feed, &Feed::checkFailed};

    feed.check();

    QCOMPARE(failed.size(), 1);
    QVERIFY(network_.requests().isEmpty());
    track::settings::setTorrentSource("https://nyaa.si/?page=rss");
  }

  void newerCheckReplacesOlder() {
    Feed feed{nullptr};
    QSignalSpy finished{&feed, &Feed::checkFinished};

    network_.respond(200, nyaaFeed());
    network_.respond(200, "<rss version=\"2.0\"><channel></channel></rss>");
    feed.checkUrl(QUrl{u"https://nyaa.si/?page=rss&q=first"_s});
    feed.checkUrl(QUrl{u"https://nyaa.si/?page=rss&q=second"_s});

    QVERIFY(finished.wait());
    QTRY_VERIFY(!network_.hasPendingReplies());
    QCOMPARE(finished.size(), 1);
  }

  void searchUrl() {
    track::settings::setTorrentSearchUrl("https://nyaa.si/?page=rss&q=%title%");
    QCOMPARE(Feed::searchUrl(u"  Series:  Title & More "_s).toString(QUrl::FullyEncoded),
             u"https://nyaa.si/?page=rss&q=Series%3A%20Title%20%26%20More"_s);
  }

  void downloadTorrentFile() {
    Feed feed{nullptr};
    QSignalSpy finished{&feed, &Feed::downloadFinished};
    QSignalSpy checked{&feed, &Feed::checkFinished};

    network_.respond(200, nyaaFeed());
    feed.check();
    QVERIFY(checked.wait());

    const QByteArray data{"d8:announce3:url4:infod4:name1:aee"};
    network_.respond(
        {.status = 200, .body = data, .headers = {{"Content-Type", "application/x-bittorrent"}}});
    const auto torrent = feed.torrents().front();
    feed.download(torrent);

    QVERIFY(finished.wait());
    QCOMPARE(network_.requests().last().url, QUrl{u"https://nyaa.si/download/4.torrent"_s});

    QFile file{dataFolder_.path() + u"/torrents/[Group] Series - 04 [1080p].mkv.torrent"_s};
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), data);

    QVERIFY(track::torrents::history::contains(torrent.title));
    QVERIFY(feed.torrents().front().downloaded);
    QVERIFY(!feed.torrents().front().newEpisode);
  }

  void downloadInvalidFile() {
    Feed feed{nullptr};
    QSignalSpy failed{&feed, &Feed::downloadFailed};

    Torrent torrent;
    torrent.title = "[Group] Series - 06 [1080p].mkv";
    torrent.link = "https://nyaa.si/download/6.torrent";

    network_.respond(200, "<!DOCTYPE html><html>Login</html>");
    feed.download(torrent);

    QVERIFY(failed.wait());
    QVERIFY(!track::torrents::history::contains(torrent.title));
  }

  void downloadMagnetLink() {
    Feed feed{nullptr};
    const QSignalSpy finished{&feed, &Feed::downloadFinished};

    Torrent torrent;
    torrent.title = "[Group] Series - 07 [1080p].mkv";
    torrent.link = "magnet:?xt=urn:btih:ABC";

    feed.download(torrent);

    QCOMPARE(finished.size(), 1);
    QVERIFY(network_.requests().isEmpty());
    QVERIFY(track::torrents::history::contains(torrent.title));
  }

  void historyIsKept() {
    track::torrents::history::add("[Group] Series - 08 [1080p].mkv");
    QFile file{dataFolder_.path() + u"/torrent_history.json"_s};
    QVERIFY(file.open(QIODevice::ReadOnly));
    QVERIFY(file.readAll().contains("Series - 08"));
  }

  void isTorrentFile_data() {
    QTest::addColumn<QByteArray>("data");
    QTest::addColumn<bool>("valid");

    QTest::newRow("torrent") << QByteArray{"d8:announce3:url4:infod4:name1:aee"} << true;
    QTest::newRow("html") << QByteArray{"<!DOCTYPE html>"} << false;
    QTest::newRow("empty") << QByteArray{} << false;
    QTest::newRow("dictionary without info") << QByteArray{"d3:fooi1ee"} << false;
  }

  void isTorrentFile() {
    QFETCH(const QByteArray, data);
    QFETCH(const bool, valid);
    QCOMPARE(track::torrents::isTorrentFile(data), valid);
  }

private:
  test::DataFolder dataFolder_;
  test::FakeNetwork network_;
};

QTEST_GUILESS_MAIN(TorrentFeedTest)
#include "torrent_feed_test.moc"
