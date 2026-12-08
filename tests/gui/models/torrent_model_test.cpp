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

#include "gui/models/torrent_model.hpp"

#include <QAbstractItemModelTester>
#include <QFile>
#include <QFont>
#include <QLocale>
#include <QSignalSpy>
#include <QTest>
#include <memory>

#include "media/anime.hpp"
#include "media/anime_db.hpp"
#include "media/anime_list.hpp"
#include "sync/settings.hpp"
#include "taiga/network.hpp"
#include "track/settings.hpp"
#include "track/torrent_feed.hpp"
#include "utils/data_folder.hpp"
#include "utils/fake_network.hpp"

using namespace Qt::Literals::StringLiterals;
using gui::TorrentDataRole;
using gui::TorrentModel;
using gui::TorrentProxyModel;

class TorrentModelTest : public QObject {
  Q_OBJECT

private slots:
  void initTestCase() {
    QVERIFY(dataFolder_.isValid());
    // Sizes are formatted with the user's locale
    QLocale::setDefault(QLocale{QLocale::English, QLocale::UnitedStates});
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

    QFile file{TAIGA_TEST_DATA_DIR "/rss/nyaa.xml"};
    QVERIFY(file.open(QIODevice::ReadOnly));
    network_.respond(200, file.readAll());

    QSignalSpy finished{track::torrents::feed(), &track::torrents::Feed::checkFinished};
    track::torrents::feed()->checkUrl(QUrl{u"https://nyaa.si/?page=rss"_s});
    QVERIFY(finished.wait());
  }

  void init() {
    model_ = std::make_unique<TorrentModel>(nullptr);
    tester_ = std::make_unique<QAbstractItemModelTester>(model_.get());
  }

  void cleanup() {
    tester_.reset();
    model_.reset();
  }

  void display() {
    QCOMPARE(model_->rowCount(), 2);

    QCOMPARE(model_->index(0, TorrentModel::ColumnTitle).data(), u"Series"_s);
    QCOMPARE(model_->index(0, TorrentModel::ColumnEpisode).data(), u"4"_s);
    QCOMPARE(model_->index(0, TorrentModel::ColumnGroup).data(), u"Group"_s);
    QCOMPARE(model_->index(0, TorrentModel::ColumnResolution).data(), u"1080p"_s);
    QCOMPARE(model_->index(0, TorrentModel::ColumnSize).data(), u"387.5 MB"_s);
    QCOMPARE(model_->index(0, TorrentModel::ColumnSeeders).data(), u"7"_s);
    QCOMPARE(model_->index(0, TorrentModel::ColumnTitle).data(Qt::ToolTipRole),
             u"[Group] Series - 04 [1080p].mkv"_s);

    // Unknown values
    QCOMPARE(model_->index(1, TorrentModel::ColumnSize).data(), u"-"_s);
    QCOMPARE(model_->index(1, TorrentModel::ColumnSeeders).data(), u"-"_s);
  }

  void newEpisodesAreBold() {
    QVERIFY(model_->index(0, TorrentModel::ColumnTitle).data(Qt::FontRole).value<QFont>().bold());
    QVERIFY(!model_->index(1, TorrentModel::ColumnTitle).data(Qt::FontRole).isValid());
  }

  void sortByNumbers() {
    const auto sortRole = static_cast<int>(TorrentDataRole::Sort);
    QCOMPARE(model_->index(0, TorrentModel::ColumnEpisode).data(sortRole).toInt(), 4);
    QCOMPARE(model_->index(1, TorrentModel::ColumnEpisode).data(sortRole).toInt(), 3);
    QCOMPARE(model_->index(0, TorrentModel::ColumnSize).data(sortRole).toULongLong(),
             qulonglong{406323200});

    TorrentProxyModel proxy{nullptr};
    proxy.setSourceModel(model_.get());
    proxy.sort(TorrentModel::ColumnEpisode, Qt::AscendingOrder);
    QCOMPARE(proxy.index(0, TorrentModel::ColumnEpisode).data(), u"3"_s);
  }

  void filterNewEpisodes() {
    TorrentProxyModel proxy{nullptr};
    proxy.setSourceModel(model_.get());
    const QAbstractItemModelTester tester{&proxy};

    QCOMPARE(proxy.rowCount(), 2);
    proxy.setNewEpisodesOnly(true);
    QCOMPARE(proxy.rowCount(), 1);
    QCOMPARE(proxy.index(0, TorrentModel::ColumnEpisode).data(), u"4"_s);
    proxy.setNewEpisodesOnly(false);
    QCOMPARE(proxy.rowCount(), 2);
  }

private:
  test::DataFolder dataFolder_;
  test::FakeNetwork network_;
  std::unique_ptr<TorrentModel> model_;
  std::unique_ptr<QAbstractItemModelTester> tester_;
};

QTEST_MAIN(TorrentModelTest)
#include "torrent_model_test.moc"
