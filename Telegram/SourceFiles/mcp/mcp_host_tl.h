// This file is part of Telegram Desktop MCP integration.
//
// For license and copyright information please follow this link:
// https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL

#pragma once

#include "base/basic_types.h"

#include <QtCore/QByteArray>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonValue>
#include <QtCore/QString>

namespace MCP::HostTl {

struct Field {
	const char *name = nullptr;
	const char *type = nullptr;
	const char *flag = nullptr;
	int bit = -1;
};

struct Combinator {
	uint32 id = 0;
	const char *name = nullptr;
	const char *type = nullptr;
	bool function = false;
	bool generic = false;
	int first = 0;
	int count = 0;
};

extern const int kSchemeLayer;
extern const Field kFields[];
extern const Combinator kCombinators[];
extern const int kCombinatorsCount;

struct Call {
	QByteArray data;
	QString resultType;
	QString error;
};

[[nodiscard]] const Combinator *FindFunction(const QString &name);
[[nodiscard]] Call EncodeCall(
	const Combinator &function,
	const QJsonObject &params);

struct Decoded {
	QJsonValue value;
	QString error;
};

[[nodiscard]] Decoded Decode(const QByteArray &data, const QString &type);

} // namespace MCP::HostTl
