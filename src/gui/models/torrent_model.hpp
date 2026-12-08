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

#include <QAbstractListModel>
#include <QSortFilterProxyModel>

namespace track::torrents {
struct Torrent;
}

namespace gui {

enum class TorrentDataRole {
  Torrent = Qt::UserRole,
  Sort,
};

// Shows the torrents of `track::torrents::feed()`
class TorrentModel final : public QAbstractListModel {
  Q_OBJECT
  Q_DISABLE_COPY_MOVE(TorrentModel)

public:
  enum Column {
    ColumnTitle,
    ColumnEpisode,
    ColumnGroup,
    ColumnResolution,
    ColumnSize,
    ColumnSeeders,
    ColumnReleased,
    NumColumns,
  };

  TorrentModel(QObject* parent);

  int rowCount(const QModelIndex& parent = {}) const override;
  int columnCount(const QModelIndex& parent = {}) const override;
  QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
  QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

  void refresh();
};

class TorrentProxyModel final : public QSortFilterProxyModel {
  Q_OBJECT
  Q_DISABLE_COPY_MOVE(TorrentProxyModel)

public:
  TorrentProxyModel(QObject* parent);

  bool newEpisodesOnly() const;
  void setNewEpisodesOnly(bool enabled);

protected:
  bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override;

private:
  bool newEpisodesOnly_ = false;
};

}  // namespace gui
