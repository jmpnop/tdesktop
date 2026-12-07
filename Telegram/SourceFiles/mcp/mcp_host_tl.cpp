// This file is part of Telegram Desktop MCP integration.
//
// For license and copyright information please follow this link:
// https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL

#include "mcp/mcp_host_tl.h"

#include <QtCore/QHash>
#include <QtCore/QJsonArray>
#include <QtCore/QtEndian>

#include <cstdlib>
#include <cstring>

namespace MCP::HostTl {
namespace {

constexpr auto kVectorId = 0x1cb5c415U;
constexpr auto kBoolTrue = 0x997275b5U;
constexpr auto kBoolFalse = 0xbc799737U;
constexpr auto kMaxDepth = 64;
constexpr auto kMaxSafeInteger = 9007199254740991LL;

struct Index {
	QHash<uint32, const Combinator*> byId;
	QHash<QString, const Combinator*> byName;
	QHash<QString, const Combinator*> soleOfType;
	QHash<QString, int> countOfType;
};

const Index &Scheme() {
	static const auto result = [] {
		auto index = Index();
		for (auto i = 0; i != kCombinatorsCount; ++i) {
			const auto &c = kCombinators[i];
			const auto name = QString::fromLatin1(c.name);
			index.byName.insert(
				c.function ? name : (u"type:"_q + name),
				&c);
			if (!c.function) {
				index.byId.insert(c.id, &c);
				const auto type = QString::fromLatin1(c.type);
				++index.countOfType[type];
				index.soleOfType.insert(type, &c);
			}
		}
		return index;
	}();
	return result;
}

const Combinator *FindConstructor(const QString &name) {
	return Scheme().byName.value(u"type:"_q + name);
}

QString Inner(const QString &type, int prefix) {
	return type.mid(prefix, type.size() - prefix - 1);
}

bool IsBareName(const QString &type) {
	const auto dot = type.lastIndexOf('.');
	const auto first = type.at(dot + 1);
	return first.isLower();
}

class Writer final {
public:
	QByteArray data;
	QString error;

