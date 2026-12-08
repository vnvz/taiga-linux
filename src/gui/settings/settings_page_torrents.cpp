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

#include "settings_page_torrents.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStackedWidget>
#include <QVBoxLayout>

#include "base/string.hpp"
#include "track/settings.hpp"
#include "ui_settings_dialog.h"

namespace gui {

namespace {

QWidget* addPage(QStackedWidget* stackedWidget) {
  auto* page = new QWidget(stackedWidget);
  auto* layout = new QVBoxLayout(page);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(12);
  stackedWidget->addWidget(page);
  return page;
}

QLabel* makeHint(const QString& text, QWidget* parent) {
  auto* label = new QLabel(text, parent);
  label->setEnabled(false);
  label->setWordWrap(true);
  return label;
}

// A line edit with a button that picks a folder or a file
QHBoxLayout* makePathEdit(QLineEdit* lineEdit, QDialog* dialog, const QString& caption,
                          const bool folder) {
  auto* layout = new QHBoxLayout();
  auto* button = new QPushButton(SettingsPageTorrents::tr("Browse..."), lineEdit->parentWidget());
  layout->addWidget(lineEdit);
  layout->addWidget(button);

  QObject::connect(button, &QPushButton::clicked, lineEdit, [lineEdit, dialog, caption, folder] {
    const auto path = folder ? QFileDialog::getExistingDirectory(dialog, caption, lineEdit->text())
                             : QFileDialog::getOpenFileName(dialog, caption, lineEdit->text());
    if (!path.isEmpty()) lineEdit->setText(QDir::toNativeSeparators(QDir::cleanPath(path)));
  });

  return layout;
}

QString lineEditText(const QLineEdit* lineEdit) {
  return lineEdit->text().trimmed();
}

}  // namespace

SettingsPageTorrents::SettingsPageTorrents(Ui::SettingsDialog* ui, QDialog* dialog)
    : SettingsPage(ui, dialog),
      sourcesPage_(addPage(ui->stackedWidget)),
      downloadsPage_(addPage(ui->stackedWidget)),
      filtersPage_(addPage(ui->stackedWidget)) {
  initSourcesPage();
  initDownloadsPage();
  initFiltersPage();
}

QWidget* SettingsPageTorrents::sourcesPage() const {
  return sourcesPage_;
}

QWidget* SettingsPageTorrents::downloadsPage() const {
  return downloadsPage_;
}

QWidget* SettingsPageTorrents::filtersPage() const {
  return filtersPage_;
}

void SettingsPageTorrents::initSourcesPage() {
  auto* groupBox = new QGroupBox(tr("Feeds"), sourcesPage_);
  auto* form = new QFormLayout(groupBox);

  sourceLineEdit_ = new QLineEdit(groupBox);
  form->addRow(tr("New torrents:"), sourceLineEdit_);

  searchUrlLineEdit_ = new QLineEdit(groupBox);
  form->addRow(tr("Search:"), searchUrlLineEdit_);

  form->addRow(makeHint(tr("RSS feed addresses. In the search address, %1 is replaced with the "
                           "anime title.")
                            .arg(track::settings::kTorrentSearchPlaceholder),
                        groupBox));

  sourcesPage_->layout()->addWidget(groupBox);
  static_cast<QVBoxLayout*>(sourcesPage_->layout())->addStretch();
}

void SettingsPageTorrents::initDownloadsPage() {
  auto* layout = static_cast<QVBoxLayout*>(downloadsPage_->layout());

  {
    auto* groupBox = new QGroupBox(tr("BitTorrent client"), downloadsPage_);
    auto* groupLayout = new QVBoxLayout(groupBox);

    applicationLineEdit_ = new QLineEdit(groupBox);
    applicationLineEdit_->setPlaceholderText(tr("Default application"));
    groupLayout->addLayout(
        makePathEdit(applicationLineEdit_, dialog_, tr("Select BitTorrent client"), false));
    groupLayout->addWidget(makeHint(
        tr("Leave empty to open torrents with the default application. qBittorrent, "
           "transmission-remote, deluge-console and aria2c are told where to save the files."),
        groupBox));

    useMagnetCheckBox_ = new QCheckBox(tr("Use magnet links when available"), groupBox);
    groupLayout->addWidget(useMagnetCheckBox_);

    layout->addWidget(groupBox);
  }

  {
    auto* groupBox = new QGroupBox(tr("Save files to"), downloadsPage_);
    auto* groupLayout = new QVBoxLayout(groupBox);

    useAnimeFolderCheckBox_ = new QCheckBox(tr("The anime folder, if it exists"), groupBox);
    groupLayout->addWidget(useAnimeFolderCheckBox_);

    auto* label = new QLabel(tr("Otherwise:"), groupBox);
    groupLayout->addWidget(label);

    downloadFolderLineEdit_ = new QLineEdit(groupBox);
    downloadFolderLineEdit_->setPlaceholderText(tr("Let the BitTorrent client decide"));
    groupLayout->addLayout(
        makePathEdit(downloadFolderLineEdit_, dialog_, tr("Select download folder"), true));

    createSubfolderCheckBox_ = new QCheckBox(
        tr("Create a subfolder for each anime, and use it as the anime folder"), groupBox);
    groupLayout->addWidget(createSubfolderCheckBox_);
    connect(downloadFolderLineEdit_, &QLineEdit::textChanged, createSubfolderCheckBox_,
            [this](const QString& text) {
              createSubfolderCheckBox_->setEnabled(!text.trimmed().isEmpty());
            });

    layout->addWidget(groupBox);
  }

  layout->addStretch();
}

void SettingsPageTorrents::initFiltersPage() {
  auto* groupBox = new QGroupBox(tr("New episodes"), filtersPage_);
  auto* form = new QFormLayout(groupBox);

  resolutionComboBox_ = new QComboBox(groupBox);
  resolutionComboBox_->addItem(tr("Any"), QString{});
  for (const auto* resolution : {"2160p", "1080p", "720p", "480p"}) {
    resolutionComboBox_->addItem(QString::fromLatin1(resolution), QString::fromLatin1(resolution));
  }
  form->addRow(tr("Video resolution:"), resolutionComboBox_);

  form->addRow(makeHint(tr("Episodes after your progress in anime that you're watching are new. "
                           "Torrents in other resolutions aren't, unless they don't say theirs."),
                        groupBox));

  filtersPage_->layout()->addWidget(groupBox);
  static_cast<QVBoxLayout*>(filtersPage_->layout())->addStretch();
}

void SettingsPageTorrents::load() {
  sourceLineEdit_->setText(QString::fromStdString(track::settings::torrentSource()));
  searchUrlLineEdit_->setText(QString::fromStdString(track::settings::torrentSearchUrl()));

  applicationLineEdit_->setText(
      QDir::toNativeSeparators(QString::fromStdString(track::settings::torrentApplication())));
  useMagnetCheckBox_->setChecked(track::settings::torrentUseMagnet());
  useAnimeFolderCheckBox_->setChecked(track::settings::torrentUseAnimeFolder());
  downloadFolderLineEdit_->setText(
      QDir::toNativeSeparators(QString::fromStdString(track::settings::torrentDownloadFolder())));
  createSubfolderCheckBox_->setChecked(track::settings::torrentCreateSubfolder());
  createSubfolderCheckBox_->setEnabled(!downloadFolderLineEdit_->text().isEmpty());

  const auto resolution = QString::fromStdString(track::settings::torrentResolution());
  const auto index = resolutionComboBox_->findData(resolution);
  if (index > -1) {
    resolutionComboBox_->setCurrentIndex(index);
  } else {
    resolutionComboBox_->addItem(resolution, resolution);
    resolutionComboBox_->setCurrentIndex(resolutionComboBox_->count() - 1);
  }
}

void SettingsPageTorrents::apply() const {
  track::settings::setTorrentSource(lineEditText(sourceLineEdit_).toStdString());
  track::settings::setTorrentSearchUrl(lineEditText(searchUrlLineEdit_).toStdString());

  track::settings::setTorrentApplication(
      QDir::fromNativeSeparators(lineEditText(applicationLineEdit_)).toStdString());
  track::settings::setTorrentUseMagnet(useMagnetCheckBox_->isChecked());
  track::settings::setTorrentUseAnimeFolder(useAnimeFolderCheckBox_->isChecked());
  track::settings::setTorrentDownloadFolder(
      QDir::fromNativeSeparators(lineEditText(downloadFolderLineEdit_)).toStdString());
  track::settings::setTorrentCreateSubfolder(createSubfolderCheckBox_->isChecked());
  track::settings::setTorrentResolution(
      resolutionComboBox_->currentData().toString().toStdString());
}

}  // namespace gui
