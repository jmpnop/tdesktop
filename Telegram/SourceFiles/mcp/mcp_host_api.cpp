// This file is part of Telegram Desktop MCP integration.
//
// For license and copyright information please follow this link:
// https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL

#include "mcp/mcp_host_api.h"

#include "mcp/mcp_server.h"
#include "core/application.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "main/main_account.h"
#include "main/main_domain.h"
#include "main/main_session.h"
#include "mtproto/facade.h"
#include "mtproto/mtp_instance.h"
#include "window/window_controller.h"

#include <QtCore/QDateTime>
#include <QtCore/QJsonArray>
#include <QtCore/QUuid>

namespace MCP {
namespace {

constexpr auto kHostErrorCode = -32010;
constexpr auto kMaxQueuedEvents = 100;
constexpr auto kAccountChanged = "accountChanged";

[[nodiscard]] QJsonObject Result(QJsonObject value) {
	return QJsonObject{ { "result", std::move(value) } };
}

[[nodiscard]] QJsonObject Error(
		const QString &name,
		const QString &message,
		QJsonObject data = QJsonObject()) {
	data["detail"] = message;
	return QJsonObject{ { "error", QJsonObject{
		{ "code", kHostErrorCode },
		{ "message", name },
		{ "data", data },
	} } };
}

[[nodiscard]] QString AccountName(not_null<Main::Session*> session) {
	const auto user = session->user();
	const auto username = user->username();
	return username.isEmpty()
		? u"id:"_q + QString::number(peerToUser(user->id).bare)
		: '@' + username;
}

[[nodiscard]] QString AccountName(Main::Session *session) {
	return session ? AccountName(not_null(session)) : QString();
}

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
		{ "name", user->name() },
		{ "phone", MaskedPhone(user->phone()) },
	};
}

[[nodiscard]] Main::Session *ActiveSession() {
	const auto &domain = Core::App().domain();
	return domain.started() ? domain.active().maybeSession() : nullptr;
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

} // namespace

HostApi::HostApi(Server *server)
: _server(server) {
	Core::App().domain().activeSessionValue(
	) | rpl::on_next([=](Main::Session *session) {
		const auto account = AccountName(session);
		if (account == _lastAccount) {
			return;
		}
		const auto previous = std::exchange(_lastAccount, account);
		push(QJsonObject{
			{ "kind", QString::fromLatin1(kAccountChanged) },
			{ "account", account.isEmpty()
				? QJsonValue(QJsonValue::Null)
				: QJsonValue(account) },
			{ "previous", previous.isEmpty()
				? QJsonValue(QJsonValue::Null)
				: QJsonValue(previous) },
			{ "at", QDateTime::currentSecsSinceEpoch() },
		});
	}, _lifetime);
}

HostApi::~HostApi() = default;

bool HostApi::Handles(const QString &method) {
	return method.startsWith(u"host."_q);
}

QJsonObject HostApi::call(
		const QString &method,
		const QJsonObject &params,
		const void *client) {
	if (method == u"host.session.whoami"_q) {
		return whoami();
	} else if (method == u"host.session.state"_q) {
		return state();
	} else if (method == u"host.session.accounts"_q) {
		return accounts();
	} else if (method == u"host.session.switch"_q) {
		return switchAccount(params);
	} else if (method == u"host.events.subscribe"_q) {
		return subscribe(params, client);
	} else if (method == u"host.events.poll"_q) {
		return poll(params, client);
	} else if (method == u"host.events.unsubscribe"_q) {
		return unsubscribe(params, client);
	}
	return QJsonObject{ { "error", QJsonObject{
		{ "code", -32601 },
		{ "message", u"Method not found: "_q + method },
	} } };
}

void HostApi::dropClient(const void *client) {
	for (auto i = _subscriptions.begin(); i != _subscriptions.end();) {
		if (i->client == client) {
			i = _subscriptions.erase(i);
		} else {
			++i;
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

QJsonObject HostApi::subscribe(
		const QJsonObject &params,
		const void *client) {
	const auto kind = params["kind"].toString();
	if (kind != QString::fromLatin1(kAccountChanged)) {
		return Error(
			u"invalid_params"_q,
			u"kind must be \"accountChanged\"; no other kind exists yet"_q);
	}
	const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
	_subscriptions.insert(id, Subscription{ .client = client, .kind = kind });
	return Result(QJsonObject{
		{ "subscription", id },
		{ "kind", kind },
	});
}

QJsonObject HostApi::poll(const QJsonObject &params, const void *client) {
	const auto id = params["subscription"].toString();
	const auto i = _subscriptions.find(id);
	if (i == _subscriptions.end() || i->client != client) {
		return Error(
			u"unknown_subscription"_q,
			u"No such subscription on this connection"_q);
	}
	auto events = QJsonArray();
	for (auto &event : i->queue) {
		events.append(std::move(event));
	}
	i->queue.clear();
	auto result = QJsonObject{
		{ "subscription", id },
		{ "events", events },
	};
	if (i->dropped) {
		result["dropped"] = std::exchange(i->dropped, 0);
	}
	return Result(result);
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
	_subscriptions.erase(i);
	return Result(QJsonObject{ { "subscription", id } });
}

void HostApi::push(const QJsonObject &event) {
	const auto kind = event["kind"].toString();
	for (auto &subscription : _subscriptions) {
		if (subscription.kind != kind) {
			continue;
		}
		subscription.queue.push_back(event);
		if (subscription.queue.size() > kMaxQueuedEvents) {
			subscription.queue.pop_front();
			++subscription.dropped;
		}
	}
}

} // namespace MCP
