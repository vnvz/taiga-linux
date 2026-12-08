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

#include "torrent_feed.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>

#include "base/string.hpp"
#include "taiga/network.hpp"
#include "taiga/path.hpp"
#include "track/settings.hpp"
#include "track/torrent_client.hpp"
#include "track/torrent_history.hpp"

namespace track::torrents {

namespace {

QString replyError(const QNetworkReply* reply) {
  const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
  if (status >= 400) {
    const auto reason = reply->attribute(QNetworkRequest::HttpReasonPhraseAttribute).toString();
    return u"%1 returned an error (%2 %3)"_s.arg(reply->url().host()).arg(status).arg(reason);
  }
  if (reply->error() != QNetworkReply::NoError) return reply->errorString();
  return {};
}

QNetworkRequest makeRequest(const QUrl& url, const QByteArray& accept) {
  QNetworkRequest request{url};
  request.setHeaders(taiga::NetworkAccessManager::commonHeaders());
  request.setRawHeader("Accept", accept);
  return request;
}

}  // namespace

Feed::Feed(QObject* parent) : QObject{parent} {}

const std::vector<Torrent>& Feed::torrents() const noexcept {
  return torrents_;
}

bool Feed::isChecking() const {
  return !checkReply_.isNull();
}

void Feed::check() {
  checkUrl(QUrl{QString::fromStdString(settings::torrentSource())});
}

void Feed::search(const QString& title) {
  checkUrl(searchUrl(title));
}

QUrl Feed::searchUrl(const QString& title) {
  auto url = QString::fromStdString(settings::torrentSearchUrl());
  url.replace(settings::kTorrentSearchPlaceholder,
              QString::fromLatin1(QUrl::toPercentEncoding(title.simplified())));
  return QUrl{url};
}

void Feed::checkUrl(const QUrl& url) {
  if (!url.isValid() || url.host().isEmpty() ||
      (url.scheme() != u"http" && url.scheme() != u"https")) {
    emit checkFailed(tr("Invalid feed address: %1").arg(url.toString()));
    return;
  }

  if (checkReply_) checkReply_->abort();

  const auto request = makeRequest(url, "application/rss+xml, */*");
  auto* reply = taiga::network()->get(request);
  checkReply_ = reply;

  connect(reply, &QNetworkReply::finished, this, [this, reply] { onCheckFinished(reply); });

  emit checkStarted(url.host());
}

void Feed::onCheckFinished(QNetworkReply* reply) {
  // A newer check replaced this one
  if (reply != checkReply_) return;
  checkReply_ = nullptr;
  if (reply->error() == QNetworkReply::OperationCanceledError) return;

  if (const auto error = replyError(reply); !error.isEmpty()) {
    emit checkFailed(error);
    return;
  }

  const auto data = reply->readAll();
  const auto parsed =
      rss::parse(std::string_view{data.constData(), static_cast<size_t>(data.size())});
  if (!parsed) {
    emit checkFailed(tr("%1 didn't return a valid feed").arg(reply->url().host()));
    return;
  }

  const auto source = sourceFromHost(reply->url().host().toStdString());
  torrents_ = fromFeed(*parsed, source);
  examine(torrents_);

  emit checkFinished();
}

void Feed::reexamine() {
  examine(torrents_);
}

void Feed::download(const Torrent& torrent) {
  const auto link = downloadLink(torrent);

  if (isMagnetLink(link)) {
    openTorrent(torrent, QString::fromStdString(link));
    return;
  }

  const QUrl url{QString::fromStdString(link)};
  if (!url.isValid() || (url.scheme() != u"http" && url.scheme() != u"https")) {
    emit downloadFailed(QString::fromStdString(torrent.title),
                        tr("Invalid torrent address: %1").arg(url.toString()));
    return;
  }

  const auto request = makeRequest(url, "application/x-bittorrent, */*");
  auto* reply = taiga::network()->get(request);
  connect(reply, &QNetworkReply::finished, this,
          [this, reply, torrent] { onDownloadFinished(reply, torrent); });

  emit downloadStarted(QString::fromStdString(torrent.title));
}

void Feed::onDownloadFinished(QNetworkReply* reply, const Torrent& torrent) {
  const auto title = QString::fromStdString(torrent.title);

  if (const auto error = replyError(reply); !error.isEmpty()) {
    emit downloadFailed(title, error);
    return;
  }

  const auto data = reply->readAll();
  if (!isTorrentFile(data)) {
    // e.g. an HTML page, if the site asks for a login or a captcha
    emit downloadFailed(title, tr("Invalid torrent file: %1").arg(reply->url().toString()));
    return;
  }

  const QDir folder{u"%1/torrents"_s.arg(taiga::getDataPath())};
  if (!folder.mkpath(u"."_s)) {
    emit downloadFailed(title, tr("Cannot create folder: %1").arg(folder.path()));
    return;
  }

  const auto fileName = folder.filePath(toValidFileName(title) + u".torrent"_s);
  QSaveFile file{fileName};
  if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
    emit downloadFailed(title, tr("Cannot save torrent file: %1").arg(file.errorString()));
    return;
  }

  openTorrent(torrent, fileName);
}

void Feed::openTorrent(const Torrent& torrent, const QString& target) {
  const auto title = QString::fromStdString(torrent.title);

  if (!openInClient(target, downloadFolder(torrent))) {
    emit downloadFailed(title, tr("Cannot open the BitTorrent client"));
    return;
  }

  history::add(torrent.title);
  for (auto& item : torrents_) {
    if (item.title == torrent.title) {
      item.downloaded = true;
      item.newEpisode = false;
    }
  }

  emit downloadFinished(title);
}

bool isTorrentFile(const QByteArray& data) {
  return data.startsWith('d') && data.contains("4:info");
}

Feed* feed() {
  static auto* instance = new Feed{qApp};
  return instance;
}

}  // namespace track::torrents