	bool write(const QJsonValue &value, const QString &type, const QString &path, int depth);
	bool writeObject(const QJsonObject &object, const Combinator &c, const QString &path, int depth);

private:
	bool fail(const QString &path, const QString &what) {
		if (error.isEmpty()) {
			error = path + u": "_q + what;
		}
		return false;
	}
	void putInt(uint32 value) {
		const auto le = qToLittleEndian(value);
		data.append(reinterpret_cast<const char*>(&le), 4);
	}
	void putLong(quint64 value) {
		const auto le = qToLittleEndian(value);
		data.append(reinterpret_cast<const char*>(&le), 8);
	}
	void putBytes(const QByteArray &bytes) {
		const auto size = bytes.size();
		if (size < 254) {
			data.append(char(size));
		} else {
			data.append(char(254));
			data.append(char(size & 0xFF));
			data.append(char((size >> 8) & 0xFF));
			data.append(char((size >> 16) & 0xFF));
		}
		data.append(bytes);
		while (data.size() % 4) {
			data.append(char(0));
		}
	}

};

bool Writer::write(
		const QJsonValue &value,
		const QString &type,
		const QString &path,
		int depth) {
	if (depth > kMaxDepth) {
		return fail(path, u"nested too deep"_q);
	} else if (type == u"int"_q) {
		const auto number = value.isString()
			? value.toString().toLongLong()
			: qint64(value.toDouble());
		if (!value.isDouble() && !value.isString()) {
			return fail(path, u"expected int"_q);
		}
		putInt(uint32(qint32(number)));
		return true;
	} else if (type == u"long"_q) {
		auto ok = value.isString();
		auto number = qint64();
		if (ok) {
			number = value.toString().trimmed().toLongLong(&ok);
		} else if (value.isDouble()) {
			const auto d = value.toDouble();
			ok = (d == double(qint64(d)))
				&& std::abs(qint64(d)) <= kMaxSafeInteger;
			number = qint64(d);
		}
		if (!ok) {
			return fail(path, u"expected long as a decimal string"_q);
		}
		putLong(quint64(number));
		return true;
	} else if (type == u"double"_q) {
		if (!value.isDouble()) {
			return fail(path, u"expected double"_q);
		}
		auto d = value.toDouble();
		auto bits = quint64();
		std::memcpy(&bits, &d, sizeof(bits));
		putLong(bits);
		return true;
	} else if (type == u"string"_q) {
		if (!value.isString()) {
			return fail(path, u"expected string"_q);
		}
		putBytes(value.toString().toUtf8());
		return true;
	} else if (type == u"bytes"_q) {
		if (!value.isString()) {
			return fail(path, u"expected base64 bytes"_q);
		}
		putBytes(QByteArray::fromBase64(value.toString().toLatin1()));
		return true;
	} else if (type == u"int128"_q || type == u"int256"_q) {
		const auto size = (type == u"int128"_q) ? 16 : 32;
		const auto bytes = QByteArray::fromBase64(
			value.toString().toLatin1());
		if (bytes.size() != size) {
			return fail(path, u"expected %1 base64 bytes"_q.arg(size));
		}
		data.append(bytes);
		return true;
	} else if (type == u"Bool"_q) {
		if (!value.isBool()) {
			return fail(path, u"expected bool"_q);
		}
		putInt(value.toBool() ? kBoolTrue : kBoolFalse);
		return true;
	} else if (type.startsWith(u"Vector<"_q) || type.startsWith(u"vector<"_q)) {
		if (!value.isArray()) {
			return fail(path, u"expected array"_q);
		}
		if (type.at(0) == 'V') {
			putInt(kVectorId);
		}
		const auto inner = Inner(type, 7);
		const auto array = value.toArray();
		putInt(uint32(array.size()));
		for (auto i = 0; i != array.size(); ++i) {
			const auto item = path + '[' + QString::number(i) + ']';
			if (!write(array[i], inner, item, depth + 1)) {
				return false;
			}
		}
		return true;
	} else if (type.startsWith('!') || type == u"X"_q) {
		return fail(path, u"generic wrappers are not supported"_q);
	} else if (!value.isObject()) {
		return fail(path, u"expected a %1 object with \"_\""_q.arg(type));
	}
	const auto object = value.toObject();
	if (type.startsWith('%') || IsBareName(type)) {
		const auto bare = type.startsWith('%') ? type.mid(1) : type;
		const auto c = IsBareName(bare)
			? FindConstructor(bare)
			: (Scheme().countOfType.value(bare) == 1
				? Scheme().soleOfType.value(bare)
				: nullptr);
		if (!c) {
			return fail(path, u"unknown bare type %1"_q.arg(type));
		}
		return writeObject(object, *c, path, depth);
	}
	const auto name = object.value(u"_"_q).toString();
	const auto c = FindConstructor(name);
	if (!c) {
		return fail(path, u"unknown constructor \"%1\""_q.arg(name));
	} else if (QString::fromLatin1(c->type) != type) {
		return fail(path, u"%1 is not a %2"_q.arg(name, type));
	}
	putInt(c->id);
	return writeObject(object, *c, path, depth);
}

bool Writer::writeObject(
		const QJsonObject &object,
		const Combinator &c,
		const QString &path,
		int depth) {
	const auto fields = &kFields[c.first];
	for (auto i = object.begin(); i != object.end(); ++i) {
		if (i.key() == u"_"_q) {
			continue;
		}
		auto known = false;
		for (auto f = 0; f != c.count; ++f) {
			if (i.key() == QLatin1String(fields[f].name)) {
				known = (QLatin1String(fields[f].type) != u"#"_q);
			}
		}
		if (!known) {
			const auto where = path.isEmpty()
				? i.key()
				: (path + '.' + i.key());
			return fail(where, u"unknown field of %1"_q.arg(
				QString::fromLatin1(c.name)));
		}
	}
	const auto present = [&](const Field &field) {
		const auto value = object.value(QLatin1String(field.name));
		if (value.isUndefined() || value.isNull()) {
			return false;
		}
		return (QLatin1String(field.type) != u"true"_q) || value.toBool();
	};
	for (auto f = 0; f != c.count; ++f) {
		const auto &field = fields[f];
		const auto name = QString::fromLatin1(field.name);
		const auto type = QString::fromLatin1(field.type);
		const auto where = path.isEmpty() ? name : (path + '.' + name);
		if (type == u"#"_q) {
			auto flags = uint32();
			for (auto g = 0; g != c.count; ++g) {
				if (QLatin1String(fields[g].flag) == name
					&& present(fields[g])) {
					flags |= (1U << fields[g].bit);
				}
			}
			putInt(flags);
			continue;
		} else if (field.bit >= 0) {
			if (!present(field) || type == u"true"_q) {
				continue;
			}
		} else if (!object.contains(name)) {
			return fail(where, u"required field is missing"_q);
		}
		if (!write(object.value(name), type, where, depth + 1)) {
			return false;
		}
	}
	return true;
}

class Reader final {
public:
	Reader(const QByteArray &data) : _data(data) {
	}

	QString error;

	QJsonValue read(const QString &type, int depth);
	[[nodiscard]] bool atEnd() const {
		return _offset == _data.size();
	}

private:
	QJsonValue fail(const QString &what) {
		if (error.isEmpty()) {
			error = what;
		}
		return QJsonValue();
	}
	bool need(int bytes) {
		if (_offset + bytes > _data.size()) {
			fail(u"response ended early"_q);
			return false;
		}
		return true;
	}
	uint32 getInt() {
		if (!need(4)) {
			return 0;
		}
		const auto result = qFromLittleEndian<quint32>(
			_data.constData() + _offset);
		_offset += 4;
		return result;
	}
	quint64 getLong() {
		if (!need(8)) {
			return 0;
		}
		const auto result = qFromLittleEndian<quint64>(
			_data.constData() + _offset);
		_offset += 8;
		return result;
	}
	QByteArray getBytes() {
		if (!need(1)) {
			return {};
		}
		auto size = int(uchar(_data.at(_offset)));
		auto header = 1;
		if (size == 254) {
			if (!need(4)) {
				return {};
			}
			size = int(uchar(_data.at(_offset + 1)))
				| (int(uchar(_data.at(_offset + 2))) << 8)
				| (int(uchar(_data.at(_offset + 3))) << 16);
			header = 4;
		}
		const auto padded = ((header + size + 3) / 4) * 4;
		if (!need(padded)) {
			return {};
		}
		const auto result = _data.mid(_offset + header, size);
		_offset += padded;
		return result;
	}
	QJsonValue readObject(const Combinator &c, int depth);

