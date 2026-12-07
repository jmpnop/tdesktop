// This file is part of Telegram Desktop MCP integration.
//
// For license and copyright information please follow this link:
// https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL

#pragma once

#include <QtCore/QJsonObject>
#include <QtCore/QHash>
#include <QtCore/QString>

#include "base/basic_types.h"

#include <deque>
#include <rpl/lifetime.h>

namespace MCP {

class Server;

class HostApi final {
public:
	explicit HostApi(Server *server);
	~HostApi();

	[[nodiscard]] static bool Handles(const QString &method);

	void call(
		const QString &method,
		const QJsonObject &params,
		const void *client,
		Fn<void(QJsonObject)> reply);
	void dropClient(const void *client);

private:
	struct Subscription {
		const void *client = nullptr;
		QString kind;
		std::deque<QJsonObject> queue;
		int dropped = 0;
	};

	[[nodiscard]] QJsonObject whoami() const;
	[[nodiscard]] QJsonObject state() const;
	[[nodiscard]] QJsonObject accounts() const;
	[[nodiscard]] QJsonObject switchAccount(const QJsonObject &params);
	void invoke(const QJsonObject &params, Fn<void(QJsonObject)> reply);
	[[nodiscard]] QJsonObject subscribe(
		const QJsonObject &params,
		const void *client);
	[[nodiscard]] QJsonObject poll(
		const QJsonObject &params,
		const void *client);
	[[nodiscard]] QJsonObject unsubscribe(
		const QJsonObject &params,
		const void *client);
	void push(const QJsonObject &event);

	Server *_server = nullptr;
	QHash<QString, Subscription> _subscriptions;
	QString _lastAccount;
	rpl::lifetime _lifetime;

};

} // namespace MCP
