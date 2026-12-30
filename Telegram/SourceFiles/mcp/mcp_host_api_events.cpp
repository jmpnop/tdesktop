// This file is part of Telegram Desktop MCP integration.
//
// For license and copyright information please follow this link:
// https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL

#include "mcp/mcp_host_api.h"

#include "mcp/mcp_host_api_common.h"
#include "mcp/mcp_host_journal.h"
#include "mcp/mcp_host_notify.h"
#include "api/api_updates.h"
#include "core/application.h"
#include "main/main_account.h"
#include "main/main_domain.h"
#include "main/main_session.h"
#include "storage/storage_account.h"
#include "storage/details/storage_file_utilities.h"
#include "data/data_session.h"
#include "data/data_changes.h"
#include "data/data_channel.h"
#include "data/data_chat.h"
#include "data/data_document.h"
#include "data/data_media_types.h"
#include "data/data_photo.h"
#include "data/data_story.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/history_unread_things.h"

#include <QtCore/QDataStream>
#include <QtCore/QDateTime>
#include <QtCore/QJsonArray>
#include <QtCore/QUuid>

namespace MCP {
namespace {

using namespace Host;

constexpr auto kMaxQueuedEvents = 1000;
constexpr auto kMaxPollTimeout = 30000;
constexpr auto kMaxJournalPage = 500;

[[nodiscard]] const base::flat_set<QString> &Kinds() {
	static const auto result = base::flat_set<QString>{
		u"accountChanged"_q,
		u"downloadProgress"_q,
		u"newMessage"_q,
		u"edit"_q,
		u"delete"_q,
		u"removed"_q,
		u"mediaExpiring"_q,
		u"storyExpiring"_q,
		u"unreadChanged"_q,
		u"joinRequests"_q,
		u"accountAdded"_q,
		u"accountRemoved"_q,
		u"gap"_q,
		u"transcription"_q,
	};
	return result;
}

[[nodiscard]] QString RemovalReasonName(Data::ItemRemovalReason reason) {
	using Reason = Data::ItemRemovalReason;
	switch (reason) {
	case Reason::Own: return u"own"_q;
	case Reason::Revoked: return u"revoked"_q;
	case Reason::Expired: return u"expired"_q;
	case Reason::Cleared: return u"cleared"_q;
	case Reason::Range: return u"range"_q;
	case Reason::Local:
	case Reason::Unload: break;
	}
	return u"local"_q;
}

// Items that live outside a chat's history: their removal is not a deletion.
[[nodiscard]] bool OutsideHistory(not_null<const HistoryItem*> item) {
	return item->isScheduled()
		|| item->isBusinessShortcut()
		|| item->isWelcomeTemplate()
		|| item->isSavedMusicItem()
		|| item->isEphemeral()
		|| item->isSponsored()
		|| item->isAdminLogEntry();
}

[[nodiscard]] QJsonValue OrNull(const QString &value) {
	return value.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(value);
}

[[nodiscard]] std::optional<int64> SeqValue(const QJsonValue &value) {
	auto ok = false;
	const auto result = value.isString()
		? value.toString().toLongLong(&ok)
		: value.toVariant().toLongLong(&ok);
	return (ok && result >= 0) ? std::make_optional(result) : std::nullopt;
}

[[nodiscard]] QJsonObject MediaExpiring(not_null<HistoryItem*> item) {
	const auto media = item->media();
	const auto ttl = media ? media->ttlSeconds() : 0;
	const auto destroyAt = item->ttlDestroyAt();
	if (!ttl && !destroyAt) {
		return QJsonObject();
	}
	auto result = QJsonObject{
		{ "kind", u"mediaExpiring"_q },
		{ "peer", PeerString(item->history()->peer) },
		{ "msg_id", double(item->id.bare) },
		{ "expires_at", destroyAt
			? QJsonValue(double(destroyAt))
			: QJsonValue(QJsonValue::Null) },
		{ "message", MessageJson(item) },
	};
	if (ttl) {
		result["ttl_seconds"] = double(ttl);
		result["view_once"] = media->ttlSecondsSingleView();
	}
	return result;
}

[[nodiscard]] QJsonObject StoryExpiring(not_null<Data::Story*> story) {
	const auto media = story->photo()
		? u"photo"_q
		: story->document()
		? u"video"_q
		: u"other"_q;
	return QJsonObject{
		{ "kind", u"storyExpiring"_q },
		{ "peer", PeerString(story->peer()) },
		{ "story_id", double(story->id()) },
		{ "date", double(story->date()) },
		{ "expire_date", double(story->expires()) },
		{ "media", media },
		{ "in_profile", story->inProfile() },
		{ "protected", story->forbidsForward() },
		{ "out", story->out() },
	};
}

} // namespace

void HostApi::startEvents() {
	Core::App().domain().activeSessionValue(
	) | rpl::on_next([=](Main::Session *session) {
		const auto account = AccountName(session);
		_activeAccountId = AccountId(session);
		if (account == _lastAccount) {
			return;
		}
		const auto previous = std::exchange(_lastAccount, account);
		push(QJsonObject{
			{ "kind", u"accountChanged"_q },
			{ "account", OrNull(account) },
			{ "account_id", OrNull(_activeAccountId) },
			{ "previous", OrNull(previous) },
		});
	}, _lifetime);

	Core::App().domain().accountsChanges(
	) | rpl::on_next([=] {
		bindAccounts();
	}, _lifetime);
	bindAccounts();
	_accountsBound = true;
}

void HostApi::bindAccounts() {
	auto alive = base::flat_set<not_null<Main::Account*>>();
	for (const auto &[index, account] : Core::App().domain().accounts()) {
		alive.emplace(account.get());
	}
	for (auto i = _accounts.begin(); i != _accounts.end();) {
		if (!alive.contains((*i)->account)) {
			bindSession(i->get(), nullptr);
			i = _accounts.erase(i);
		} else {
			++i;
		}
	}
	for (const auto &account : alive) {
		const auto known = ranges::any_of(_accounts, [&](const auto &entry) {
			return entry->account == account;
		});
		if (known) {
			continue;
		}
		_accounts.push_back(std::make_unique<AccountEvents>(
			AccountEvents{ .account = account }));
		const auto entry = _accounts.back().get();
		account->sessionValue(
		) | rpl::on_next([=](Main::Session *session) {
			bindSession(entry, session);
		}, entry->lifetime);
	}
}

void HostApi::bindSession(
		not_null<AccountEvents*> entry,
		Main::Session *session) {
	if (entry->session == session) {
		return;
	}
	entry->sessionLifetime.destroy();
	entry->unread.clear();
	if (const auto was = std::exchange(entry->session, nullptr)) {
		const auto id = std::exchange(entry->id, QString());
		const auto name = AccountName(was);
		if (const auto journal = std::exchange(entry->journal, nullptr)) {
			if (!Core::Quitting()) {
				journal->destroy();
			}
		}
		for (auto &subscription : _subscriptions) {
			subscription.positions.remove(id);
		}
		if (_accountsBound && !Core::Quitting()) {
			push(QJsonObject{
				{ "kind", u"accountRemoved"_q },
				{ "account", OrNull(name) },
				{ "account_id", OrNull(id) },
			});
		}
	}
	if (!session) {
		return;
	}
	entry->session = session;
	entry->id = AccountId(session);
	const auto key = entry->account->local().peekLegacyLocalKey();
	entry->journal = std::make_unique<Host::Journal>(
		entry->account->local().basePath() + u"mcp_journal"_q,
		Host::JournalCipher{
			.encrypt = [=](const QByteArray &plain) {
				auto data = Storage::details::EncryptedDescriptor(
					sizeof(quint32) + plain.size());
				data.stream << plain;
				return Storage::details::PrepareEncrypted(data, key);
			},
			.decrypt = [=](const QByteArray &sealed)
			-> std::optional<QByteArray> {
				auto data = Storage::details::EncryptedDescriptor();
				if (!Storage::details::DecryptLocal(data, sealed, key)) {
					return std::nullopt;
				}
				auto plain = QByteArray();
				data.stream >> plain;
				if (data.stream.status() != QDataStream::Ok) {
					return std::nullopt;
				}
				return plain;
			},
		});
	for (auto &subscription : _subscriptions) {
		if (subscription.journal) {
			subscription.positions[entry->id] = entry->journal->headSeq();
		}
	}
	if (_accountsBound) {
		push(QJsonObject{
			{ "kind", u"accountAdded"_q },
			{ "account", AccountName(session) },
			{ "account_id", entry->id },
		});
	}
	using MessageFlag = Data::MessageUpdate::Flag;
	session->changes().messageUpdates(
		MessageFlag::NewAdded | MessageFlag::Edited
	) | rpl::on_next([=](const Data::MessageUpdate &update) {
		const auto item = update.item;
		const auto added = (update.flags & MessageFlag::NewAdded);
		// newMessage is for server messages only. An edit is reported for
		// every history item the client sees change, as the client's own
		// edit retention records it: service, pending and local items too,
		// marked in the message JSON.
		if (added ? !item->isRegular() : OutsideHistory(item)) {
			return;
		}
		auto event = QJsonObject{
			{ "kind", added ? u"newMessage"_q : u"edit"_q },
			{ "message", MessageJson(item) },
		};
		// An edit that lands in the same update as its message would
		// otherwise be lost inside newMessage.
		if (added && (update.flags & MessageFlag::Edited)) {
			event["edited"] = true;
		}
		record(entry, std::move(event));
		if (added) {
			if (auto expiring = MediaExpiring(item); !expiring.isEmpty()) {
				record(entry, std::move(expiring));
			}
		}
	}, entry->sessionLifetime);

	session->data().messagesDeleted(
	) | rpl::on_next([=](const std::vector<FullMsgId> &ids) {
		for (const auto &id : ids) {
			const auto item = id.peer
				? session->data().message(id)
				: nullptr;
			record(entry, QJsonObject{
				{ "kind", u"delete"_q },
				{ "peer", id.peer
					? QJsonValue(QString::number(id.peer.value))
					: QJsonValue(QJsonValue::Null) },
				{ "msg_id", double(id.msg.bare) },
				{ "message", item
					? QJsonValue(MessageJson(item))
					: QJsonValue(QJsonValue::Null) },
			});
		}
	}, entry->sessionLifetime);

	// itemRemoved() fires while the item is still readable.
	session->data().itemRemoved(
	) | rpl::on_next([=](not_null<const HistoryItem*> item) {
		const auto reason = Data::CurrentItemRemovalReason();
		if (reason == Data::ItemRemovalReason::Unload
			|| OutsideHistory(item)) {
			return;
		}
		const auto raw = const_cast<HistoryItem*>(item.get());
		record(entry, QJsonObject{
			{ "kind", u"removed"_q },
			{ "peer", PeerString(item->history()->peer) },
			{ "id", double(item->id.bare) },
			{ "reason", RemovalReasonName(reason) },
			{ "message", MessageJson(raw) },
		});
	}, entry->sessionLifetime);

	session->updates().transcriptionUpdates(
	) | rpl::on_next([=](const MTPUpdate &update) {
		update.match([&](const MTPDupdateTranscribedAudio &data) {
			record(entry, Host::TranscriptionEvent(
				QString::number(peerFromMTP(data.vpeer()).value),
				data));
		}, [&](const MTPDupdateTranscribedAudioFile &data) {
			record(entry, Host::TranscriptionEvent(data));
		}, [](const auto &) {
		});
	}, entry->sessionLifetime);

	session->changes().storyUpdates(
		Data::StoryUpdate::Flag::NewAdded
	) | rpl::on_next([=](const Data::StoryUpdate &update) {
		if (!(update.flags & Data::StoryUpdate::Flag::Destroyed)
			&& !update.story->expired()) {
			record(entry, StoryExpiring(update.story));
		}
	}, entry->sessionLifetime);

	session->changes().peerUpdates(
		Data::PeerUpdate::Flag::PendingRequests
	) | rpl::on_next([=](const Data::PeerUpdate &update) {
		const auto peer = update.peer;
		const auto chat = peer->asChat();
		const auto channel = peer->asChannel();
		if (!chat && !channel) {
			return;
		}
		const auto &recent = chat
			? chat->recentRequesters()
			: channel->recentRequesters();
		auto requesters = QJsonArray();
		for (const auto &user : recent) {
			requesters.append(QString::number(user.bare));
		}
		record(entry, QJsonObject{
			{ "kind", u"joinRequests"_q },
			{ "peer", PeerString(peer) },
			{ "pending", chat
				? chat->pendingRequestsCount()
				: channel->pendingRequestsCount() },
			{ "recent_requesters", requesters },
		});
	}, entry->sessionLifetime);

	using HistoryFlag = Data::HistoryUpdate::Flag;
	session->changes().historyUpdates(
		HistoryFlag::UnreadView | HistoryFlag::UnreadMentions
	) | rpl::on_next([=](const Data::HistoryUpdate &update) {
		const auto history = update.history;
		const auto now = std::make_pair(
			history->unreadCount(),
			history->unreadMentions().count(0));
		auto &was = entry->unread[history->peer->id];
		if (was == now) {
			return;
		}
		was = now;
		record(entry, QJsonObject{
			{ "kind", u"unreadChanged"_q },
			{ "peer", PeerString(history->peer) },
			{ "unread", now.first },
			{ "mentions", now.second },
		});
	}, entry->sessionLifetime);
}

void HostApi::record(not_null<AccountEvents*> entry, QJsonObject event) {
	event = Host::TaggedEvent(
		std::move(event),
		AccountName(entry->session),
		entry->id);
	event["at"] = double(QDateTime::currentSecsSinceEpoch());
	if (Host::JournaledKind(event["kind"].toString()) && entry->journal) {
		entry->journal->append(event);
		for (auto i = _subscriptions.begin(); i != _subscriptions.end(); ++i) {
			if (i->journal && i->waiter && inScope(*i, event)) {
				i->timer->callOnce(0);
			}
		}
	}
	push(std::move(event));
}

QJsonObject HostApi::subscribe(
		const QJsonObject &params,
		const void *client) {
	auto kinds = base::flat_set<QString>();
	const auto list = params["kinds"];
	if (!list.isArray() || list.toArray().isEmpty()) {
		return InvalidParams(u"kinds: a non-empty array of event kinds"_q);
	}
	for (const auto &value : list.toArray()) {
		const auto kind = value.toString();
		if (!Kinds().contains(kind)) {
			return InvalidParams(u"kinds: unknown kind \"%1\""_q.arg(kind));
		}
		kinds.emplace(kind);
	}
	const auto accounts = params["accounts"].toString(u"active"_q);
	if (accounts != u"active"_q && accounts != u"all"_q) {
		return InvalidParams(u"accounts: \"active\" or \"all\""_q);
	}
	const auto since = params["since"];
	if (!since.isUndefined() && !since.isObject()) {
		return InvalidParams(u"since: an object of account_id to jseq"_q);
	} else if (since.isObject() && accounts != u"all"_q) {
		return InvalidParams(u"since: needs accounts \"all\""_q);
	}
	const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
	auto subscription = Subscription{
		.client = client,
		.kinds = kinds,
		.timer = std::make_shared<base::Timer>([=] { deliver(id); }),
		.allAccounts = (accounts == u"all"_q),
		.journal = since.isObject(),
	};
	auto heads = QJsonObject();
	if (subscription.journal) {
		const auto from = since.toObject();
		for (auto i = from.begin(); i != from.end(); ++i) {
			if (!SeqValue(i.value())) {
				return InvalidParams(
					u"since.%1: a jseq this client returned"_q.arg(i.key()));
			}
		}
		for (const auto &entry : _accounts) {
			if (!entry->journal) {
				continue;
			}
			const auto head = entry->journal->headSeq();
			heads[entry->id] = QString::number(head);
			subscription.replayTill[entry->id] = head;
			subscription.positions[entry->id] = from.contains(entry->id)
				? std::min(*SeqValue(from[entry->id]), head)
				: head;
		}
		for (auto i = from.begin(); i != from.end(); ++i) {
			if (!subscription.positions.contains(i.key())) {
				subscription.queue.emplace_back(
					subscription.nextSeq++,
					QJsonObject{
						{ "kind", u"accountRemoved"_q },
						{ "account", QJsonValue(QJsonValue::Null) },
						{ "account_id", i.key() },
						{ "replayed", true },
					});
			}
		}
	}
	_subscriptions.insert(id, std::move(subscription));
	auto names = QJsonArray();
	for (const auto &kind : kinds) {
		names.append(kind);
	}
	auto result = QJsonObject{
		{ "subscription", id },
		{ "kinds", names },
		{ "accounts", accounts },
		{ "cursor", u"0"_q },
	};
	if (since.isObject()) {
		result["journal"] = heads;
	}
	return Result(result);
}

bool HostApi::inScope(
		const Subscription &subscription,
		const QJsonObject &event) const {
	const auto kind = event["kind"].toString();
	const auto account = event["account_id"].toString();
	return subscription.allAccounts
		|| account.isEmpty()
		|| (account == _activeAccountId)
		|| (kind == u"accountChanged"_q)
		|| (kind == u"accountAdded"_q)
		|| (kind == u"accountRemoved"_q);
}

bool HostApi::journalPending(const Subscription &subscription) const {
	if (!subscription.journal) {
		return false;
	}
	for (const auto &entry : _accounts) {
		const auto i = subscription.positions.find(entry->id);
		if (entry->journal
			&& i != subscription.positions.end()
			&& entry->journal->headSeq() > i->second) {
			return true;
		}
	}
	return false;
}

void HostApi::poll(
		const QJsonObject &params,
		const void *client,
		Fn<void(QJsonObject)> reply) {
	const auto id = params["subscription"].toString();
	const auto i = _subscriptions.find(id);
	if (i == _subscriptions.end() || i->client != client) {
		reply(Error(
			u"unknown_subscription"_q,
			u"No such subscription on this connection"_q));
		return;
	}
	const auto cursorValue = params["cursor"];
	auto ok = cursorValue.isUndefined();
	const auto cursor = cursorValue.isString()
		? cursorValue.toString().toLongLong(&ok)
		: cursorValue.toVariant().toLongLong(&ok);
	if (!ok || cursor < 0 || cursor >= i->nextSeq) {
		reply(InvalidParams(u"cursor: a cursor this subscription returned"_q));
		return;
	}
	const auto timeout = params["timeout_ms"].toInteger(0);
	if (timeout < 0 || timeout > kMaxPollTimeout) {
		reply(InvalidParams(u"timeout_ms: 0 to 30000"_q));
		return;
	}
	while (!i->queue.empty() && i->queue.front().first <= cursor) {
		i->queue.pop_front();
	}
	if (const auto previous = base::take(i->waiter)) {
		previous(Result(QJsonObject{
			{ "subscription", id },
			{ "events", QJsonArray() },
			{ "cursor", QString::number(cursor) },
			{ "superseded", true },
		}));
	}
	i->waiter = std::move(reply);
	if (!i->queue.empty() || journalPending(*i) || !timeout) {
		deliver(id);
	} else {
		i->timer->callOnce(timeout);
	}
}

void HostApi::deliver(const QString &id) {
	const auto i = _subscriptions.find(id);
	if (i == _subscriptions.end() || !i->waiter) {
		return;
	}
	i->timer->cancel();
	auto events = QJsonArray();
	auto cursor = i->nextSeq - 1 - int64(i->queue.size());
	for (const auto &[seq, event] : i->queue) {
		auto copy = event;
		copy["seq"] = QString::number(seq);
		events.append(copy);
		cursor = seq;
	}
	auto budget = kMaxJournalPage;
	for (const auto &entry : _accounts) {
		const auto position = i->positions.find(entry->id);
		if (!i->journal
			|| !entry->journal
			|| position == i->positions.end()
			|| budget <= 0) {
			continue;
		}
		const auto items = entry->journal->read(position->second, budget);
		budget -= int(items.size());
		const auto till = i->replayTill[entry->id];
		for (const auto &item : items) {
			if (item.gapTo) {
				events.append(QJsonObject{
					{ "kind", u"gap"_q },
					{ "account", OrNull(AccountName(entry->session)) },
					{ "account_id", entry->id },
					{ "from_seq", QString::number(item.seq) },
					{ "to_seq", QString::number(item.gapTo) },
				});
				position->second = item.gapTo;
				continue;
			}
			position->second = item.seq;
			if (!i->kinds.contains(item.event["kind"].toString())) {
				continue;
			}
			auto event = item.event;
			event["jseq"] = QString::number(item.seq);
			if (item.seq <= till) {
				event["replayed"] = true;
			}
			events.append(event);
		}
	}
	auto result = QJsonObject{
		{ "subscription", id },
		{ "events", events },
		{ "cursor", QString::number(cursor) },
	};
	if (i->dropped) {
		result["dropped"] = std::exchange(i->dropped, 0);
	}
	base::take(i->waiter)(Result(result));
}

QJsonObject HostApi::unsubscribe(
		const QJsonObject &params,
		const void *client) {
	const auto id = params["subscription"].toString();
	const auto i = _subscriptions.find(id);
	if (i == _subscriptions.end() || i->client != client) {
		return Error(
			u"unknown_subscription"_q,
			u"No such subscription on this connection"_q);
	}
	if (const auto waiter = base::take(i->waiter)) {
		waiter(Result(QJsonObject{
			{ "subscription", id },
			{ "events", QJsonArray() },
			{ "cursor", QString::number(i->nextSeq - 1) },
			{ "closed", true },
		}));
	}
	_subscriptions.erase(i);
	return Result(QJsonObject{ { "subscription", id } });
}

void HostApi::push(QJsonObject event) {
	const auto kind = event["kind"].toString();
	if (!event.contains(u"account"_q)) {
		event["account"] = OrNull(_lastAccount);
		event["account_id"] = OrNull(_activeAccountId);
	}
	if (!event.contains(u"at"_q)) {
		event["at"] = double(QDateTime::currentSecsSinceEpoch());
	}
	const auto journaled = Host::JournaledKind(kind);
	for (auto i = _subscriptions.begin(); i != _subscriptions.end(); ++i) {
		if (!i->kinds.contains(kind)
			|| !inScope(*i, event)
			|| (i->journal && journaled)) {
			continue;
		}
		i->queue.emplace_back(i->nextSeq++, event);
		if (i->queue.size() > kMaxQueuedEvents) {
			i->queue.pop_front();
			++i->dropped;
		}
		if (i->waiter) {
			i->timer->callOnce(0);
		}
	}
}

QJsonObject HostApi::eventsAck(const QJsonObject &params) {
	const auto id = params["account_id"].toString();
	const auto seq = SeqValue(params["seq"]);
	const auto i = ranges::find_if(_accounts, [&](const auto &entry) {
		return entry->journal && entry->id == id;
	});
	if (i == _accounts.end()) {
		return InvalidParams(u"account_id: a signed-in account"_q);
	} else if (!seq) {
		return InvalidParams(u"seq: a jseq this client returned"_q);
	}
	(*i)->journal->ack(*seq);
	return Result(QJsonObject{
		{ "account_id", id },
		{ "acked_seq", QString::number((*i)->journal->acked()) },
	});
}

QJsonObject HostApi::eventsJournal() const {
	auto rows = QJsonArray();
	for (const auto &entry : _accounts) {
		if (!entry->journal) {
			continue;
		}
		const auto &journal = *entry->journal;
		rows.append(QJsonObject{
			{ "account", AccountName(entry->session) },
			{ "account_id", entry->id },
			{ "head_seq", QString::number(journal.headSeq()) },
			{ "tail_seq", QString::number(journal.tailSeq()) },
			{ "acked_seq", QString::number(journal.acked()) },
			{ "entries", journal.entries() },
			{ "bytes", double(journal.bytes()) },
		});
	}
	return Result(QJsonObject{ { "accounts", rows } });
}

} // namespace MCP
