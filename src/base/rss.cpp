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

#include "rss.hpp"

#include <QByteArray>
#include <QXmlStreamReader>
#include <utility>

namespace rss {

namespace {

std::string readText(QXmlStreamReader& xml) {
  return xml.readElementText(QXmlStreamReader::IncludeChildElements).trimmed().toStdString();
}

std::string attribute(const QXmlStreamReader& xml, QAnyStringView name) {
  return xml.attributes().value(name).toString().toStdString();
}

Item readItem(QXmlStreamReader& xml) {
  Item item;

  while (xml.readNextStartElement()) {
    const auto name = xml.name();

    if (!xml.prefix().isEmpty()) {
      const auto key = xml.qualifiedName().toString().toStdString();
      item.namespaceElements[key] = readText(xml);
    } else if (name == u"title") {
      item.title = readText(xml);
    } else if (name == u"link") {
      item.link = readText(xml);
    } else if (name == u"description") {
      item.description = readText(xml);
    } else if (name == u"author") {
      item.author = readText(xml);
    } else if (name == u"comments") {
      item.comments = readText(xml);
    } else if (name == u"pubDate") {
      item.pubDate = readText(xml);
    } else if (name == u"category") {
      item.category.domain = attribute(xml, u"domain");
      item.category.value = readText(xml);
    } else if (name == u"enclosure") {
      item.enclosure.url = attribute(xml, u"url");
      item.enclosure.length = attribute(xml, u"length");
      item.enclosure.type = attribute(xml, u"type");
      xml.skipCurrentElement();
    } else if (name == u"guid") {
      item.guid.isPermalink = xml.attributes().value(u"isPermaLink") != u"false";
      item.guid.value = readText(xml);
    } else if (name == u"source") {
      item.source.url = attribute(xml, u"url");
      item.source.name = readText(xml);
    } else {
      xml.skipCurrentElement();
    }
  }

  return item;
}

}  // namespace

std::optional<Feed> parse(std::string_view data) {
  QXmlStreamReader xml{QByteArray{data.data(), static_cast<qsizetype>(data.size())}};

  if (!xml.readNextStartElement() || xml.name() != u"rss") return std::nullopt;

  Feed feed;

  while (xml.readNextStartElement()) {
    if (xml.name() != u"channel") {
      xml.skipCurrentElement();
      continue;
    }
    while (xml.readNextStartElement()) {
      // Namespaced elements (e.g. `atom:link`) aren't part of RSS
      const auto name = xml.prefix().isEmpty() ? xml.name() : QStringView{};
      if (name == u"title") {
        feed.channel.title = readText(xml);
      } else if (name == u"link") {
        feed.channel.link = readText(xml);
      } else if (name == u"description") {
        feed.channel.description = readText(xml);
      } else if (name == u"item") {
        auto item = readItem(xml);
        if (item.title.empty() && item.description.empty()) continue;
        feed.items.push_back(std::move(item));
      } else {
        xml.skipCurrentElement();
      }
    }
  }

  if (xml.hasError()) return std::nullopt;

  return feed;
}

}  // namespace rss
