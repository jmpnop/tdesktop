// This file is part of Telegram Desktop MCP integration.
//
// For license and copyright information please follow this link:
// https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL

#include "mcp/mcp_host_journal.h"

#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QtEndian>

#include <algorithm>

namespace MCP::Host {
namespace {

constexpr auto kSegmentSuffix = ".seg";
constexpr auto kLengthSize = int64(sizeof(quint32));
constexpr auto kMaxRecord = 16 * 1024 * 1024;

[[nodiscard]] QString SegmentName(int64 firstSeq) {
	return u"%1%2"_q.arg(firstSeq, 16, 16, QChar('0')).arg(kSegmentSuffix);
}

[[nodiscard]] std::optional<quint32> ReadLength(QFile &file) {
	char bytes[kLengthSize];
	if (file.read(bytes, kLengthSize) != kLengthSize) {
		return std::nullopt;
	}
	return qFromLittleEndian<quint32>(bytes);
}

} // namespace

bool JournaledKind(const QString &kind) {
	return (kind == u"newMessage"_q)
		|| (kind == u"edit"_q)
		|| (kind == u"delete"_q)
		|| (kind == u"removed"_q)
		|| (kind == u"mediaExpiring"_q)
		|| (kind == u"joinRequests"_q);
}

QJsonObject TaggedEvent(
		QJsonObject event,
		const QString &account,
		const QString &accountId) {
	event["account"] = account.isEmpty()
		? QJsonValue(QJsonValue::Null)
		: QJsonValue(account);
	event["account_id"] = accountId.isEmpty()
		? QJsonValue(QJsonValue::Null)
		: QJsonValue(accountId);
	return event;
}

Journal::Journal(
	QString directory,
	JournalCipher cipher,
	JournalLimits limits,
	Fn<int64()> now)
: _directory(std::move(directory))
, _cipher(std::move(cipher))
, _limits(limits)
, _now(now ? std::move(now) : Fn<int64()>([] {
	return int64(QDateTime::currentSecsSinceEpoch());
})) {
	load();
}

Journal::~Journal() = default;

QString Journal::segmentPath(int64 firstSeq) const {
	return _directory + '/' + SegmentName(firstSeq);
}

QString Journal::ackPath() const {
	return _directory + u"/acked"_q;
}

void Journal::load() {
	QDir().mkpath(_directory);
	const auto names = QDir(_directory).entryList(
		{ u"*"_q + kSegmentSuffix },
		QDir::Files,
		QDir::Name);
	for (const auto &name : names) {
		auto ok = false;
		const auto first = name.chopped(4).toLongLong(&ok, 16);
		if (!ok || first <= 0) {
			continue;
		}
		auto file = QFile(_directory + '/' + name);
		if (!file.open(QIODevice::ReadWrite)) {
			continue;
		}
		auto segment = Segment{ .firstSeq = first };
		auto offset = int64(0);
		while (const auto length = ReadLength(file)) {
			const auto end = offset + kLengthSize + *length;
			if (*length > kMaxRecord || end > file.size()) {
				break;
			}
			segment.offsets.push_back(offset);
			offset = end;
			file.seek(offset);
		}
		if (offset < file.size()) {
			file.resize(offset);
		}
		segment.size = offset;
		if (!segment.offsets.empty()) {
			_segments.push_back(std::move(segment));
		} else {
			file.remove();
		}
	}
	if (!_segments.empty()) {
		_nextSeq = _segments.back().lastSeq() + 1;
	}
	auto acked = QFile(ackPath());
	if (acked.open(QIODevice::ReadOnly)) {
		_acked = acked.readAll().trimmed().toLongLong();
	}
	_nextSeq = std::max(_nextSeq, _acked + 1);
}

int64 Journal::append(const QJsonObject &event) {
	const auto seq = _nextSeq;
	const auto sealed = _cipher.encrypt(
		QJsonDocument(event).toJson(QJsonDocument::Compact));
	if (sealed.isEmpty() || sealed.size() > kMaxRecord) {
		return 0;
	}
	if (_segments.empty()
		|| int(_segments.back().offsets.size()) >= _limits.segmentEntries
		|| _segments.back().lastSeq() + 1 != seq) {
		_writing = nullptr;
		_segments.push_back(Segment{ .firstSeq = seq });
	}
	auto &segment = _segments.back();
	if (!_writing) {
		_writing = std::make_unique<QFile>(segmentPath(segment.firstSeq));
		if (!_writing->open(QIODevice::WriteOnly | QIODevice::Append)) {
			_writing = nullptr;
			if (segment.offsets.empty()) {
				_segments.pop_back();
			}
			return 0;
		}
	}
	char length[kLengthSize];
	qToLittleEndian<quint32>(quint32(sealed.size()), length);
	const auto written = _writing->write(length, kLengthSize)
		+ _writing->write(sealed);
	if (written != kLengthSize + sealed.size() || !_writing->flush()) {
		_writing = nullptr;
		if (segment.offsets.empty()) {
			QFile::remove(segmentPath(segment.firstSeq));
			_segments.pop_back();
		} else {
			QFile(segmentPath(segment.firstSeq)).resize(segment.size);
		}
		return 0;
	}
	segment.offsets.push_back(segment.size);
	segment.size += written;
	++_nextSeq;
	prune();
	return seq;
}

void Journal::prune() {
	const auto stale = _now() - _limits.maxAgeSeconds;
	while (_segments.size() > 1) {
		const auto &oldest = _segments.front();
		const auto modified = QFileInfo(segmentPath(oldest.firstSeq))
			.lastModified()
			.toSecsSinceEpoch();
		if (entries() > _limits.maxEntries
			|| bytes() > _limits.maxBytes
			|| modified < stale) {
			dropOldest();
		} else {
			break;
		}
	}
}

void Journal::dropOldest() {
	QFile::remove(segmentPath(_segments.front().firstSeq));
	_segments.erase(_segments.begin());
}

std::vector<JournalItem> Journal::read(int64 after, int limit) const {
	auto result = std::vector<JournalItem>();
	auto next = after + 1;
	const auto lost = [&](int64 to) {
		if (!result.empty()
			&& result.back().gapTo
			&& result.back().gapTo + 1 == next) {
			result.back().gapTo = to;
		} else {
			result.push_back({ .seq = next, .gapTo = to });
		}
		next = to + 1;
	};
	for (const auto &segment : _segments) {
		if (int(result.size()) >= limit) {
			break;
		} else if (segment.lastSeq() < next) {
			continue;
		} else if (next < segment.firstSeq) {
			lost(segment.firstSeq - 1);
		}
		auto file = QFile(segmentPath(segment.firstSeq));
		const auto opened = file.open(QIODevice::ReadOnly);
		for (auto seq = next; seq <= segment.lastSeq(); ++seq) {
			if (int(result.size()) >= limit) {
				return result;
			}
			const auto index = std::size_t(seq - segment.firstSeq);
			auto event = std::optional<QJsonObject>();
			if (opened && file.seek(segment.offsets[index])) {
				if (const auto length = ReadLength(file)) {
					const auto plain = _cipher.decrypt(file.read(*length));
					auto error = QJsonParseError();
					const auto document = plain
						? QJsonDocument::fromJson(*plain, &error)
						: QJsonDocument();
					if (plain && error.error == QJsonParseError::NoError) {
						event = document.object();
					}
				}
			}
			if (event) {
				result.push_back({ .seq = seq, .event = std::move(*event) });
				next = seq + 1;
			} else {
				lost(seq);
			}
		}
	}
	if (_segments.empty() && next <= headSeq() && int(result.size()) < limit) {
		lost(headSeq());
	}
	return result;
}

int64 Journal::headSeq() const {
	return _nextSeq - 1;
}

int64 Journal::tailSeq() const {
	return _segments.empty() ? _nextSeq : _segments.front().firstSeq;
}

int Journal::entries() const {
	auto result = 0;
	for (const auto &segment : _segments) {
		result += int(segment.offsets.size());
	}
	return result;
}

int64 Journal::bytes() const {
	auto result = int64(0);
	for (const auto &segment : _segments) {
		result += segment.size;
	}
	return result;
}

int64 Journal::acked() const {
	return _acked;
}

void Journal::ack(int64 seq) {
	_acked = std::clamp(seq, int64(0), headSeq());
	auto file = QFile(ackPath());
	if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		file.write(QByteArray::number(_acked));
	}
}

void Journal::destroy() {
	_writing = nullptr;
	_segments.clear();
	QDir(_directory).removeRecursively();
}

} // namespace MCP::Host
