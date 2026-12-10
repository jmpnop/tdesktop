// This file is part of Telegram Desktop MCP integration.
//
// For license and copyright information please follow this link:
// https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL

#pragma once

#include "base/basic_types.h"

#include <QtCore/QFile>
#include <QtCore/QJsonObject>
#include <QtCore/QString>

#include <memory>
#include <optional>
#include <vector>

namespace MCP::Host {

struct JournalCipher {
	Fn<QByteArray(const QByteArray&)> encrypt;
	Fn<std::optional<QByteArray>(const QByteArray&)> decrypt;
};

struct JournalLimits {
	int segmentEntries = 1000;
	int maxEntries = 50'000;
	int64 maxBytes = 64 * 1024 * 1024;
	int64 maxAgeSeconds = 30 * 24 * 60 * 60;
};

struct JournalItem {
	int64 seq = 0;
	QJsonObject event;
	int64 gapTo = 0;
};

[[nodiscard]] bool JournaledKind(const QString &kind);
[[nodiscard]] QJsonObject TaggedEvent(
	QJsonObject event,
	const QString &account,
	const QString &accountId);

class Journal final {
public:
	Journal(
		QString directory,
		JournalCipher cipher,
		JournalLimits limits = {},
		Fn<int64()> now = nullptr);
	~Journal();

	int64 append(const QJsonObject &event);

	[[nodiscard]] std::vector<JournalItem> read(int64 after, int limit) const;

	[[nodiscard]] int64 headSeq() const;
	[[nodiscard]] int64 tailSeq() const;
	[[nodiscard]] int entries() const;
	[[nodiscard]] int64 bytes() const;

	[[nodiscard]] int64 acked() const;
	void ack(int64 seq);

	void destroy();

private:
	struct Segment {
		int64 firstSeq = 0;
		std::vector<int64> offsets;
		int64 size = 0;
		[[nodiscard]] int64 lastSeq() const {
			return firstSeq + int64(offsets.size()) - 1;
		}
	};

	void load();
	[[nodiscard]] QString segmentPath(int64 firstSeq) const;
	[[nodiscard]] QString ackPath() const;
	void prune();
	void dropOldest();

	const QString _directory;
	const JournalCipher _cipher;
	const JournalLimits _limits;
	const Fn<int64()> _now;
	std::vector<Segment> _segments;
	std::unique_ptr<QFile> _writing;
	int64 _nextSeq = 1;
	int64 _acked = 0;

};

} // namespace MCP::Host
