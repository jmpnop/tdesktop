// This file is part of Telegram Desktop MCP integration.
//
// For license and copyright information please follow this link:
// https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL

#include "mcp/mcp_host_api.h"

#include "mcp/mcp_host_api_common.h"
#include "mcp/mcp_host_journal.h"
#include "mcp/mcp_host_notify.h"
#include "data/notify/data_notify_settings.h"

#include "mcp/mcp_host_tl.h"
#include "mcp/mcp_server.h"
#include "api/api_agent_providers.h"
#include "api/api_news_settings.h"
#include "api/api_updates.h"
#include "apiwrap.h"
#include "core/application.h"
#include "data/data_channel.h"
#include "data/data_forum.h"
#include "data/data_saved_messages.h"
#include "data/data_saved_sublist.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/view/history_view_element.h"
#include "main/main_account.h"
#include "main/main_domain.h"
#include "main/main_session.h"
#include "mtproto/facade.h"
#include "mtproto/mtp_instance.h"
#include "mtproto/details/mtproto_serialized_request.h"
#include "wallet/wallet_ton_connect_bot.h"
#include "window/window_controller.h"

#include <QtCore/QDateTime>
#include <QtCore/QJsonArray>
#include <QtCore/QUuid>

#include <cstring>
#include <limits>

