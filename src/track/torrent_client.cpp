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

#include "torrent_client.hpp"

#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QUrl>

#include "base/string.hpp"
#include "media/anime_db.hpp"
#include "media/anime_settings.hpp"
#include "media/anime_utils.hpp"
#include "track/settings.hpp"
#include "track/torrent.hpp"

namespace track::torrents {

ClientCommand clientCommand(const QString& application, const QString& target,
                            const QString& folder) {
  const auto name = QFileInfo{application}.fileName().toLower();
  const auto hasFolder = !folder.isEmpty();

  const auto arguments = [&] -> QStringList {
    if (name.startsWith(u"aria2c")) {
      if (hasFolder) return {u"--dir=%1"_s.arg(folder), target};
    } else if (name.startsWith(u"deluge-console")) {
      // The command is parsed by deluge-console, so paths with spaces are quoted
      if (hasFolder) return {u"add -p \"%1\" \"%2\""_s.arg(folder, target)};
      return {u"add \"%1\""_s.arg(target)};
    } else if (name.startsWith(u"qbittorrent")) {
      if (hasFolder) return {u"--save-path=%1"_s.arg(folder), u"--skip-dialog=true"_s, target};
    } else if (name.startsWith(u"transmission-remote")) {
      if (hasFolder) return {u"-a"_s, target, u"-w"_s, folder};
      return {u"-a"_s, target};
    }
    return {target};
  }();

  return {.program = application, .arguments = arguments};
}

QString downloadFolder(const Torrent& torrent) {
  const auto id = torrent.episode.animeId();

  if (settings::torrentUseAnimeFolder()) {
    if (const auto* animeSettings = anime::db()->settings(id)) {
      const auto folder = QString::fromStdString(animeSettings->folder);
      if (!folder.isEmpty() && QFileInfo{folder}.isDir()) return folder;
    }
  }

  auto downloadFolder = QString::fromStdString(settings::torrentDownloadFolder());
  if (downloadFolder.isEmpty()) return {};
  if (!settings::torrentCreateSubfolder()) return downloadFolder;

  const auto* anime = anime::db()->item(id);
  const auto title =
      anime ? anime::preferredTitle(*anime) : torrent.episode.element(anitomy::ElementKind::Title);
  if (title.empty()) return downloadFolder;

  auto subfolder = QDir{downloadFolder}.filePath(toValidFileName(QString::fromStdString(title)));
  if (!QDir{}.mkpath(subfolder)) {
    qWarning() << "Cannot create folder:" << subfolder;
    return downloadFolder;
  }

  // The new folder becomes the anime folder, so that the next episodes are saved there too
  if (anime) {
    auto animeSettings = anime::db()->settings(id) ? *anime::db()->settings(id) : anime::Settings{};
    animeSettings.id = id;
    animeSettings.folder = subfolder.toStdString();
    anime::db()->updateSettings(animeSettings);
  }

  return subfolder;
}

bool openInClient(const QString& target, const QString& folder) {
  const auto application = QString::fromStdString(settings::torrentApplication());

  if (application.isEmpty()) {
    const auto url =
        isMagnetLink(target.toStdString()) ? QUrl{target} : QUrl::fromLocalFile(target);
    if (!QDesktopServices::openUrl(url)) {
      qWarning() << "Cannot open with the default application:" << target;
      return false;
    }
    return true;
  }

  const auto [program, arguments] = clientCommand(application, target, folder);
  qDebug() << "BitTorrent client:" << program << arguments;
  if (!QProcess::startDetached(program, arguments)) {
    qWarning() << "Cannot start BitTorrent client:" << program;
    return false;
  }
  return true;
}

QString toValidFileName(QString name) {
  static constexpr QStringView kInvalid{u"<>:\"/\\|?*"};
  for (auto& c : name) {
    if (kInvalid.contains(c) || c.unicode() < 0x20) c = u'_';
  }
  name = name.trimmed();
  // Windows doesn't allow trailing periods
  while (name.endsWith(u'.')) name.chop(1);
  // Most file systems allow 255 bytes
  while (name.toUtf8().size() > 200) name.chop(1);
  return name;
}

}  // namespace track::torrents
