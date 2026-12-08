// This file is part of Telegram Desktop MCP integration.
//
// For license and copyright information please follow this link:
// https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL

#include "mcp/mcp_host_api.h"

#include "mcp/mcp_host_api_common.h"
#include "wallet/wallet_session.h"
#include "wallet/wallet_ton_connect_bot.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"

namespace MCP {
namespace {

using namespace Host;

constexpr auto kTeleBoxName = "TeleBox";
constexpr auto kSignDomain = "telebox";
constexpr auto kMaxNote = 300;
constexpr auto kMaxMessages = 4;

[[nodiscard]] QString PresenceName(Wallet::Presence presence) {
	using Presence = Wallet::Presence;
	switch (presence) {
	case Presence::Unknown: return u"unknown"_q;
	case Presence::Provisioning: return u"provisioning"_q;
	case Presence::Missing: return u"missing"_q;
	case Presence::Unavailable: return u"unavailable"_q;
	case Presence::AddressUnreadable: return u"address_unreadable"_q;
	case Presence::Ready: return u"ready"_q;
	}
	return u"unknown"_q;
}

[[nodiscard]] QJsonObject Unavailable(const QString &reason) {
	return Error(
		u"wallet_unavailable"_q,
		u"The wallet cannot take requests: "_q + reason,
		QJsonObject{ { "reason", reason } });
}

[[nodiscard]] std::optional<QString> OptionalString(const QJsonValue &value) {
	return value.isString()
		? std::make_optional(value.toString())
		: std::nullopt;
}

[[nodiscard]] std::shared_ptr<Main::SessionShow> ShowFor(
		not_null<Main::Session*> session) {
	const auto window = Core::App().activePrimaryWindow();
	const auto controller = window ? window->sessionController() : nullptr;
	return (controller && &controller->session() == session)
		? controller->uiShow()
		: nullptr;
}

} // namespace

QJsonObject HostApi::vaultAddresses() const {
	const auto session = ActiveSession();
	if (!session) {
		return Error(u"not_logged_in"_q, u"Tlgrm is not logged in"_q);
	}
	auto &wallet = session->wallet();
	const auto presence = wallet.presenceCurrent();
	const auto address = wallet.address();
	if (presence != Wallet::Presence::Ready || !address) {
		return Unavailable(PresenceName(presence));
	}
	return Result(QJsonObject{
		{ "addresses", QJsonArray{ QJsonObject{
			{ "address", *address },
			{ "friendly", wallet.addressFriendly(false) },
			{ "friendly_bounceable", wallet.addressFriendly(true) },
			{ "public_key", QString::fromLatin1(wallet.publicKey().toHex()) },
			{ "network", u"-239"_q },
		} } },
	});
}

void HostApi::vaultRequest(
		const QJsonObject &params,
		bool signs,
		Fn<void(QJsonObject)> reply) {
	const auto session = ActiveSession();
	if (!session) {
		reply(Error(u"not_logged_in"_q, u"Tlgrm is not logged in"_q));
		return;
	}
	_vaultReleased = nullptr;
	if (_vault) {
		reply(Error(
			u"busy"_q,
			u"Another vault request is waiting for the user"_q));
		return;
	}
	const auto note = params["description"].toString().left(kMaxNote);
	auto args = Wallet::TonConnectBotArgs{
		.name = QString::fromLatin1(kTeleBoxName),
		.note = note,
		.current = [=] { return ActiveSession() == session; },
	};
	if (signs) {
		const auto payload = params["payload"].toObject();
		const auto type = payload["type"].toString();
		using Type = Wallet::TonConnectSignDataType;
		auto data = Wallet::TonConnectBotSignData();
		if (type == u"text"_q && payload["text"].isString()) {
			data.type = Type::Text;
			data.text = payload["text"].toString();
		} else if (type == u"binary"_q && payload["bytes"].isString()) {
			data.type = Type::Binary;
			data.bytes = payload["bytes"].toString();
		} else if (type == u"cell"_q
			&& payload["cell"].isString()
			&& payload["schema"].isString()) {
			data.type = Type::Cell;
			data.cell = payload["cell"].toString();
			data.schema = payload["schema"].toString();
		} else {
			reply(InvalidParams(u"payload: {type:\"text\",text} | "
				"{type:\"binary\",bytes} | {type:\"cell\",cell,schema}"_q));
			return;
		}
		args.signData = std::move(data);
		args.domain = QString::fromLatin1(kSignDomain);
	} else {
		const auto list = params["messages"].toArray();
		if (list.isEmpty() || list.size() > kMaxMessages) {
			reply(InvalidParams(u"messages: 1 to 4 messages"_q));
			return;
		}
		auto transaction = Wallet::TonConnectBotTransaction();
		for (const auto &value : list) {
			const auto message = value.toObject();
			const auto amount = message["amount"].toString();
			auto digits = false;
			amount.toULongLong(&digits);
			if (message["address"].toString().isEmpty() || !digits) {
				reply(InvalidParams(u"messages: each needs address and "
					"amount as a nanoton decimal string"_q));
				return;
			}
			transaction.messages.push_back({
				.address = message["address"].toString(),
				.amount = amount,
				.payload = OptionalString(message["payload"]),
				.stateInit = OptionalString(message["state_init"]),
			});
		}
		if (const auto until = params["valid_until"].toInteger()) {
			transaction.validUntil = TimeId(until);
		}
		args.transaction = std::move(transaction);
	}
	const auto presence = session->wallet().presenceCurrent();
	if (presence != Wallet::Presence::Ready) {
		reply(Unavailable(PresenceName(presence)));
		return;
	}
	args.show = ShowFor(session);
	if (!args.show) {
		reply(Unavailable(u"no_window"_q));
		return;
	}
	args.done = [=](Wallet::TonConnectBotOutcome outcome) {
		_vaultReleased = base::take(_vault);
		using Outcome = Wallet::TonConnectBotResult;
		switch (outcome.result) {
		case Outcome::Signed: {
			const auto &signature = outcome.signature;
			reply(Result(QJsonObject{
				{ "signature", QString::fromLatin1(
					signature.signature.toBase64()) },
				{ "public_key", QString::fromLatin1(
					signature.publicKey.toHex()) },
				{ "address", signature.address },
				{ "timestamp", double(signature.timestamp) },
				{ "domain", QString::fromLatin1(kSignDomain) },
			}));
		} break;
		case Outcome::Sent:
			reply(Result(QJsonObject{
				{ "boc", outcome.signedBoc },
				{ "hash", QString::fromUtf8(outcome.messageHash) },
				{ "address", outcome.signature.address },
			}));
			break;
		case Outcome::Declined:
			reply(Error(u"declined"_q, u"The user declined"_q));
			break;
		case Outcome::Refused:
			reply(Error(
				u"refused"_q,
				u"The wallet refused the request as invalid or expired"_q));
			break;
		case Outcome::Failed:
			reply(Error(
				u"failed"_q,
				u"The request failed; a send may still have landed"_q));
			break;
		}
	};
	_vault = std::make_unique<Wallet::TonConnectBotRequest>(std::move(args));
	_vault->start();
}

} // namespace MCP
