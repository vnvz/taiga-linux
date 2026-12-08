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

// Media player detection via MPRIS:
// https://specifications.freedesktop.org/mpris-spec/latest/
//
// Players are matched against the executables listed in players.anisthesia,
// using the process that owns the MPRIS bus name. The strategies listed there
// (window_title, open_files, ui_automation) are Windows-specific and ignored.

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStringList>
#include <QUrl>
#include <QVariantMap>
#include <algorithm>
#include <chrono>
#include <limits>
#include <optional>
#include <string>
#include <vector>

#include "base/string.hpp"
#include "media_platform.hpp"

namespace track::media::platform {

namespace {

const auto kMprisPrefix = u"org.mpris.MediaPlayer2."_s;
const auto kMprisPath = u"/org/mpris/MediaPlayer2"_s;
const auto kPlayerInterface = u"org.mpris.MediaPlayer2.Player"_s;
const auto kPropertiesInterface = u"org.freedesktop.DBus.Properties"_s;

// Polling happens on the GUI thread, so an unresponsive player must not block
// it for the default D-Bus timeout of 25 seconds.
constexpr int kTimeoutMs = 500;

// Same semantics as anisthesia: patterns that start with "^" are regular
// expressions that must match the whole string, others are compared without
// regard to case.
bool matchesPattern(const std::string& pattern, const QString& str) {
  if (pattern.empty() || str.isEmpty()) return false;

  const auto qpattern = QString::fromStdString(pattern);

  if (pattern.front() == '^') {
    const QRegularExpression regex{QRegularExpression::anchoredPattern(qpattern)};
    return regex.match(str).hasMatch();
  }

  return qpattern.compare(str, Qt::CaseInsensitive) == 0;
}

// Names that can identify the player that owns an MPRIS bus name:
// - the executable of the owning process (e.g. "/usr/bin/mpv" -> "mpv"),
// - its command name, which is what launchers and wrappers usually preserve,
// - the first part of the bus name (e.g. "org.mpris.MediaPlayer2.brave.instance1"
//   -> "brave"), which works for sandboxed players (e.g. Flatpak), whose
//   connection is owned by a D-Bus proxy process instead.
QStringList getPlayerNames(const QDBusConnection& bus, const QString& service) {
  QStringList names;

  if (const auto reply = bus.interface()->servicePid(service); reply.isValid()) {
    const auto pid = reply.value();

    const auto exe = QFileInfo{u"/proc/%1/exe"_s.arg(pid)}.symLinkTarget();
    if (!exe.isEmpty()) names.append(QFileInfo{exe}.fileName());

    QFile comm{u"/proc/%1/comm"_s.arg(pid)};
    if (comm.open(QIODevice::ReadOnly)) {
      names.append(QString::fromUtf8(comm.readAll()).trimmed());
    }
  }

  names.append(service.sliced(kMprisPrefix.size()).section(u'.', 0, 0));

  names.removeAll(QString{});
  names.removeDuplicates();

  return names;
}

const anisthesia::Player* findPlayer(const std::vector<anisthesia::Player>& players,
                                     const QStringList& names) {
  for (const auto& player : players) {
    for (const auto& pattern : player.executables) {
      for (const auto& name : names) {
        if (matchesPattern(pattern, name)) return &player;
      }
    }
  }
  return nullptr;
}

std::optional<QVariantMap> getPlayerProperties(const QDBusConnection& bus, const QString& service) {
  auto message =
      QDBusMessage::createMethodCall(service, kMprisPath, kPropertiesInterface, u"GetAll"_s);
  message << kPlayerInterface;

  const auto reply = bus.call(message, QDBus::Block, kTimeoutMs);
  if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
    return std::nullopt;
  }

  return qdbus_cast<QVariantMap>(reply.arguments().constFirst());
}

anisthesia::MediaState parseState(const QString& status) {
  if (status == u"Playing"_s) return anisthesia::MediaState::Playing;
  if (status == u"Paused"_s) return anisthesia::MediaState::Paused;
  if (status == u"Stopped"_s) return anisthesia::MediaState::Stopped;
  return anisthesia::MediaState::Unknown;
}

// MPRIS times are in microseconds. Players that don't know the length (e.g.
// browsers playing a live stream) may report 0 or the maximum value.
std::optional<anisthesia::media_time_t> parseTime(const QVariant& value) {
  bool ok = false;
  const auto microseconds = value.toLongLong(&ok);
  if (!ok || microseconds <= 0 || microseconds == std::numeric_limits<qlonglong>::max()) {
    return std::nullopt;
  }
  return std::chrono::duration_cast<anisthesia::media_time_t>(
      std::chrono::microseconds{microseconds});
}

anisthesia::Media parseMedia(const QVariantMap& properties) {
  anisthesia::Media media;

  // anisthesia leaves these uninitialized, and players don't always report them.
  media.duration = {};
  media.position = {};

  media.state = parseState(properties.value(u"PlaybackStatus"_s).toString());

  if (const auto position = parseTime(properties.value(u"Position"_s))) {
    media.position = *position;
  }

  const auto metadata = qdbus_cast<QVariantMap>(properties.value(u"Metadata"_s));

  if (const auto length = parseTime(metadata.value(u"mpris:length"_s))) {
    media.duration = *length;
  }

  const QUrl url{metadata.value(u"xesam:url"_s).toString()};
  if (url.isLocalFile()) {
    media.information.push_back({
        .type = anisthesia::MediaInfoType::File,
        .value = url.toLocalFile().toStdString(),
    });
  } else if (url.scheme() == u"http"_s || url.scheme() == u"https"_s) {
    media.information.push_back({
        .type = anisthesia::MediaInfoType::Url,
        .value = url.toString().toStdString(),
    });
  }

  const auto title = metadata.value(u"xesam:title"_s).toString();
  if (!title.isEmpty()) {
    media.information.push_back({
        .type = anisthesia::MediaInfoType::Title,
        .value = title.toStdString(),
    });
  }

  return media;
}

}  // namespace

bool isSupported() {
  return QDBusConnection::sessionBus().isConnected();
}

bool getPlayerWindows(const std::vector<anisthesia::Player>& players,
                      std::vector<PlayerWindow>& windows) {
  const auto bus = QDBusConnection::sessionBus();
  if (!bus.isConnected()) return false;

  const auto services = bus.interface()->registeredServiceNames();
  if (!services.isValid()) return false;

  for (const auto& service : services.value()) {
    if (!service.startsWith(kMprisPrefix)) continue;

    const auto* player = findPlayer(players, getPlayerNames(bus, service));
    if (!player) continue;

    const auto properties = getPlayerProperties(bus, service);
    if (!properties) continue;

    auto media = parseMedia(*properties);
    if (media.state == anisthesia::MediaState::Stopped) continue;
    if (media.information.empty()) continue;

    windows.push_back({
        .player = *player,
        .id = service.toStdString(),
        .media = std::move(media),
    });
  }

  return !windows.empty();
}

bool isPlayerFocused(const std::string&) {
  // There is no generic way to tell which window has focus on Wayland.
  return true;
}

}  // namespace track::media::platform
