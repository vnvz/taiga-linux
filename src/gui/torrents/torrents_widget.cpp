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

#include "torrents_widget.hpp"

#include <QClipboard>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QHeaderView>
#include <QLayout>
#include <QLineEdit>
#include <QMenu>
#include <QUrl>
#include <algorithm>

#include "base/string.hpp"
#include "gui/common/header_view.hpp"
#include "gui/main/main_window.hpp"
#include "gui/main/status_bar_controller.hpp"
#include "gui/media/media_dialog.hpp"
#include "gui/models/torrent_model.hpp"
#include "gui/utils/theme.hpp"
#include "media/anime_db.hpp"
#include "track/settings.hpp"
#include "track/torrent.hpp"
#include "track/torrent_feed.hpp"

namespace gui {

namespace {

using track::torrents::Torrent;

const Torrent* torrentAt(const QModelIndex& index) {
  return index.data(static_cast<int>(TorrentDataRole::Torrent)).value<const Torrent*>();
}

}  // namespace

TorrentsWidget::TorrentsWidget(QWidget* parent)
    : PageWidget{parent},
      model_(new TorrentModel(this)),
      proxyModel_(new TorrentProxyModel(this)),
      view_(new QTreeView(this)),
      statusLabel_(new QLabel(this)) {
  proxyModel_->setSourceModel(model_);
  proxyModel_->sort(TorrentModel::ColumnReleased, Qt::SortOrder::DescendingOrder);

  view_->setObjectName("torrentsView");
  view_->setProperty("themed", true);
  view_->setFrameShape(QFrame::Shape::NoFrame);
  view_->setModel(proxyModel_);
  view_->setAlternatingRowColors(true);
  view_->setAllColumnsShowFocus(true);
  view_->setContextMenuPolicy(Qt::CustomContextMenu);
  view_->setRootIsDecorated(false);
  view_->setSelectionMode(QAbstractItemView::ExtendedSelection);
  view_->setSortingEnabled(true);
  view_->setUniformRowHeights(true);

  HeaderView::install(view_);
  view_->header()->setSectionsMovable(false);
  view_->header()->setStretchLastSection(false);
  view_->header()->setTextElideMode(Qt::ElideRight);
  view_->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
  view_->header()->setSectionResizeMode(TorrentModel::ColumnTitle, QHeaderView::Stretch);
  view_->header()->setSortIndicator(TorrentModel::ColumnReleased, Qt::SortOrder::DescendingOrder);

  layout()->addWidget(view_);

  initToolbar();

  auto* feed = track::torrents::feed();

  connect(feed, &track::torrents::Feed::checkStarted, this, [this](const QString& host) {
    showStatus(tr("Checking torrents via %1...").arg(host), true);
  });
  connect(feed, &track::torrents::Feed::checkFinished, this, &TorrentsWidget::onTorrentsChanged);
  connect(feed, &track::torrents::Feed::checkFailed, this,
          [this](const QString& message) { showStatus(message); });
  connect(feed, &track::torrents::Feed::downloadStarted, this, [this](const QString& title) {
    showStatus(tr("Downloading \"%1\"...").arg(title), true);
  });
  connect(feed, &track::torrents::Feed::downloadFinished, this, [this](const QString& title) {
    model_->refresh();
    showStatus(tr("Sent \"%1\" to the BitTorrent client").arg(title));
  });
  connect(feed, &track::torrents::Feed::downloadFailed, this,
          [this](const QString& title, const QString& message) {
            showStatus(tr("Cannot download \"%1\": %2").arg(title, message));
          });

  // Watching an episode changes which ones are new
  const auto reexamine = [this, feed] {
    feed->reexamine();
    model_->refresh();
  };
  connect(anime::db(), &anime::Database::entryUpdated, this, reexamine);
  connect(anime::db(), &anime::Database::entryDeleted, this, reexamine);

  connect(mainWindow()->searchBox(), &QLineEdit::returnPressed, this, [this] {
    if (!isVisible()) return;
    const auto text = mainWindow()->searchBox()->text().trimmed();
    if (text.isEmpty()) {
      check();
    } else {
      track::torrents::feed()->search(text);
    }
  });

  connect(view_, &QWidget::customContextMenuRequested, this, &TorrentsWidget::showContextMenu);
  connect(view_, &QTreeView::doubleClicked, this, &TorrentsWidget::downloadSelected);

  // A search from the media menu may have started before this page existed
  if (feed->isChecking()) {
    showStatus(tr("Checking torrents..."), true);
  } else if (feed->torrents().empty()) {
    check();
  } else {
    onTorrentsChanged();
  }
}

void TorrentsWidget::initToolbar() {
  toolbar_->addAction(theme()->getIcon("sync"), tr("Check new torrents"), this,
                      &TorrentsWidget::check);
  toolbar_->addAction(theme()->getIcon("cloud_download"), tr("Download new episodes"), this,
                      &TorrentsWidget::downloadNewEpisodes);

  auto* actionFilter =
      toolbar_->addAction(theme()->getIcon("check_circle"), tr("Show only new episodes"));
  actionFilter->setCheckable(true);
  connect(actionFilter, &QAction::toggled, proxyModel_, &TorrentProxyModel::setNewEpisodesOnly);

  statusLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
  toolbarLayout_->insertWidget(0, statusLabel_, 1);
}

void TorrentsWidget::showContextMenu() {
  const auto torrents = selectedTorrents();
  if (torrents.empty()) return;

  auto* menu = new QMenu(view_);
  menu->setAttribute(Qt::WA_DeleteOnClose);

  menu->addAction(theme()->getIcon("cloud_download"), tr("Download"), this,
                  &TorrentsWidget::downloadSelected);

  if (torrents.size() == 1) {
    const auto& torrent = torrents.front();

    if (!torrent.infoLink.empty()) {
      menu->addAction(theme()->getIcon("open_in_new"), tr("Open torrent page"), this, [torrent] {
        QDesktopServices::openUrl(QUrl{QString::fromStdString(torrent.infoLink)});
      });
    }
    if (!torrent.magnetLink.empty()) {
      menu->addAction(theme()->getIcon("content_copy"), tr("Copy magnet link"), this, [torrent] {
        QGuiApplication::clipboard()->setText(QString::fromStdString(torrent.magnetLink));
      });
    }
    if (const auto* item = anime::db()->item(torrent.episode.animeId())) {
      const auto anime = *item;
      menu->addAction(theme()->getIcon("info"), tr("Anime details"), this, [anime] {
        MediaDialog::show(mainWindow(), MediaDialogPage::Details, anime);
      });
    }
  }

  menu->popup(QCursor::pos());
}

void TorrentsWidget::check() const {
  mainWindow()->searchBox()->clear();
  track::torrents::feed()->check();
}

void TorrentsWidget::download(const std::vector<Torrent>& torrents) const {
  for (const auto& torrent : torrents) {
    track::torrents::feed()->download(torrent);
  }
}

void TorrentsWidget::downloadNewEpisodes() {
  const auto torrents = track::torrents::selectNewEpisodes(track::torrents::feed()->torrents());
  if (torrents.empty()) {
    showStatus(tr("No new episodes to download"));
    return;
  }
  download(torrents);
}

void TorrentsWidget::downloadSelected() const {
  download(selectedTorrents());
}

void TorrentsWidget::onTorrentsChanged() {
  model_->refresh();

  const auto& torrents = track::torrents::feed()->torrents();
  const auto newCount = std::ranges::count_if(torrents, &Torrent::newEpisode);
  showStatus(tr("%n torrent(s)", nullptr, static_cast<int>(torrents.size())) + u", "_s +
             tr("%n new episode(s)", nullptr, static_cast<int>(newCount)));
}

std::vector<Torrent> TorrentsWidget::selectedTorrents() const {
  std::vector<Torrent> torrents;
  for (const auto& index : view_->selectionModel()->selectedRows()) {
    if (const auto* torrent = torrentAt(index)) torrents.push_back(*torrent);
  }
  return torrents;
}

void TorrentsWidget::showStatus(const QString& text, const bool busy) {
  statusLabel_->setText(text);

  auto* statusBar = mainWindow()->statusBarController();
  if (busy) {
    statusBar->showMessage({.source = StatusBarController::Source::Torrents, .text = text});
  } else {
    statusBar->clearMessage(StatusBarController::Source::Torrents);
  }
}

}  // namespace gui