	const QByteArray &_data;
	int _offset = 0;

};

QJsonValue Reader::read(const QString &type, int depth) {
	if (depth > kMaxDepth) {
		return fail(u"response nested too deep"_q);
	} else if (!error.isEmpty()) {
		return QJsonValue();
	} else if (type == u"int"_q) {
		return qint32(getInt());
	} else if (type == u"long"_q) {
		return QString::number(qint64(getLong()));
	} else if (type == u"double"_q) {
		const auto bits = getLong();
		auto d = 0.;
		std::memcpy(&d, &bits, sizeof(d));
		return d;
	} else if (type == u"string"_q) {
		return QString::fromUtf8(getBytes());
	} else if (type == u"bytes"_q) {
		return QString::fromLatin1(getBytes().toBase64());
	} else if (type == u"int128"_q || type == u"int256"_q) {
		const auto size = (type == u"int128"_q) ? 16 : 32;
		if (!need(size)) {
			return QJsonValue();
		}
		const auto bytes = _data.mid(_offset, size);
		_offset += size;
		return QString::fromLatin1(bytes.toBase64());
	} else if (type == u"Bool"_q) {
		const auto id = getInt();
		if (id != kBoolTrue && id != kBoolFalse) {
			return fail(u"expected Bool, got 0x%1"_q.arg(id, 8, 16, QChar('0')));
		}
		return (id == kBoolTrue);
	} else if (type.startsWith(u"Vector<"_q) || type.startsWith(u"vector<"_q)) {
		if (type.at(0) == 'V' && getInt() != kVectorId) {
			return fail(u"expected a vector"_q);
		}
		const auto count = getInt();
		if (!error.isEmpty() || count > uint32(_data.size())) {
			return fail(u"bad vector length"_q);
		}
		const auto inner = Inner(type, 7);
		auto array = QJsonArray();
		for (auto i = uint32(); i != count && error.isEmpty(); ++i) {
			array.append(read(inner, depth + 1));
		}
		return array;
	} else if (type.startsWith('%') || IsBareName(type)) {
		const auto bare = type.startsWith('%') ? type.mid(1) : type;
		const auto c = IsBareName(bare)
			? FindConstructor(bare)
			: (Scheme().countOfType.value(bare) == 1
				? Scheme().soleOfType.value(bare)
				: nullptr);
		return c ? readObject(*c, depth) : fail(u"unknown bare "_q + type);
	}
	const auto id = getInt();
	const auto c = Scheme().byId.value(id);
	if (!c) {
		return fail(u"unknown constructor 0x%1 for %2"_q.arg(
			QString::number(id, 16),
			type));
	}
	return readObject(*c, depth);
}

QJsonValue Reader::readObject(const Combinator &c, int depth) {
	auto result = QJsonObject{ { u"_"_q, QString::fromLatin1(c.name) } };
	auto flags = QHash<QString, uint32>();
	const auto fields = &kFields[c.first];
	for (auto f = 0; f != c.count && error.isEmpty(); ++f) {
		const auto &field = fields[f];
		const auto name = QString::fromLatin1(field.name);
		const auto type = QString::fromLatin1(field.type);
		if (type == u"#"_q) {
			flags.insert(name, getInt());
			continue;
		} else if (field.bit >= 0) {
			const auto set = flags.value(QString::fromLatin1(field.flag))
				& (1U << field.bit);
			if (!set) {
				continue;
			} else if (type == u"true"_q) {
				result.insert(name, true);
				continue;
			}
		}
		result.insert(name, read(type, depth + 1));
	}
	return result;
}

} // namespace

const Combinator *FindFunction(const QString &name) {
	return Scheme().byName.value(name);
}

Call EncodeCall(const Combinator &function, const QJsonObject &params) {
	auto writer = Writer();
	auto result = Call{ .resultType = QString::fromLatin1(function.type) };
	if (function.generic) {
		result.error = u"generic wrappers are not supported"_q;
		return result;
	}
	writer.data.reserve(256);
	const auto id = qToLittleEndian(function.id);
	writer.data.append(reinterpret_cast<const char*>(&id), 4);
	if (!writer.writeObject(params, function, QString(), 0)) {
		result.error = writer.error;
		return result;
	}
	result.data = std::move(writer.data);
	return result;
}

Decoded Decode(const QByteArray &data, const QString &type) {
	auto reader = Reader(data);
	auto value = reader.read(type, 0);
	if (reader.error.isEmpty() && !reader.atEnd()) {
		reader.error = u"trailing bytes after %1"_q.arg(type);
	}
	return reader.error.isEmpty()
		? Decoded{ .value = std::move(value) }
		: Decoded{ .error = reader.error };
}

} // namespace MCP::HostTl
