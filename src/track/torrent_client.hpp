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

#include <QString>
#include <QStringList>

namespace track::torrents {

struct Torrent;

struct ClientCommand {
  QString program;
  QStringList arguments;
};

// Known clients are told to save into `folder` without asking. Others only get the target.
ClientCommand clientCommand(const QString& application, const QString& target,
                            const QString& folder);

// Where the files of the torrent should be saved: the anime folder, or a folder (or subfolder)
// in the download folder, if set. Empty if the client should decide.
QString downloadFolder(const Torrent& torrent);

// Hands a .torrent file or a magnet link over to the BitTorrent client: the one in the settings,
// or the system's default application.
bool openInClient(const QString& target, const QString& folder);

// Replaces characters that aren't allowed in file names on any platform
QString toValidFileName(QString name);

}  // namespace track::torrents
