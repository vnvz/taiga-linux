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

#include "track/media.hpp"

#include <QTest>
#include <string>
#include <utility>

#include "track/episode.hpp"

using anisthesia::MediaInfoType;
using anisthesia::MediaState;
using track::media::PlayerWindow;

namespace {

PlayerWindow makeWindow(std::string id, std::vector<anisthesia::MediaInfo> information,
                        MediaState state = MediaState::Unknown) {
  PlayerWindow window{.id = std::move(id)};
  window.player.name = "Player";
  window.media.state = state;
  window.media.information = std::move(information);
  return window;
}

}  // namespace

class MediaTest : public QObject {
  Q_OBJECT

private slots:
  void videoFile() {
    const auto detected = track::media::detectMedia(
        {makeWindow(id(0), {{MediaInfoType::File, "C:/Anime/[Group] Title - 03.mkv"}})}, {});
    if (!detected) QFAIL("Nothing detected");

    QCOMPARE(detected->window.id, id(0));
    QCOMPARE(detected->window.player.name, "Player");
    QCOMPARE(detected->file, "C:/Anime/[Group] Title - 03.mkv");
    QCOMPARE(detected->episode.element(anitomy::ElementKind::Title), "Title");
    QCOMPARE(detected->episode.element(anitomy::ElementKind::Episode), "03");
  }

  void firstVideoFile() {
    const auto detected =
        track::media::detectMedia({makeWindow(id(0),
                                              {
                                                  {MediaInfoType::File, "C:/Anime/Title - 03.ass"},
                                                  {MediaInfoType::File, "C:/Anime/Title - 03.mkv"},
                                                  {MediaInfoType::File, "C:/Anime/Title - 04.mkv"},
                                              })},
                                  {});
    if (!detected) QFAIL("Nothing detected");

    QCOMPARE(detected->file, "C:/Anime/Title - 03.mkv");
  }

  void filesWithoutVideoAreSkipped() {
    // The title would describe the same file
    const auto detected = track::media::detectMedia(
        {
            makeWindow(id(0),
                       {
                           {MediaInfoType::File, "C:/Music/Title - 01.mp3"},
                           {MediaInfoType::Title, "Title - 01"},
                       }),
            makeWindow(id(1), {{MediaInfoType::Title, "Other - 02"}}),
        },
        {});
    if (!detected) QFAIL("Nothing detected");

    QCOMPARE(detected->window.id, id(1));
    QCOMPARE(detected->episode.element(anitomy::ElementKind::Title), "Other");
  }

  void title() {
    const auto detected =
        track::media::detectMedia({makeWindow(id(0),
                                              {
                                                  {MediaInfoType::Title, "First - 01"},
                                                  {MediaInfoType::Title, "Second - 02"},
                                              })},
                                  {});
    if (!detected) QFAIL("Nothing detected");

    QVERIFY(!detected->file);
    QCOMPARE(detected->episode.element(anitomy::ElementKind::Title), "First");
  }

  void windowTitleOverPageTitle() {
    const auto detected =
        track::media::detectMedia({makeWindow(id(0),
                                              {
                                                  {MediaInfoType::Title, "Page - 01"},
                                                  {MediaInfoType::Unknown, "Window - 02"},
                                                  {MediaInfoType::Tab, "Tab - 03"},
                                              })},
                                  {});
    if (!detected) QFAIL("Nothing detected");

    QCOMPARE(detected->episode.element(anitomy::ElementKind::Title), "Window");
  }

  void windowsInOrder() {
    const auto detected = track::media::detectMedia(
        {
            makeWindow(id(0), {}),
            makeWindow(id(1), {{MediaInfoType::Title, "First - 01"}}),
            makeWindow(id(2), {{MediaInfoType::Title, "Second - 01"}}),
        },
        {});
    if (!detected) QFAIL("Nothing detected");

    QCOMPARE(detected->window.id, id(1));
  }

  void previousWindowFirst() {
    const auto detected = track::media::detectMedia(
        {
            makeWindow(id(0), {{MediaInfoType::Title, "First - 01"}}),
            makeWindow(id(1), {{MediaInfoType::Title, "Second - 01"}}),
        },
        id(1));
    if (!detected) QFAIL("Nothing detected");

    QCOMPARE(detected->window.id, id(1));
    QCOMPARE(detected->episode.element(anitomy::ElementKind::Title), "Second");
  }

  void previousWindowWithoutEpisode() {
    const auto detected = track::media::detectMedia(
        {
            makeWindow(id(0), {{MediaInfoType::Title, "First - 01"}}),
            makeWindow(id(1), {}),
        },
        id(1));
    if (!detected) QFAIL("Nothing detected");

    QCOMPARE(detected->window.id, id(0));
  }

  void playingBeforePrevious() {
    // e.g. a browser tab that was paused hours ago, while a video player plays
    const auto detected = track::media::detectMedia(
        {
            makeWindow(id(0), {{MediaInfoType::Title, "First - 01"}}, MediaState::Paused),
            makeWindow(id(1), {{MediaInfoType::File, "/Anime/Second - 01.mkv"}},
                       MediaState::Playing),
        },
        id(0));
    if (!detected) QFAIL("Nothing detected");

    QCOMPARE(detected->window.id, id(1));
  }

  void previousBeforeOtherPlaying() {
    const auto detected = track::media::detectMedia(
        {
            makeWindow(id(0), {{MediaInfoType::Title, "First - 01"}}, MediaState::Playing),
            makeWindow(id(1), {{MediaInfoType::Title, "Second - 01"}}, MediaState::Playing),
        },
        id(1));
    if (!detected) QFAIL("Nothing detected");

    QCOMPARE(detected->window.id, id(1));
  }

  void fileBeforeTitle() {
    const auto detected = track::media::detectMedia(
        {
            makeWindow(id(0), {{MediaInfoType::Title, "First - 01"}}, MediaState::Paused),
            makeWindow(id(1), {{MediaInfoType::File, "/Anime/Second - 01.mkv"}},
                       MediaState::Paused),
        },
        {});
    if (!detected) QFAIL("Nothing detected");

    QCOMPARE(detected->window.id, id(1));
  }

  void emptyIdIsNeverPrevious() {
    const auto detected = track::media::detectMedia(
        {
            makeWindow({}, {{MediaInfoType::Title, "First - 01"}}),
            makeWindow(id(1), {{MediaInfoType::File, "/Anime/Second - 01.mkv"}}),
        },
        {});
    if (!detected) QFAIL("Nothing detected");

    QCOMPARE(detected->window.id, id(1));
  }

  void nothingPlaying() {
    QVERIFY(!track::media::detectMedia({}, {}));
    QVERIFY(!track::media::detectMedia({makeWindow(id(0), {})}, {}));
  }

private:
  // Stand-in for a window handle or MPRIS bus name
  static std::string id(const std::size_t index) {
    return std::to_string(index);
  }
};

QTEST_APPLESS_MAIN(MediaTest)
#include "media_test.moc"
