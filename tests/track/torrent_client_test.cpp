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

#include "track/torrent_client.hpp"

#include <QDir>
#include <QTest>
#include <string>

#include "media/anime.hpp"
#include "media/anime_db.hpp"
#include "media/anime_settings.hpp"
#include "track/settings.hpp"
#include "track/torrent.hpp"
#include "utils/data_folder.hpp"

using namespace Qt::Literals::StringLiterals;
using track::torrents::Torrent;

class TorrentClientTest : public QObject {
  Q_OBJECT

private slots:
  void initTestCase() {
    QVERIFY(dataFolder_.isValid());
    anime::db()->init();
    anime::db()->updateItems({makeAnime(10, "Series: Title?"), makeAnime(20, "Other")});
  }

  void init() {
    track::settings::setTorrentUseAnimeFolder(true);
    track::settings::setTorrentDownloadFolder({});
    track::settings::setTorrentCreateSubfolder(false);
  }

  void clientCommand_data() {
    QTest::addColumn<QString>("application");
    QTest::addColumn<QString>("folder");
    QTest::addColumn<QStringList>("arguments");

    const auto file = u"/data/a b.torrent"_s;
    const auto folder = u"/anime/A B"_s;

    QTest::newRow("qBittorrent") << "/usr/bin/qbittorrent" << folder
                                 << QStringList{"--save-path=/anime/A B", "--skip-dialog=true",
                                                file};
    QTest::newRow("qBittorrent without folder") << "qbittorrent" << "" << QStringList{file};
    QTest::newRow("aria2") << "/usr/bin/aria2c" << folder << QStringList{"--dir=/anime/A B", file};
    QTest::newRow("Deluge console")
        << "deluge-console" << folder << QStringList{"add -p \"/anime/A B\" \"/data/a b.torrent\""};
    QTest::newRow("Deluge console without folder")
        << "deluge-console" << "" << QStringList{"add \"/data/a b.torrent\""};
    QTest::newRow("Transmission remote")
        << "transmission-remote" << folder << QStringList{"-a", file, "-w", "/anime/A B"};
    QTest::newRow("Transmission remote without folder")
        << "transmission-remote" << "" << QStringList{"-a", file};
    QTest::newRow("unknown client") << "/usr/bin/ktorrent" << folder << QStringList{file};
  }

  void clientCommand() {
    QFETCH(const QString, application);
    QFETCH(const QString, folder);
    QFETCH(const QStringList, arguments);

    const auto command =
        track::torrents::clientCommand(application, u"/data/a b.torrent"_s, folder);
    QCOMPARE(command.program, application);
    QCOMPARE(command.arguments, arguments);
  }

  void toValidFileName_data() {
    QTest::addColumn<QString>("name");
    QTest::addColumn<QString>("valid");

    QTest::newRow("valid") << "[Group] Title - 01 [1080p]" << "[Group] Title - 01 [1080p]";
    QTest::newRow("separators") << "A/B\\C" << "A_B_C";
    QTest::newRow("reserved") << "A: B? \"C\" <D>|*" << "A_ B_ _C_ _D___";
    QTest::newRow("control") << "A\tB" << "A_B";
    QTest::newRow("trailing period and space") << " Title. " << "Title";
  }

  void toValidFileName() {
    QFETCH(const QString, name);
    QFETCH(const QString, valid);
    QCOMPARE(track::torrents::toValidFileName(name), valid);
  }

  void toValidFileNameLength() {
    const auto name = track::torrents::toValidFileName(QString{300, u'あ'});
    QVERIFY(name.toUtf8().size() <= 200);
    QVERIFY(!name.isEmpty());
  }

  void animeFolder() {
    const auto folder = makeFolder(u"anime10"_s);
    anime::db()->updateSettings(makeSettings(10, folder));
    track::settings::setTorrentDownloadFolder(makeFolder(u"downloads"_s).toStdString());

    QCOMPARE(track::torrents::downloadFolder(makeTorrent(10)), folder);

    track::settings::setTorrentUseAnimeFolder(false);
    QCOMPARE(track::torrents::downloadFolder(makeTorrent(10)), makeFolder(u"downloads"_s));
  }

  void missingAnimeFolder() {
    anime::db()->updateSettings(makeSettings(10, dataFolder_.path() + u"/missing"_s));
    QCOMPARE(track::torrents::downloadFolder(makeTorrent(10)), QString{});
  }

  void subfolder() {
    const auto downloads = makeFolder(u"subfolders"_s);
    track::settings::setTorrentDownloadFolder(downloads.toStdString());
    track::settings::setTorrentCreateSubfolder(true);

    const auto expected = downloads + u"/Other"_s;
    QCOMPARE(track::torrents::downloadFolder(makeTorrent(20)), expected);
    QVERIFY(QDir{expected}.exists());

    // Becomes the anime folder
    const auto* settings = anime::db()->settings(20);
    QVERIFY(settings);
    QCOMPARE(settings->folder, expected.toStdString());
  }

  void subfolderOfUnknownAnime() {
    const auto downloads = makeFolder(u"unknown"_s);
    track::settings::setTorrentDownloadFolder(downloads.toStdString());
    track::settings::setTorrentCreateSubfolder(true);

    Torrent torrent;
    torrent.episode.addElement(anitomy::ElementKind::Title, "New: Show");
    QCOMPARE(track::torrents::downloadFolder(torrent), downloads + u"/New_ Show"_s);
  }

private:
  QString makeFolder(const QString& name) const {
    const auto path = dataFolder_.path() + u'/' + name;
    QDir{}.mkpath(path);
    return path;
  }

  static Anime makeAnime(const int id, const std::string& title) {
    Anime anime;
    anime.id = id;
    anime.titles.romaji = title;
    return anime;
  }

  static anime::Settings makeSettings(const int id, const QString& folder) {
    anime::Settings settings;
    settings.id = id;
    settings.folder = folder.toStdString();
    return settings;
  }

  static Torrent makeTorrent(const int id) {
    Torrent torrent;
    torrent.episode.setAnimeId(id);
    return torrent;
  }

  test::DataFolder dataFolder_;
};

QTEST_GUILESS_MAIN(TorrentClientTest)
#include "torrent_client_test.moc"