namespace MCP {
namespace {

using namespace Host;

[[nodiscard]] QString MaskedPhone(const QString &phone) {
	if (phone.size() <= 5) {
		return phone.isEmpty() ? QString() : u"+"_q + phone;
	}
	return u"+"_q
		+ phone.left(1)
		+ QString(phone.size() - 5, QChar(0x2022))
		+ phone.right(4);
}

[[nodiscard]] QJsonObject Identity(not_null<Main::Session*> session) {
	const auto user = session->user();
	return QJsonObject{
		{ "account", AccountName(session) },
		{ "user_id", QString::number(peerToUser(user->id).bare) },
		{ "account_id", QString::number(peerToUser(user->id).bare) },
		{ "name", user->name() },
		{ "phone", MaskedPhone(user->phone()) },
	};
}

[[nodiscard]] QJsonArray AccountRows() {
	const auto &domain = Core::App().domain();
	auto rows = QJsonArray();
	auto index = 0;
	for (const auto &account : domain.orderedAccounts()) {
		++index;
		if (!account->sessionExists()) {
			continue;
		}
		const auto session = &account->session();
		const auto &owner = session->data();
		auto row = Identity(session);
		row["index"] = index;
		row["unread"] = owner.unreadWithMentionsBadge();
		row["unread_muted"] = owner.unreadWithMentionsBadgeMuted();
		row["active"] = (&domain.active() == account.get());
		rows.append(row);
	}
	return rows;
}

[[nodiscard]] uint64 JsonId(const QJsonValue &value) {
	return value.isString()
		? value.toString().toULongLong()
		: quint64(value.toVariant().toLongLong());
}

// The peer an InputPeer or InputChannel names, or 0.
[[nodiscard]] PeerId InputPeerId(
		not_null<Main::Session*> session,
		const QJsonObject &input) {
	if (input["_"].toString() == u"inputPeerSelf"_q) {
		return session->userPeerId();
	} else if (input.contains(u"channel_id"_q)) {
		return peerFromChannel(ChannelId(JsonId(input["channel_id"])));
	} else if (input.contains(u"chat_id"_q)) {
		return peerFromChat(ChatId(JsonId(input["chat_id"])));
	} else if (input.contains(u"user_id"_q)) {
		return peerFromUser(UserId(JsonId(input["user_id"])));
	}
	return PeerId();
}

[[nodiscard]] QVector<MTPint> JsonMessageIds(const QJsonValue &value) {
	auto result = QVector<MTPint>();
	for (const auto &id : value.toArray()) {
		result.push_back(MTP_int(id.toInt()));
	}
	return result;
}

// The deletes whose result is a pts box (messages.affectedMessages or
// messages.affectedHistory) rather than Updates. Telegram sends no
// deletion update for the requester's own session, and once the pts is
// applied the next difference skips it, so the client must remove the
// messages itself, as its own delete path does.
[[nodiscard]] bool IsOwnDeletion(const QString &method) {
	return (Host::ClassifyAffectedCall(method) == Host::AffectedCall::Deletion);
}

[[nodiscard]] PeerData *JsonPeerLoaded(
		not_null<Main::Session*> session,
		const QJsonValue &input) {
	const auto peerId = InputPeerId(session, input.toObject());
	return peerId ? session->data().peerLoaded(peerId) : nullptr;
}

int ApplyAffectedRead(
		not_null<Main::Session*> session,
		const mtpBuffer &reply,
		const QJsonObject &params) {
	auto from = reply.constData();
	const auto till = from + reply.size();
	if (reply.isEmpty() || reply[0] == mtpc_messages_affectedMessages) {
		auto affected = MTPmessages_AffectedMessages();
		if (affected.read(from, till)) {
			const auto &box = affected.data();
			session->updates().updateAndApply(
				box.vpts().v,
				box.vpts_count().v);
		}
		return 0;
	}
	auto affected = MTPmessages_AffectedHistory();
	if (!affected.read(from, till)) {
		return 0;
	}
	return session->api().applyAffectedHistory(
		JsonPeerLoaded(session, params["peer"]),
		affected);
}

// Removes what a successful IsOwnDeletion() call deleted and applies its
// pts. Returns the affectedHistory offset: above zero, Telegram wants the
// same call sent again to delete the rest.
int ApplyOwnDeletion(
		not_null<Main::Session*> session,
		const QString &method,
		const QJsonObject &params,
		const mtpBuffer &reply) {
	const auto removal = Data::ItemRemovalScope(Data::ItemRemovalReason::Own);
	auto &data = session->data();
	auto from = reply.constData();
	const auto till = from + reply.size();
	if (method == u"messages.deleteTopicHistory"_q
		|| method == u"messages.deleteSavedHistory"_q
		|| method == u"channels.deleteParticipantHistory"_q) {
		auto affected = MTPmessages_AffectedHistory();
		if (!affected.read(from, till)) {
			return 0;
		}
		if (method == u"channels.deleteParticipantHistory"_q) {
			const auto channel = JsonPeerLoaded(session, params["channel"]);
			const auto participant = JsonPeerLoaded(
				session,
				params["participant"]);
			const auto history = channel
				? data.historyLoaded(channel)
				: nullptr;
			if (history && participant) {
				auto items = std::vector<not_null<HistoryItem*>>();
				for (const auto &id
					: history->collectMessagesFromParticipantToDelete(
						participant)) {
					if (const auto item = data.message(channel->id, id)) {
						items.push_back(item);
					}
				}
				data.destroyMessagesWithCacheCleanup(items);
				data.sendHistoryChangeNotifications();
			}
			const auto offset = session->api().applyAffectedHistory(
				channel,
				affected);
			if (!offset && history) {
				history->requestChatListMessage();
			}
			return offset;
		} else if (method == u"messages.deleteTopicHistory"_q) {
			const auto peer = JsonPeerLoaded(session, params["peer"]);
			const auto offset = session->api().applyAffectedHistory(
				peer,
				affected);
			if (const auto forum = (!offset && peer) ? peer->forum() : nullptr) {
				forum->applyTopicDeleted(MsgId(params["top_msg_id"].toInt()));
			}
			return offset;
		}
		const auto parent = params.contains(u"parent_peer"_q)
			? JsonPeerLoaded(session, params["parent_peer"])
			: nullptr;
		const auto owner = parent
			? parent
			: session->user().get();
		const auto offset = session->api().applyAffectedHistory(
			owner,
			affected);
		const auto sublistPeer = JsonPeerLoaded(session, params["peer"]);
		const auto saved = parent
			? parent->monoforum()
			: &data.savedMessages();
		const auto list = (!offset && saved && sublistPeer)
			? saved->sublistLoaded(sublistPeer)
			: nullptr;
		if (list) {
			const auto maxId = MsgId(params["max_id"].toInt());
			if (maxId && list->lastKnownServerMessageId() > maxId) {
				list->owningHistory()->destroyMessagesBySublist(
					sublistPeer,
					maxId);
			} else {
				saved->applySublistDeleted(sublistPeer);
			}
		}
		return offset;
	} else if (method == u"messages.deleteHistory"_q) {
		auto affected = MTPmessages_AffectedHistory();
		if (!affected.read(from, till)) {
			return 0;
		}
		const auto peerId = InputPeerId(session, params["peer"].toObject());
		const auto history = peerId ? data.historyLoaded(peerId) : nullptr;
		if (history) {
			const auto maxId = MsgId(params["max_id"].toInt());
			const auto minDate = params["min_date"].toInt();
			const auto maxDate = params.contains(u"max_date"_q)
				? params["max_date"].toInt()
				: std::numeric_limits<int>::max();
			auto ids = QVector<MTPint>();
			for (const auto &block : history->blocks) {
				for (const auto &view : block->messages) {
					const auto item = view->data();
					if (item->isRegular()
						&& (!maxId || item->id <= maxId)
						&& item->date() > minDate
						&& item->date() < maxDate) {
						ids.push_back(MTP_int(item->id.bare));
					}
				}
			}
			if (!ids.isEmpty()) {
				data.processMessagesDeleted(peerId, ids);
			}
		}
		return session->api().applyAffectedHistory(
			history ? history->peer.get() : nullptr,
			affected);
	}
	auto affected = MTPmessages_AffectedMessages();
	if (!affected.read(from, till)) {
		return 0;
	}
	const auto &box = affected.data();
	const auto ids = JsonMessageIds(params["id"]);
	if (method == u"channels.deleteMessages"_q) {
		const auto peerId = InputPeerId(session, params["channel"].toObject());
		if (peerIsChannel(peerId)) {
			data.processMessagesDeleted(peerId, ids);
			if (const auto channel = data.channelLoaded(peerToChannel(peerId))) {
				channel->ptsUpdateAndApply(box.vpts().v, box.vpts_count().v);
			}
		}
	} else {
		data.processNonChannelMessagesDeleted(ids);
		session->updates().updateAndApply(box.vpts().v, box.vpts_count().v);
	}
	return 0;
}

void SendInvoke(
		not_null<Main::Session*> session,
		const QString &method,
		const QJsonObject &callParams,
		const QByteArray &data,
		const QString &type,
		MTP::DcId statsDc,
		Fn<void(QJsonObject)> reply);

} // namespace

HostApi::HostApi(Server *server)
: _server(server)
, _downloadTimer([=] { checkDownloads(); }) {
	startEvents();
}

HostApi::~HostApi() = default;

void HostApi::waitOnline(
		const QJsonObject &params,
		Fn<void(QJsonObject)> reply) {
	const auto timeout = std::clamp(
		crl::time(params["timeout_ms"].toInteger(10000)),
		crl::time(0),
		crl::time(60000));
	const auto online = [] {
		const auto session = ActiveSession();
		return session
			&& (session->account().mtp().dcstate() == MTP::ConnectedState);
	};
	if (online() || !timeout) {
		reply(Result(QJsonObject{ { "online", online() } }));
		return;
	}
	const auto started = crl::now();
	const auto timer = std::make_shared<base::Timer>();
	timer->setCallback([=] {
		const auto now = online();
		if (now || crl::now() - started >= timeout) {
			timer->cancel();
			reply(Result(QJsonObject{ { "online", now } }));
			timer->setCallback(nullptr);
		}
	});
	timer->callEach(crl::time(100));
}

bool HostApi::Handles(const QString &method) {
	return method.startsWith(u"host."_q);
}

void HostApi::call(
		const QString &method,
		const QJsonObject &params,
		const void *client,
		Fn<void(QJsonObject)> reply) {
	const auto pinned = params.contains(u"account_id"_q)
		&& (method == u"host.invoke"_q
			|| method.startsWith(u"host.model."_q));
	const auto active = AccountId(ActiveSession());
	if (pinned && params["account_id"].toString() != active) {
		reply(QJsonObject{ { "error", QJsonObject{
			{ "code", kAccountMismatchCode },
			{ "message", u"account_mismatch"_q },
			{ "data", QJsonObject{
				{ "active_account_id", active.isEmpty()
					? QJsonValue(QJsonValue::Null)
					: QJsonValue(active) },
			} },
		} } });
		return;
	}
	if (method == u"host.invoke"_q) {
		invoke(params, std::move(reply));
	} else if (method == u"host.session.whoami"_q) {
		reply(whoami());
	} else if (method == u"host.session.state"_q) {
		reply(state());
	} else if (method == u"host.session.accounts"_q) {
		reply(accounts());
	} else if (method == u"host.session.switch"_q) {
		reply(switchAccount(params));
	} else if (method == u"host.session.waitOnline"_q) {
		waitOnline(params, std::move(reply));
	} else if (method == u"host.model.dialogs"_q) {
		modelDialogs(params, reply);
	} else if (method == u"host.model.history"_q) {
		reply(modelHistory(params));
	} else if (method == u"host.model.peer"_q) {
		modelPeer(params, reply);
	} else if (method == u"host.model.message"_q) {
		reply(modelMessage(params));
	} else if (method == u"host.files.download"_q) {
		withItem(params, reply, [=](not_null<HistoryItem*> item) {
			reply(filesDownload(item, params, client));
		});
	} else if (method == u"host.files.upload"_q) {
		filesUpload(params, std::move(reply));
	} else if (method == u"host.files.cancel"_q) {
		reply(filesCancel(params, client));
	} else if (method == u"host.files.path"_q) {
		withItem(params, reply, [=](not_null<HistoryItem*> item) {
			reply(filesPath(item));
		});
	} else if (method == u"host.files.thumb"_q) {
		withItem(params, reply, [=](not_null<HistoryItem*> item) {
			filesThumb(item, params, reply);
		});
	} else if (method == u"host.settings.list"_q
		|| method == u"host.settings.get"_q
		|| method == u"host.settings.set"_q) {
		reply(settingsCall(method.mid(14), params));
	} else if (method == u"host.vault.addresses"_q) {
		reply(vaultAddresses());
	} else if (method == u"host.vault.signData"_q) {
		vaultRequest(params, true, std::move(reply));
	} else if (method == u"host.vault.send"_q) {
		vaultRequest(params, false, std::move(reply));
	} else if (method == u"host.vault.withdrawGift"_q) {
		vaultWithdraw(params, true, std::move(reply));
	} else if (method == u"host.vault.withdrawRevenue"_q) {
		vaultWithdraw(params, false, std::move(reply));
	} else if (method == u"host.vault.cancel"_q) {
		reply(vaultCancel());
	} else if (method == u"host.events.subscribe"_q) {
		reply(subscribe(params, client));
	} else if (method == u"host.events.poll"_q) {
		poll(params, client, std::move(reply));
	} else if (method == u"host.events.unsubscribe"_q) {
		reply(unsubscribe(params, client));
	} else if (method == u"host.events.ack"_q) {
		reply(eventsAck(params));
	} else if (method == u"host.events.journal"_q) {
		reply(eventsJournal());
	} else {
		reply(QJsonObject{ { "error", QJsonObject{
			{ "code", -32601 },
			{ "message", u"Method not found: "_q + method },
		} } });
	}
}

void HostApi::invoke(const QJsonObject &params, Fn<void(QJsonObject)> reply) {
	const auto session = ActiveSession();
	const auto method = params["method"].toString();
	const auto function = HostTl::FindFunction(method);
	if (!session) {
		reply(Error(
			u"not_logged_in"_q,
			u"Tlgrm is not logged in to any account"_q));
		return;
	} else if (!function) {
		reply(InvalidParams(u"method: unknown TL function \"%1\" at layer %2"_q
			.arg(method)
			.arg(HostTl::kSchemeLayer)));
		return;
	}
	const auto statsDc = params.contains(u"stats_dc"_q)
		? params["stats_dc"].toInt()
		: 0;
	if (params.contains(u"stats_dc"_q) && statsDc <= 0) {
		reply(InvalidParams(u"stats_dc: a positive DC id"_q));
		return;
	}
	const auto callParams = params["params"].toObject();
	auto call = HostTl::EncodeCall(*function, callParams);
	if (!call.error.isEmpty()) {
		reply(InvalidParams(u"params."_q + call.error));
		return;
	}
	SendInvoke(
		session,
		method,
		callParams,
		call.data,
		call.resultType,
		statsDc,
		std::move(reply));
}

namespace {

void SendInvoke(
		not_null<Main::Session*> session,
		const QString &method,
		const QJsonObject &callParams,
		const QByteArray &data,
		const QString &type,
		MTP::DcId statsDc,
		Fn<void(QJsonObject)> reply) {
	const auto primes = int(data.size() / sizeof(mtpPrime));
	auto request = MTP::details::SerializedRequest::Prepare(primes);
	request->resize(request->size() + primes);
	std::memcpy(
		request->data() + request->size() - primes,
		data.constData(),
		data.size());
	const auto requestId = MTP::details::GetNextRequestId();
	const auto weak = base::make_weak(session);
	const auto release = [=] {
		if (const auto strong = statsDc ? weak.get() : nullptr) {
			strong->api().unregisterStatsRequest(statsDc, requestId);
		}
	};
	if (statsDc) {
		session->api().registerStatsRequest(statsDc, requestId);
	}
	auto done = [=](const MTP::Response &response) {
		release();
		const auto bytes = QByteArray(
			reinterpret_cast<const char*>(response.reply.constData()),
			response.reply.size() * sizeof(mtpPrime));
		const auto decoded = HostTl::Decode(bytes, type);
		if (!decoded.error.isEmpty()) {
			reply(QJsonObject{ { "error", QJsonObject{
				{ "code", -32603 },
				{ "message", u"undecodable_result"_q },
				{ "data", QJsonObject{ { "detail", decoded.error } } },
			} } });
			return true;
		}
		if (type == u"Updates"_q) {
			auto updates = MTPUpdates();
			auto from = response.reply.constData();
			if (updates.read(from, from + response.reply.size())) {
				session->api().applyUpdates(updates);
			}
		} else if (const auto feed = Host::ReadFeedSettingsResult(
				method,
				bytes)) {
			session->api().newsSettings().apply(*feed);
		} else if (const auto agent = Host::ReadAgentSettingsResult(
				method,
				bytes)) {
			session->api().agentProviders().apply(
				MTP_updateAgentSettings(*agent).c_updateAgentSettings());
		} else if (method == u"account.updateNotifySettings"_q
			&& !response.reply.isEmpty()
			&& response.reply[0] == mtpc_boolTrue) {
			if (const auto call = Host::ReadNotifySettingsCall(data)) {
				session->data().notifySettings().apply(
					call->peer,
					call->settings);
			}
		} else if (IsOwnDeletion(method)
			|| (Host::ClassifyAffectedCall(method)
				== Host::AffectedCall::Read)) {
			const auto offset = IsOwnDeletion(method)
				? ApplyOwnDeletion(
					session,
					method,
					callParams,
					response.reply)
				: ApplyAffectedRead(session, response.reply, callParams);
			if (offset > 0) {
				SendInvoke(
					session,
					method,
					callParams,
					data,
					type,
					statsDc,
					reply);
				return true;
			}
		}
		reply(Result(QJsonObject{ { "result", decoded.value } }));
		return true;
	};
	auto fail = [=](const MTP::Error &error, const MTP::Response &) {
		release();
		reply(Error(
			error.type(),
			u"Telegram answered %1 %2"_q.arg(error.code()).arg(error.type()),
			QJsonObject{
				{ "rpc_code", error.code() },
				{ "rpc_type", error.type() },
			}));
		return true;
	};
	session->mtp().sendSerialized(
		requestId,
		std::move(request),
		MTP::ResponseHandler{ std::move(done), std::move(fail) },
		statsDc ? MTP::ShiftDcId(statsDc, MTP::kStatsDcShift) : 0,
		0,
		0);
}

} // namespace

void HostApi::dropClient(const void *client) {
	for (auto i = _subscriptions.begin(); i != _subscriptions.end();) {
		if (i->client == client) {
			i = _subscriptions.erase(i);
		} else {
			++i;
		}
	}
	for (const auto &download : _downloads) {
		if (download->client == client) {
			download->client = nullptr;
		}
	}
}

QJsonObject HostApi::whoami() const {
	const auto session = ActiveSession();
	if (!session) {
		return Error(
			u"not_logged_in"_q,
			u"Tlgrm is not logged in to any account"_q);
	}
	return Result(Identity(session));
}

QJsonObject HostApi::state() const {
	const auto session = ActiveSession();
	auto result = QJsonObject{
		{ "logged_in", session != nullptr },
		{ "account", session
			? QJsonValue(AccountName(session))
			: QJsonValue(QJsonValue::Null) },
		{ "tools_account", (_server && _server->session())
			? QJsonValue(AccountName(_server->session()))
			: QJsonValue(QJsonValue::Null) },
		{ "passcode_locked", Core::App().passcodeLocked() },
	};
	if (session) {
		const auto dcstate = session->account().mtp().dcstate();
		if (dcstate == MTP::ConnectedState) {
			result["connection"] = u"online"_q;
		} else if (dcstate < 0) {
			result["connection"] = u"waiting"_q;
			result["retry_in"] = (-dcstate) / 1000 + 1;
		} else {
			result["connection"] = u"connecting"_q;
		}
	}
	return Result(result);
}

QJsonObject HostApi::accounts() const {
	const auto &domain = Core::App().domain();
	return Result(QJsonObject{
		{ "accounts", AccountRows() },
		{ "can_add_account", int(domain.accounts().size())
			< domain.maxAccounts() },
	});
}

QJsonObject HostApi::switchAccount(const QJsonObject &params) {
	auto &domain = Core::App().domain();
	const auto ordered = domain.orderedAccounts();
	const auto value = params["account"];
	const auto text = value.isString()
		? value.toString().trimmed()
		: QString::number(value.toVariant().toLongLong());
	if (value.isUndefined() || value.isNull() || text.isEmpty()) {
		return Error(
			u"invalid_params"_q,
			u"account is required: an index, a user id or @username"_q);
	}

	auto target = (Main::Account*)nullptr;
	auto number = false;
	const auto id = text.toLongLong(&number);
	if (number && id >= 1 && id <= qint64(ordered.size())) {
		target = ordered[id - 1];
	} else {
		const auto username = text.startsWith('@') ? text.mid(1) : text;
		for (const auto &account : ordered) {
			if (!account->sessionExists()) {
				continue;
			}
			const auto user = account->session().user();
			if ((number && peerToUser(user->id).bare == uint64(id))
				|| (!number
					&& !username.isEmpty()
					&& !user->username().compare(
						username,
						Qt::CaseInsensitive))) {
				target = account;
				break;
			}
		}
	}
	if (!target || !target->sessionExists()) {
		return Error(
			u"unknown_account"_q,
			QString("No signed-in account matches '%1'").arg(text),
			QJsonObject{ { "accounts", AccountRows() } });
	}
	if (Core::App().passcodeLocked()) {
		return Error(
			u"switch_refused"_q,
			u"Tlgrm is locked by its passcode"_q,
			QJsonObject{ { "reason", u"passcode_locked"_q } });
	}

	const auto session = &target->session();
	const auto switched = (&domain.active() != target);
	if (switched) {
		domain.maybeActivate(not_null(target));
		if (&domain.active() != target) {
			// maybeActivate waits on the window's leave-section confirmation; it is never answered here.
			return Error(
				u"switch_refused"_q,
				u"The window asks to confirm leaving its current section "
				"first; that box is open and nothing was switched"_q,
				QJsonObject{ { "reason", u"needs_confirmation"_q } });
		}
	}
	auto result = Identity(session);
	result["switched"] = switched;
	return Result(result);
}

} // namespace MCP
