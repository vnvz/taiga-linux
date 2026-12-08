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
#include <QPointer>
#include <QString>
#include <QUrl>
#include <vector>

#include "track/torrent.hpp"

class QNetworkReply;

namespace track::torrents {

// Checks a torrent feed and downloads its torrents. One request of each kind runs at a time:
// a new check replaces the previous one.
class Feed final : public QObject {
  Q_OBJECT
  Q_DISABLE_COPY_MOVE(Feed)

public:
  explicit Feed(QObject* parent);

  const std::vector<Torrent>& torrents() const noexcept;
  bool isChecking() const;

  // Checks the source in the settings for new torrents
  void check();
  // Searches for torrents of an anime, with the search URL in the settings
  void search(const QString& title);
  void checkUrl(const QUrl& url);

  void download(const Torrent& torrent);

  // Marks new episodes again, e.g. after the anime list changed
  void reexamine();

  static QUrl searchUrl(const QString& title);

signals:
  void checkStarted(const QString& host);
  void checkFinished();
  void checkFailed(const QString& message);
  void downloadStarted(const QString& title);
  void downloadFinished(const QString& title);
  void downloadFailed(const QString& title, const QString& message);

private:
  void onCheckFinished(QNetworkReply* reply);
  void onDownloadFinished(QNetworkReply* reply, const Torrent& torrent);
  void openTorrent(const Torrent& torrent, const QString& target);

  std::vector<Torrent> torrents_;
  QPointer<QNetworkReply> checkReply_;
};

// A .torrent file is a bencoded dictionary with an `info` key
bool isTorrentFile(const QByteArray& data);

Feed* feed();

}  // namespace track::torrents
