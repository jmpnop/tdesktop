// This file is part of Telegram Desktop MCP integration.
//
// For license and copyright information please follow this link:
// https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL

#pragma once

#include <QtCore/QJsonObject>
#include <QtCore/QHash>
#include <QtCore/QString>

#include "base/basic_types.h"
#include "base/timer.h"

#include <deque>
#include <memory>
#include <vector>
#include <rpl/lifetime.h>

class DocumentData;
class HistoryItem;

namespace Data {
class PhotoMedia;
} // namespace Data

namespace Main {
class Session;
} // namespace Main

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
	void waitOnline(const QJsonObject &params, Fn<void(QJsonObject)> reply);
	[[nodiscard]] QJsonObject modelDialogs(const QJsonObject &params) const;
	[[nodiscard]] QJsonObject modelHistory(const QJsonObject &params) const;
	[[nodiscard]] QJsonObject modelPeer(const QJsonObject &params) const;
	[[nodiscard]] QJsonObject modelMessage(const QJsonObject &params) const;
	[[nodiscard]] static HistoryItem *ResolveItem(const QJsonObject &params);
	[[nodiscard]] QJsonObject filesDownload(const QJsonObject &params);
	[[nodiscard]] QJsonObject filesPath(const QJsonObject &params) const;
	void filesThumb(const QJsonObject &params, Fn<void(QJsonObject)> reply);
	void checkDownloads();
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

	struct Download {
		QString job;
		QString path;
		DocumentData *document = nullptr;
		std::shared_ptr<Data::PhotoMedia> photo;
		Main::Session *session = nullptr;
		int64 reported = -1;
	};

	Server *_server = nullptr;
	std::vector<std::unique_ptr<Download>> _downloads;
	base::Timer _downloadTimer;
	QHash<QString, Subscription> _subscriptions;
	QString _lastAccount;
	rpl::lifetime _lifetime;

};

} // namespace MCP
