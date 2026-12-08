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

#include "torrent_history.hpp"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QString>
#include <QStringList>

#include "base/string.hpp"
#include "taiga/path.hpp"

namespace track::torrents::history {

namespace {

QString fileName() {
  return u"%1/torrent_history.json"_s.arg(taiga::getDataPath());
}

QStringList& titles() {
  static auto titles = [] {
    QStringList list;
    QFile file{fileName()};
    if (!file.open(QIODevice::ReadOnly)) return list;
    for (const auto& value : QJsonDocument::fromJson(file.readAll()).array()) {
      if (value.isString()) list.append(value.toString());
    }
    return list;
  }();
  return titles;
}

void save() {
  QSaveFile file{fileName()};
  if (!file.open(QIODevice::WriteOnly)) {
    qWarning() << "Cannot write torrent history:" << file.errorString();
    return;
  }
  file.write(QJsonDocument{QJsonArray::fromStringList(titles())}.toJson());
  if (!file.commit()) {
    qWarning() << "Cannot write torrent history:" << file.errorString();
  }
}

}  // namespace

bool contains(const std::string& title) {
  return titles().contains(QString::fromStdString(title));
}

void add(const std::string& title) {
  auto& list = titles();
  const auto value = QString::fromStdString(title);
  if (list.contains(value)) return;
  list.append(value);
  // Oldest titles go first
  if (list.size() > kMaxCount) list.remove(0, list.size() - kMaxCount);
  save();
}

}  // namespace track::torrents::history
