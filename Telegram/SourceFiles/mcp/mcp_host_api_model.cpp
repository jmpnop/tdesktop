// This file is part of Telegram Desktop MCP integration.
//
// For license and copyright information please follow this link:
// https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL

#include "mcp/mcp_host_api.h"

#include "mcp/mcp_host_api_common.h"
#include "api/api_text_entities.h"
#include "iv/iv_rich_message_html_export.h"
#include "iv/iv_rich_message_serializer.h"
#include "iv/iv_rich_page.h"
#include "data/data_channel.h"
#include "data/data_chat.h"
#include "data/data_document.h"
#include "data/data_folder.h"
#include "data/data_media_types.h"
#include "data/data_photo.h"
#include "dialogs/dialogs_indexed_list.h"
#include "dialogs/dialogs_main_list.h"
#include "dialogs/dialogs_row.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/history_item_components.h"
#include "history/history_unread_things.h"
#include "history/view/history_view_element.h"
#include "apiwrap.h"
#include "base/unixtime.h"
#include "base/weak_ptr.h"
#include "data/data_session.h"
#include "main/main_session.h"

#include <QtCore/QTimer>

namespace MCP {
namespace {

using namespace Host;

constexpr auto kMaxDialogs = 500;
constexpr auto kMaxMessages = 200;
constexpr auto kDialogsWait = crl::time(30'000);
constexpr auto kServerDialogsPage = 100;
constexpr auto kServerDialogsPages = 40;
constexpr auto kServerDialogsTtl = crl::time(10 * 60 * 1000);

[[nodiscard]] bool DialogsComplete(not_null<Main::Session*> session) {
	auto &data = session->data();
	return data.chatsListLoaded(nullptr)
		&& data.chatsListLoaded(data.folder(Data::Folder::kId));
}

// Drives the client's own chat-list loading, the main list and the archive,
// page by page as scrolling the chats list does, until ready() holds or both
// lists are complete. done(true) then runs once. done(false) runs instead
// after kDialogsWait, or when the account changes while loading.
void LoadDialogsUntil(
		not_null<Main::Session*> session,
		Fn<bool()> ready,
		Fn<void(bool)> done) {
	if (ready() || DialogsComplete(session)) {
		done(true);
		return;
	}
	struct State {
		rpl::lifetime lifetime;
		bool finished = false;
	};
	const auto state = std::make_shared<State>();
	const auto weak = base::make_weak(session);
	const auto finish = [=](bool ok) {
		if (state->finished) {
			return;
		}
		state->finished = true;
		state->lifetime.destroy();
		done(ok && weak && ActiveSession() == weak.get());
	};
	const auto archive = session->data().folder(Data::Folder::kId);
	const auto step = [=] {
		const auto strong = weak.get();
		if (state->finished) {
			return;
		} else if (!strong || ActiveSession() != strong) {
			finish(false);
		} else if (ready() || DialogsComplete(strong)) {
			finish(true);
		} else {
			// Both requests are no-ops while a page is in flight.
			if (!strong->data().chatsListLoaded(nullptr)) {
				strong->api().requestDialogs(nullptr);
			}
			if (!strong->data().chatsListLoaded(archive)) {
				strong->api().requestDialogs(archive);
			}
		}
	};
	// Not tied to the session, so it also ends a wait the account's logout cut.
	QTimer::singleShot(kDialogsWait, qApp, [=] { finish(false); });
	rpl::merge(
		session->data().chatsListChanges(),
		session->data().chatsListLoadedEvents()
	) | rpl::on_next([=](Data::Folder*) {
		crl::on_main(weak, step);
	}, state->lifetime);
	step();
}

[[nodiscard]] QString PeerType(not_null<PeerData*> peer) {
	if (const auto user = peer->asUser()) {
		return user->isBot() ? u"bot"_q : u"user"_q;
	} else if (peer->isChat()) {
		return u"group"_q;
	} else if (const auto channel = peer->asChannel()) {
		return channel->isMegagroup() ? u"supergroup"_q : u"channel"_q;
	}
	return u"unknown"_q;
}

[[nodiscard]] QString DocumentKind(not_null<DocumentData*> document) {
	if (document->isVoiceMessage()) {
		return u"voice"_q;
	} else if (document->isVideoMessage()) {
		return u"round"_q;
	} else if (document->sticker()) {
		return u"sticker"_q;
	} else if (document->isAnimation()) {
		return u"animation"_q;
	} else if (document->isVideoFile()) {
		return u"video"_q;
	} else if (document->isAudioFile()) {
		return u"audio"_q;
	}
	return u"file"_q;
}

[[nodiscard]] QJsonValue MediaJson(not_null<HistoryItem*> item) {
	const auto media = item->media();
	if (!media) {
		return QJsonValue(QJsonValue::Null);
	}
	auto result = QJsonObject();
	if (const auto document = media->document()) {
		result["type"] = DocumentKind(document);
		result["document_id"] = QString::number(document->id);
		result["size"] = QString::number(document->size);
		result["mime"] = document->mimeString();
		result["name"] = document->filename();
		if (const auto duration = document->duration(); duration > 0) {
			result["duration_ms"] = double(duration);
		}
		if (!document->dimensions.isEmpty()) {
			result["width"] = document->dimensions.width();
			result["height"] = document->dimensions.height();
		}
	} else if (const auto photo = media->photo()) {
		result["type"] = u"photo"_q;
		result["photo_id"] = QString::number(photo->id);
		result["width"] = photo->width();
		result["height"] = photo->height();
	} else {
		result["type"] = u"other"_q;
		result["text"] = media->notificationText().text;
	}
	if (const auto ttl = media->ttlSeconds()) {
		result["ttl_seconds"] = double(ttl);
		result["view_once"] = media->ttlSecondsSingleView();
	}
	if (media->hasSpoiler()) {
		result["spoiler"] = true;
	}
	return result;
}

} // namespace

QJsonObject Host::MessageJson(not_null<HistoryItem*> item) {
	auto result = QJsonObject{
		{ "id", double(item->id.bare) },
		{ "peer", PeerString(item->history()->peer) },
		{ "from", PeerString(item->from()) },
		{ "date", double(item->date()) },
		{ "out", item->out() },
		{ "text", item->originalText().text },
		{ "media", MediaJson(item) },
	};
	const auto session = &item->history()->session();
	if (const auto &entities = item->originalText().entities; !entities.empty()) {
		result["entities"] = TlJson(
			Api::EntitiesToMTP(session, entities, Api::ConvertOption::SkipLocal),
			u"Vector<MessageEntity>"_q);
	}
	const auto full = item->fullRichPage();
	if (const auto page = full ? full : item->richPage()) {
		auto input = Iv::SerializeInputRichMessage(
			session,
			*page,
			Iv::SerializeInputRichMessageMode::Draft);
		if (input.value) {
			result["rich_message"] = TlJson(*input.value, u"InputRichMessage"_q);
		}
		if (page->part) {
			result["rich_message_part"] = true;
		}
		result["text_html"] = QString::fromUtf8(Iv::RichBlocksClipboardHtml(
			{ .blocks = page->blocks, .rtl = page->rtl },
			session));
	}
	if (const auto reply = item->replyToId()) {
		result["reply_to"] = double(reply.bare);
	}
	if (const auto group = item->groupId()) {
		result["grouped_id"] = QString::number(group.value);
	}
	if (item->isPinned()) {
		result["pinned"] = true;
	}
	if (const auto destroyAt = item->ttlDestroyAt()) {
		result["destroy_at"] = double(destroyAt);
	}
	if (item->forbidsForward()) {
		result["protected"] = true;
	}
	if (item->Has<HistoryMessageForwarded>()) {
		result["forwarded"] = true;
	}
	if (const auto edited = item->Get<HistoryMessageEdited>()) {
		if (edited->date) {
			result["edit_date"] = double(edited->date);
		}
	}
	if (const auto from = item->from()) {
		result["from_name"] = from->name();
		result["from_username"] = from->username();
	}
	if (item->isService()) {
		result["service"] = true;
	}
	if (item->isSending() || item->hasFailed()) {
		result["pending"] = true;
	} else if (!item->isRegular()) {
		result["local"] = true;
	}
	return result;
}

namespace {

[[nodiscard]] QJsonObject DialogJson(not_null<History*> history) {
	const auto peer = history->peer;
	auto result = QJsonObject{
		{ "peer", PeerString(peer) },
		{ "title", peer->name() },
		{ "type", PeerType(peer) },
		{ "unread", history->unreadCount() },
		{ "unread_mentions", history->unreadMentions().count(0) },
		{ "muted", history->muted() },
		{ "last_date", double(history->chatListTimeId()) },
		{ "username", peer->username() },
	};
	// The client's own flag, set from userEmpty or a deleted user: no request.
	if (const auto user = peer->asUser(); user && user->isInaccessible()) {
		result["deleted"] = true;
	}
	return result;
}

[[nodiscard]] QJsonObject PeerJson(not_null<PeerData*> peer) {
	auto result = QJsonObject{
		{ "peer", PeerString(peer) },
		{ "type", PeerType(peer) },
		{ "title", peer->name() },
		{ "username", peer->username() },
		{ "input_peer", TlJson(peer->input(), u"InputPeer"_q) },
		{ "about", peer->about() },
		{ "verified", peer->isVerified() },
		{ "scam", peer->isScam() },
		{ "fake", peer->isFake() },
		{ "protected", !peer->allowsForwarding() },
		{ "self", peer->isSelf() },
	};
	if (const auto user = peer->asUser()) {
		result["phone"] = user->phone();
		result["premium"] = user->isPremium();
		result["contact"] = user->isContact();
		result["deleted"] = user->isInaccessible();
		result["first_name"] = user->firstName;
		result["last_name"] = user->lastName;
	} else if (const auto channel = peer->asChannel()) {
		if (channel->membersCountKnown()) {
			result["members"] = channel->membersCount();
		}
		result["is_creator"] = channel->amCreator();
		result["in_news"] = channel->inNews();
	} else if (const auto chat = peer->asChat()) {
		result["members"] = chat->count;
		result["is_creator"] = chat->amCreator();
	}
	result["spam_marked"] = peer->isSpamMarked();
	auto loaded = 0;
	auto items = 0;
	if (const auto history = peer->owner().historyLoaded(peer)) {
		for (const auto &block : history->blocks) {
			for (const auto &view : block->messages) {
				++items;
				if (view->data()->isRegular()) {
					++loaded;
				}
			}
		}
	}
	// Server messages only; loaded_items counts every element the history
	// shows, pending sends and client-side items included.
	result["loaded_messages"] = loaded;
	result["loaded_items"] = items;
	return result;
}

} // namespace

void HostApi::modelDialogs(
		const QJsonObject &params,
		Fn<void(QJsonObject)> reply) const {
	const auto session = ActiveSession();
	if (!session) {
		reply(Error(u"not_logged_in"_q, u"Tlgrm is not logged in"_q));
		return;
	}
	const auto folder = params["folder"].toInt();
	if (folder != 0 && folder != 1) {
		reply(InvalidParams(u"folder: 0 (main) or 1 (archive)"_q));
		return;
	}
	const auto limit = std::clamp(params["limit"].toInt(100), 1, kMaxDialogs);
	const auto offset = std::max(params["offset"].toString().toInt(), 0);
	const auto list = [=] {
		return folder
			? session->data().folder(Data::Folder::kId)->chatsList()
			: session->data().chatsList();
	};
	// One row past the page tells whether another page follows.
	const auto ready = [=] {
		return list()->loaded()
			|| (list()->indexed()->size() > offset + limit);
	};
	LoadDialogsUntil(session, ready, [=](bool ok) {
		if (ActiveSession() != session) {
			reply(Error(
				u"account_changed"_q,
				u"The account changed while the chat list was loading"_q));
			return;
		}
		const auto loaded = list()->loaded();
		auto dialogs = QJsonArray();
		auto index = 0;
		auto more = false;
		for (const auto &row : *list()->indexed()) {
			const auto history = row->history();
			if (!history || index++ < offset) {
				continue;
			} else if (dialogs.size() == limit) {
				more = true;
				break;
			}
			dialogs.append(DialogJson(history));
		}
		if (!ok && !loaded && dialogs.isEmpty()) {
			reply(Error(
				u"timeout"_q,
				u"The chat list did not load in time, retry the same offset"_q));
			return;
		}
		// next_offset is null only at the list's real end.
		reply(Result(QJsonObject{
			{ "dialogs", dialogs },
			{ "loaded", loaded },
			{ "next_offset", (more || !loaded)
				? QJsonValue(QString::number(offset + dialogs.size()))
				: QJsonValue(QJsonValue::Null) },
		}));
	});
}

QJsonObject HostApi::modelHistory(const QJsonObject &params) const {
	const auto session = ActiveSession();
	if (!session) {
		return Error(u"not_logged_in"_q, u"Tlgrm is not logged in"_q);
	}
	const auto peer = ResolvePeer(session, params["peer"]);
	if (!peer) {
		return InvalidParams(u"peer: not a peer this account has loaded"_q);
	}
	const auto history = session->data().historyLoaded(peer);
	const auto limit = std::clamp(params["limit"].toInt(50), 1, kMaxMessages);
	const auto offsetId = params["offset_id"].toInteger();
	const auto includeLocal = params["include_local"].toBool();
	const auto pending = [](not_null<HistoryItem*> item) {
		return item->isSending() || item->hasFailed();
	};
	const auto included = [&](not_null<HistoryItem*> item) {
		return includeLocal || item->isRegular() || pending(item);
	};

	// Newest first, as the history shows them.
	auto items = std::vector<not_null<HistoryItem*>>();
	if (history) {
		for (auto b = history->blocks.rbegin(); b != history->blocks.rend(); ++b) {
			const auto &views = (*b)->messages;
			for (auto v = views.rbegin(); v != views.rend(); ++v) {
				if (const auto item = (*v)->data(); included(item)) {
					items.push_back(item);
				}
			}
		}
	}

	// Pending and client-side items have negative client ids, so the
	// cursor is positional: the page starts right after the item whose id
	// is offset_id. next_offset_id is always a server message, so a cursor
	// survives a pending item being sent; if its message is gone, the page
	// starts at the first server message older than it.
	auto from = items.begin();
	if (offsetId) {
		const auto exact = ranges::find(items, offsetId, [](const auto &item) {
			return item->id.bare;
		});
		from = (exact != items.end())
			? (exact + 1)
			: ranges::find_if(items, [&](const auto &item) {
				return item->isRegular() && item->id.bare < offsetId;
			});
	}
	auto till = from;
	while (till != items.end() && (till - from) < limit) {
		++till;
	}
	// End the page on a server message: drop trailing pending and local
	// items to the next page, or take more if the page has none.
	const auto regular = [](not_null<HistoryItem*> item) {
		return item->isRegular();
	};
	if (till != items.end()) {
		if (std::any_of(from, till, regular)) {
			while (!(*(till - 1))->isRegular()) {
				--till;
			}
		} else {
			while (till != items.end() && !(*till)->isRegular()) {
				++till;
			}
			if (till != items.end()) {
				++till;
			}
		}
	}
	auto messages = QJsonArray();
	for (auto i = from; i != till; ++i) {
		messages.append(MessageJson(*i));
	}
	return Result(QJsonObject{
		{ "messages", messages },
		{ "next_offset_id", (till != items.end())
			? QJsonValue(double((*(till - 1))->id.bare))
			: QJsonValue(QJsonValue::Null) },
	});
}

namespace {

void PageServerDialogs(std::shared_ptr<ServerDialogs> cache) {
	const auto session = cache->session.get();
	const auto finish = [=](bool complete, TimeId floodUntil) {
		cache->running = false;
		cache->complete = complete;
		cache->checked = crl::now();
		cache->floodUntil = floodUntil;
		for (const auto &waiter : base::take(cache->waiters)) {
			waiter();
		}
	};
	if (!session) {
		finish(false, 0);
		return;
	} else if (cache->pages++ >= kServerDialogsPages) {
		finish(true, 0);
		return;
	}
	session->api().request(MTPmessages_GetDialogs(
		MTP_flags(MTPmessages_GetDialogs::Flag::f_folder_id),
		MTP_int(cache->folder),
		MTP_int(cache->offsetDate),
		MTP_int(cache->offsetId),
		(cache->offsetPeer
			? cache->offsetPeer->input()
			: MTP_inputPeerEmpty()),
		MTP_int(kServerDialogsPage),
		MTP_long(0)
	)).done([=](const MTPmessages_Dialogs &result) {
		const auto session = cache->session.get();
		if (!session) {
			finish(false, 0);
			return;
		}
		auto more = false;
		result.match([](const MTPDmessages_dialogsNotModified &) {
		}, [&](const auto &data) {
			session->data().processUsers(data.vusers());
			session->data().processChats(data.vchats());
			const auto &dialogs = data.vdialogs().v;
			const auto &messages = data.vmessages().v;
			for (const auto &dialog : ranges::views::reverse(dialogs)) {
				if (dialog.type() != mtpc_dialog) {
					continue;
				}
				const auto &fields = dialog.c_dialog();
				const auto peer = peerFromMTP(fields.vpeer());
				const auto top = MsgId(fields.vtop_message().v);
				const auto message = ranges::find_if(messages, [&](
						const MTPMessage &message) {
					return (IdFromMessage(message) == top)
						&& (PeerFromMessage(message) == peer);
				});
				const auto date = (message != messages.end())
					? DateFromMessage(*message)
					: TimeId(0);
				if (date) {
					cache->offsetDate = date;
					cache->offsetId = top;
					cache->offsetPeer = session->data().peerLoaded(peer);
					more = (cache->offsetPeer != nullptr)
						&& (dialogs.size() >= kServerDialogsPage);
					break;
				}
			}
		});
		if (more) {
			PageServerDialogs(cache);
		} else if (cache->folder == 0) {
			cache->folder = Data::Folder::kId;
			cache->offsetDate = 0;
			cache->offsetId = 0;
			cache->offsetPeer = nullptr;
			PageServerDialogs(cache);
		} else {
			finish(true, 0);
		}
	}).fail([=](const MTP::Error &error) {
		const auto flood = error.type().startsWith(u"FLOOD_WAIT_"_q);
		const auto seconds = flood
			? error.type().mid(11).toInt()
			: 0;
		finish(false, flood ? (base::unixtime::now() + seconds) : 0);
	}).handleFloodErrors().send();
}

} // namespace

void HostApi::modelPeer(
		const QJsonObject &params,
		Fn<void(QJsonObject)> reply) const {
	const auto session = ActiveSession();
	if (!session) {
		reply(Error(u"not_logged_in"_q, u"Tlgrm is not logged in"_q));
		return;
	}
	const auto id = PeerIdFromJson(params["peer"]);
	if (!id) {
		reply(InvalidParams(u"peer: a user, chat or channel peer id"_q));
		return;
	}
	if (!params["wait"].toBool(true)) {
		// Only what the session already holds: no dialogs loading.
		if (const auto peer = session->data().peerLoaded(id)) {
			reply(Result(PeerJson(peer)));
		} else {
			reply(InvalidParams(u"peer: this account has no such chat"_q));
		}
		return;
	}
	const auto ready = [=] {
		return session->data().peerLoaded(id) != nullptr;
	};
	LoadDialogsUntil(session, ready, [=](bool ok) {
		if (ActiveSession() != session) {
			reply(Error(
				u"account_changed"_q,
				u"The account changed while the chat list was loading"_q));
		} else if (const auto peer = session->data().peerLoaded(id)) {
			reply(Result(PeerJson(peer)));
		} else if (!ok) {
			reply(Error(
				u"timeout"_q,
				u"The chat list did not load in time, retry"_q));
		} else {
			serverDialogsLookup(session, id, reply);
		}
	});
}

QJsonObject HostApi::modelMessage(const QJsonObject &params) const {
	const auto session = ActiveSession();
	if (!session) {
		return Error(u"not_logged_in"_q, u"Tlgrm is not logged in"_q);
	}
	const auto peer = ResolvePeer(session, params["peer"]);
	if (!peer) {
		return InvalidParams(u"peer: not a peer this account has loaded"_q);
	}
	const auto item = session->data().message(
		peer->id,
		MsgId(params["id"].toInteger()));
	return item
		? Result(MessageJson(item))
		: Error(
			u"not_loaded"_q,
			u"The client does not hold that message; use host.invoke"_q);
}

void HostApi::serverDialogsLookup(
		not_null<Main::Session*> session,
		PeerId id,
		Fn<void(QJsonObject)> reply) const {
	if (!_serverDialogs || _serverDialogs->session.get() != session) {
		_serverDialogs = std::make_shared<ServerDialogs>();
		_serverDialogs->session = base::make_weak(session);
	}
	const auto cache = _serverDialogs;
	const auto answer = [=] {
		if (ActiveSession() != session) {
			reply(Error(
				u"account_changed"_q,
				u"The account changed while the chat list was loading"_q));
		} else if (const auto peer = session->data().peerLoaded(id)) {
			reply(Result(PeerJson(peer)));
		} else if (cache->floodUntil > base::unixtime::now()) {
			reply(Error(
				u"timeout"_q,
				u"Telegram is throttling chat list requests, retry later"_q,
				QJsonObject{ {
					"retry_after",
					double(cache->floodUntil - base::unixtime::now()),
				} }));
		} else if (!cache->complete) {
			reply(Error(
				u"timeout"_q,
				u"The chat list did not load in time, retry"_q));
		} else {
			reply(InvalidParams(u"peer: this account has no such chat"_q));
		}
	};
	const auto fresh = cache->complete
		&& (crl::now() - cache->checked < kServerDialogsTtl);
	if (fresh || cache->floodUntil > base::unixtime::now()) {
		answer();
		return;
	}
	cache->waiters.push_back(answer);
	if (!cache->running) {
		cache->running = true;
		cache->complete = false;
		cache->folder = 0;
		cache->pages = 0;
		cache->offsetDate = 0;
		cache->offsetId = 0;
		cache->offsetPeer = nullptr;
		PageServerDialogs(cache);
	}
}

} // namespace MCP
