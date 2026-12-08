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

#include "base/rss.hpp"

#include <QFile>
#include <QTest>
#include <string>

namespace {

std::string readFile(const char* name) {
  QFile file{QString{TAIGA_TEST_DATA_DIR "/rss/"} + QString::fromLatin1(name)};
  if (!file.open(QIODevice::ReadOnly)) return {};
  return file.readAll().toStdString();
}

}  // namespace

class RssTest : public QObject {
  Q_OBJECT

private slots:
  void items() {
    const auto feed = rss::parse(readFile("items.xml"));
    if (!feed) QFAIL("Not parsed");

    QCOMPARE(feed->channel.title, "Feed");
    QCOMPARE(feed->channel.link, "https://example.com/");
    QCOMPARE(feed->channel.description, "Description");
    QCOMPARE(feed->items.size(), 2);

    const auto& item = feed->items.front();
    QCOMPARE(item.title, "First & Second");
    QCOMPARE(item.link, "https://example.com/download/1.torrent");
    QCOMPARE(item.guid.isPermalink, false);
    QCOMPARE(item.guid.value, "abc");
    QCOMPARE(item.pubDate, "Tue, 08 Dec 2026 00:34:32 -0000");
    QCOMPARE(item.category.domain, "https://example.com/c");
    QCOMPARE(item.category.value, "Anime");
    QCOMPARE(item.enclosure.url, "magnet:?xt=urn:btih:abc");
    QCOMPARE(item.enclosure.length, "1024");
    QCOMPARE(item.namespaceElements.at("nyaa:size"), "1.5 GiB");
    QCOMPARE(item.description, "<a href=\"https://example.com/view/1\">Info</a>");

    QCOMPARE(feed->items.back().description, "Only a description");
    QVERIFY(feed->items.back().guid.isPermalink);
  }

  void emptyChannel() {
    const auto feed = rss::parse("<rss version=\"2.0\"><channel></channel></rss>");
    if (!feed) QFAIL("Not parsed");
    QVERIFY(feed->items.empty());
  }

  void invalid_data() {
    QTest::addColumn<QByteArray>("data");

    QTest::newRow("empty") << QByteArray{};
    QTest::newRow("html") << QByteArray{"<!DOCTYPE html><html><body>Captcha</body></html>"};
    QTest::newRow("truncated") << QByteArray{"<rss><channel><item><title>A</title>"};
  }

  void invalid() {
    QFETCH(const QByteArray, data);
    QVERIFY(!rss::parse(data.toStdString()));
  }
};

QTEST_GUILESS_MAIN(RssTest)
#include "rss_test.moc"
