// This file is part of Telegram Desktop MCP integration.
//
// For license and copyright information please follow this link:
// https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL

#include "mcp/mcp_host_api.h"

#include "mcp/mcp_host_api_common.h"
#include "data/data_session.h"
#include "data/data_changes.h"
#include "data/data_document.h"
#include "data/data_media_types.h"
#include "data/data_photo.h"
#include "data/data_story.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/history_unread_things.h"

#include <QtCore/QDateTime>
#include <QtCore/QUuid>

namespace MCP {
namespace {

using namespace Host;

constexpr auto kMaxQueuedEvents = 1000;
constexpr auto kMaxPollTimeout = 30000;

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
		if (account == _lastAccount) {
			return;
		}
		const auto previous = std::exchange(_lastAccount, account);
		bindSessionEvents(session);
		push(QJsonObject{
			{ "kind", u"accountChanged"_q },
			{ "account", OrNull(account) },
			{ "previous", OrNull(previous) },
		});
	}, _lifetime);
}

void HostApi::bindSessionEvents(Main::Session *session) {
	_sessionEvents.destroy();
	_unread.clear();
	if (!session) {
		return;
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
		push(std::move(event));
		if (added) {
			if (auto expiring = MediaExpiring(item); !expiring.isEmpty()) {
				push(std::move(expiring));
			}
		}
	}, _sessionEvents);

	session->data().messagesDeleted(
	) | rpl::on_next([=](const std::vector<FullMsgId> &ids) {
		for (const auto &id : ids) {
			const auto item = id.peer
				? session->data().message(id)
				: nullptr;
			push(QJsonObject{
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
	}, _sessionEvents);

	// itemRemoved() fires while the item is still readable.
	session->data().itemRemoved(
	) | rpl::on_next([=](not_null<const HistoryItem*> item) {
		const auto reason = Data::CurrentItemRemovalReason();
		if (reason == Data::ItemRemovalReason::Unload
			|| OutsideHistory(item)) {
			return;
		}
		const auto raw = const_cast<HistoryItem*>(item.get());
		push(QJsonObject{
			{ "kind", u"removed"_q },
			{ "peer", PeerString(item->history()->peer) },
			{ "id", double(item->id.bare) },
			{ "reason", RemovalReasonName(reason) },
			{ "message", MessageJson(raw) },
		});
	}, _sessionEvents);

	session->changes().storyUpdates(
		Data::StoryUpdate::Flag::NewAdded
	) | rpl::on_next([=](const Data::StoryUpdate &update) {
		if (!(update.flags & Data::StoryUpdate::Flag::Destroyed)
			&& !update.story->expired()) {
			push(StoryExpiring(update.story));
		}
	}, _sessionEvents);

	using HistoryFlag = Data::HistoryUpdate::Flag;
	session->changes().historyUpdates(
		HistoryFlag::UnreadView | HistoryFlag::UnreadMentions
	) | rpl::on_next([=](const Data::HistoryUpdate &update) {
		const auto history = update.history;
		const auto now = std::make_pair(
			history->unreadCount(),
			history->unreadMentions().count(0));
		auto &was = _unread[history->peer->id];
		if (was == now) {
			return;
		}
		was = now;
		push(QJsonObject{
			{ "kind", u"unreadChanged"_q },
			{ "peer", PeerString(history->peer) },
			{ "unread", now.first },
			{ "mentions", now.second },
		});
	}, _sessionEvents);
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
	const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
	auto subscription = Subscription{
		.client = client,
		.kinds = kinds,
		.timer = std::make_shared<base::Timer>([=] { deliver(id); }),
	};
	_subscriptions.insert(id, std::move(subscription));
	auto names = QJsonArray();
	for (const auto &kind : kinds) {
		names.append(kind);
	}
	return Result(QJsonObject{
		{ "subscription", id },
		{ "kinds", names },
		{ "cursor", u"0"_q },
	});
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
	if (!i->queue.empty() || !timeout) {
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
	}
	event["at"] = double(QDateTime::currentSecsSinceEpoch());
	for (auto i = _subscriptions.begin(); i != _subscriptions.end(); ++i) {
		if (!i->kinds.contains(kind)) {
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

} // namespace MCP
