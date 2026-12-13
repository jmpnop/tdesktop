// This file is part of Telegram Desktop MCP integration.
//
// For license and copyright information please follow this link:
// https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL

#pragma once

#include <QtCore/QJsonObject>
#include <QtCore/QHash>
#include <QtCore/QString>

#include "base/basic_types.h"
#include "base/flat_map.h"
#include "base/flat_set.h"
#include "base/timer.h"
#include "base/weak_ptr.h"
#include "data/data_peer_id.h"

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
class Account;
class Session;
} // namespace Main

namespace Wallet {
class TonConnectBotRequest;
} // namespace Wallet

namespace MCP {
namespace Host {
class Journal;
} // namespace Host

struct VaultWithdraw;

struct ServerDialogs {
	base::weak_ptr<Main::Session> session;
	bool running = false;
	bool complete = false;
	crl::time checked = 0;
	TimeId floodUntil = 0;
	std::vector<Fn<void()>> waiters;
	int folder = 0;
	int pages = 0;
	TimeId offsetDate = 0;
	MsgId offsetId = 0;
	PeerData *offsetPeer = nullptr;
};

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
		base::flat_set<QString> kinds;
		std::deque<std::pair<int64, QJsonObject>> queue;
		int64 nextSeq = 1;
		int dropped = 0;
		Fn<void(QJsonObject)> waiter;
		std::shared_ptr<base::Timer> timer;
		bool allAccounts = false;
		bool journal = false;
		base::flat_map<QString, int64> positions;
		base::flat_map<QString, int64> replayTill;
	};

	struct AccountEvents {
		not_null<Main::Account*> account;
		Main::Session *session = nullptr;
		QString id;
		std::unique_ptr<Host::Journal> journal;
		base::flat_map<PeerId, std::pair<int, int>> unread;
		rpl::lifetime sessionLifetime;
		rpl::lifetime lifetime;
	};

	[[nodiscard]] QJsonObject whoami() const;
	[[nodiscard]] QJsonObject state() const;
	[[nodiscard]] QJsonObject accounts() const;
	[[nodiscard]] QJsonObject switchAccount(const QJsonObject &params);
	void invoke(const QJsonObject &params, Fn<void(QJsonObject)> reply);
	void waitOnline(const QJsonObject &params, Fn<void(QJsonObject)> reply);
	void modelDialogs(
		const QJsonObject &params,
		Fn<void(QJsonObject)> reply) const;
	[[nodiscard]] QJsonObject modelHistory(const QJsonObject &params) const;
	void modelPeer(
		const QJsonObject &params,
		Fn<void(QJsonObject)> reply) const;
	[[nodiscard]] QJsonObject modelMessage(const QJsonObject &params) const;
	void serverDialogsLookup(
		not_null<Main::Session*> session,
		PeerId id,
		Fn<void(QJsonObject)> reply) const;
	void withItem(
		const QJsonObject &params,
		Fn<void(QJsonObject)> reply,
		Fn<void(not_null<HistoryItem*>)> done);
	[[nodiscard]] QJsonObject filesDownload(
		not_null<HistoryItem*> item,
		const QJsonObject &params,
		const void *client);
	void filesUpload(const QJsonObject &params, Fn<void(QJsonObject)> reply);
	[[nodiscard]] QJsonObject filesCancel(
		const QJsonObject &params,
		const void *client);
	[[nodiscard]] QJsonObject filesPath(not_null<HistoryItem*> item) const;
	void filesThumb(
		not_null<HistoryItem*> item,
		const QJsonObject &params,
		Fn<void(QJsonObject)> reply);
	void checkDownloads();
	[[nodiscard]] QJsonObject settingsCall(
		const QString &action,
		const QJsonObject &params);
	[[nodiscard]] QJsonObject vaultAddresses() const;
	void vaultRequest(
		const QJsonObject &params,
		bool signs,
		Fn<void(QJsonObject)> reply);
	void vaultWithdraw(
		const QJsonObject &params,
		bool gift,
		Fn<void(QJsonObject)> reply);
	[[nodiscard]] QJsonObject vaultCancel();
	void startEvents();
	void bindAccounts();
	void bindSession(not_null<AccountEvents*> entry, Main::Session *session);
	void record(not_null<AccountEvents*> entry, QJsonObject event);
	[[nodiscard]] bool inScope(
		const Subscription &subscription,
		const QJsonObject &event) const;
	[[nodiscard]] bool journalPending(const Subscription &subscription) const;
	[[nodiscard]] QJsonObject eventsAck(const QJsonObject &params);
	[[nodiscard]] QJsonObject eventsJournal() const;
	[[nodiscard]] QJsonObject subscribe(
		const QJsonObject &params,
		const void *client);
	void poll(
		const QJsonObject &params,
		const void *client,
		Fn<void(QJsonObject)> reply);
	[[nodiscard]] QJsonObject unsubscribe(
		const QJsonObject &params,
		const void *client);
	void deliver(const QString &id);
	void push(QJsonObject event);

	struct Download {
		QString job;
		QString path;
		const void *client = nullptr;
		QString account;
		QString accountId;
		DocumentData *document = nullptr;
		std::shared_ptr<Data::PhotoMedia> photo;
		Main::Session *session = nullptr;
		int64 reported = -1;
	};

	Server *_server = nullptr;
	std::vector<std::unique_ptr<Download>> _downloads;
	base::Timer _downloadTimer;
	// Where host.files.download saved each photo, by account and photo id:
	// unlike a document, a photo keeps no saved location in the client.
	base::flat_map<std::pair<QString, uint64>, QString> _savedPhotos;
	mutable std::shared_ptr<ServerDialogs> _serverDialogs;
	QHash<QString, Subscription> _subscriptions;
	QString _lastAccount;
	QString _activeAccountId;
	std::vector<std::unique_ptr<AccountEvents>> _accounts;
	bool _accountsBound = false;
	std::unique_ptr<Wallet::TonConnectBotRequest> _vault;
	std::unique_ptr<Wallet::TonConnectBotRequest> _vaultReleased;
	Fn<void(QJsonObject)> _vaultReply;
	std::shared_ptr<VaultWithdraw> _withdraw;
	rpl::lifetime _lifetime;

};

} // namespace MCP
