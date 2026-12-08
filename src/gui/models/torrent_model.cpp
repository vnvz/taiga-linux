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

#include "torrent_model.hpp"

#include <QApplication>
#include <QDateTime>
#include <QFont>
#include <QLocale>
#include <QPalette>

#include "base/string.hpp"
#include "gui/utils/format.hpp"
#include "media/anime_db.hpp"
#include "media/anime_utils.hpp"
#include "media/settings.hpp"
#include "taiga/settings_store.hpp"
#include "track/torrent.hpp"
#include "track/torrent_feed.hpp"

namespace gui {

namespace {

const track::torrents::Torrent* torrentAt(const int row) {
  const auto& torrents = track::torrents::feed()->torrents();
  if (row < 0 || row >= static_cast<int>(torrents.size())) return nullptr;
  return &torrents.at(row);
}

QString animeTitle(const track::torrents::Torrent& torrent) {
  if (const auto* item = anime::db()->item(torrent.episode.animeId())) {
    return QString::fromStdString(anime::preferredTitle(*item));
  }
  return QString::fromStdString(torrent.episode.element(anitomy::ElementKind::Title));
}

QString episodeText(const track::torrents::Torrent& torrent) {
  const auto range = torrent.episode.episodeNumberRange();
  QString text;
  if (range) {
    text = range->second > range->first ? u"%1-%2"_s.arg(range->first).arg(range->second)
                                        : QString::number(range->first);
  }
  if (torrent.batch) {
    text = text.isEmpty() ? TorrentModel::tr("Batch") : TorrentModel::tr("%1 (batch)").arg(text);
  }
  return text;
}

QDateTime releaseTime(const track::torrents::Torrent& torrent) {
  return QDateTime::fromString(QString::fromStdString(torrent.pubDate), Qt::RFC2822Date);
}

}  // namespace

TorrentModel::TorrentModel(QObject* parent) : QAbstractListModel(parent) {
  taiga::settingsStore()->observe(this, {anime::settings::kTitleLanguage}, [this] {
    if (const auto rows = rowCount(); rows > 0) {
      emit dataChanged(index(0, ColumnTitle), index(rows - 1, ColumnTitle));
    }
  });
}

void TorrentModel::refresh() {
  beginResetModel();
  endResetModel();
}

int TorrentModel::rowCount(const QModelIndex& parent) const {
  return parent.isValid() ? 0 : static_cast<int>(track::torrents::feed()->torrents().size());
}

int TorrentModel::columnCount(const QModelIndex& parent) const {
  return parent.isValid() ? 0 : NumColumns;
}

QVariant TorrentModel::data(const QModelIndex& index, int role) const {
  if (!index.isValid()) return {};

  const auto* torrent = torrentAt(index.row());
  if (!torrent) return {};

  const auto& episode = torrent->episode;

  switch (role) {
    case Qt::DisplayRole: {
      switch (index.column()) {
        case ColumnTitle:
          return animeTitle(*torrent);
        case ColumnEpisode:
          return episodeText(*torrent);
        case ColumnGroup:
          return QString::fromStdString(episode.element(anitomy::ElementKind::ReleaseGroup));
        case ColumnResolution:
          return QString::fromStdString(episode.element(anitomy::ElementKind::VideoResolution));
        case ColumnSize:
          if (!torrent->size) return u"-"_s;
          return QLocale{}.formattedDataSize(static_cast<qint64>(*torrent->size), 1,
                                             QLocale::DataSizeTraditionalFormat);
        case ColumnSeeders:
          return torrent->seeders ? QString::number(*torrent->seeders) : u"-"_s;
        case ColumnReleased: {
          const auto time = releaseTime(*torrent);
          return time.isValid() ? formatAsRelativeTime(time.toSecsSinceEpoch(), "-") : u"-"_s;
        }
        default:
          break;
      }
      break;
    }

    case Qt::ToolTipRole: {
      switch (index.column()) {
        case ColumnReleased: {
          const auto time = releaseTime(*torrent);
          if (time.isValid()) return QLocale{}.toString(time.toLocalTime(), QLocale::LongFormat);
          break;
        }
        default: {
          auto text = QString::fromStdString(torrent->title);
          if (torrent->downloaded) text += u"\n"_s + tr("Downloaded");
          return text;
        }
      }
      break;
    }

    case Qt::FontRole: {
      if (torrent->newEpisode) {
        QFont font;
        font.setBold(true);
        return font;
      }
      break;
    }

    case Qt::ForegroundRole: {
      if (torrent->downloaded || episode.animeId() == anime::kUnknownId) {
        return QApplication::palette().placeholderText();
      }
      break;
    }

    case Qt::TextAlignmentRole: {
      switch (index.column()) {
        case ColumnSize:
        case ColumnSeeders:
        case ColumnReleased:
          return QVariant(Qt::AlignRight | Qt::AlignVCenter);
        default:
          break;
      }
      break;
    }

    case static_cast<int>(TorrentDataRole::Torrent):
      return QVariant::fromValue(torrent);

    case static_cast<int>(TorrentDataRole::Sort): {
      switch (index.column()) {
        case ColumnEpisode: {
          const auto range = episode.episodeNumberRange();
          return range ? range->first : -1;
        }
        case ColumnSize:
          return static_cast<qulonglong>(torrent->size.value_or(0));
        case ColumnSeeders:
          return torrent->seeders.value_or(-1);
        case ColumnReleased:
          return releaseTime(*torrent).toSecsSinceEpoch();
        default:
          return data(index, Qt::DisplayRole).toString().toLower();
      }
    }

    default:
      break;
  }

  return {};
}

QVariant TorrentModel::headerData(int section, Qt::Orientation orientation, int role) const {
  switch (role) {
    case Qt::DisplayRole: {
      // clang-format off
      switch (section) {
        case ColumnTitle: return tr("Anime");
        case ColumnEpisode: return tr("Episode");
        case ColumnGroup: return tr("Group");
        case ColumnResolution: return tr("Video");
        case ColumnSize: return tr("Size");
        case ColumnSeeders: return tr("Seeders");
        case ColumnReleased: return tr("Released");
        default: break;
      }
      // clang-format on
      break;
    }

    case Qt::TextAlignmentRole: {
      switch (section) {
        case ColumnSize:
        case ColumnSeeders:
        case ColumnReleased:
          return QVariant(Qt::AlignRight | Qt::AlignVCenter);
        default:
          return QVariant(Qt::AlignLeft | Qt::AlignVCenter);
      }
    }

    case Qt::InitialSortOrderRole: {
      switch (section) {
        case ColumnSize:
        case ColumnSeeders:
        case ColumnReleased:
          return Qt::DescendingOrder;
        default:
          return Qt::AscendingOrder;
      }
    }

    default:
      break;
  }

  return QAbstractListModel::headerData(section, orientation, role);
}

////////////////////////////////////////////////////////////////////////////////

TorrentProxyModel::TorrentProxyModel(QObject* parent) : QSortFilterProxyModel(parent) {
  setSortRole(static_cast<int>(TorrentDataRole::Sort));
}

bool TorrentProxyModel::newEpisodesOnly() const {
  return newEpisodesOnly_;
}

void TorrentProxyModel::setNewEpisodesOnly(const bool enabled) {
  beginFilterChange();
  newEpisodesOnly_ = enabled;
  endFilterChange(Direction::Rows);
}

bool TorrentProxyModel::filterAcceptsRow(int sourceRow, const QModelIndex&) const {
  if (!newEpisodesOnly_) return true;
  const auto* torrent = torrentAt(sourceRow);
  return torrent && torrent->newEpisode;
}

}  // namespace gui
