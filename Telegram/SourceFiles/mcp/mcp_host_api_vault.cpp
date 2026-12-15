// This file is part of Telegram Desktop MCP integration.
//
// For license and copyright information please follow this link:
// https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL

#include "mcp/mcp_host_api.h"

#include "mcp/mcp_host_api_common.h"
#include "api/api_premium.h"
#include "base/unixtime.h"
#include "boxes/star_gift_cover_box.h"
#include "boxes/transfer_gift_box.h"
#include "data/data_star_gift.h"
#include "lang/lang_keys.h"
#include "mtproto/details/mtproto_serialized_request.h"
#include "mtproto/mtp_instance.h"
#include "ui/layers/generic_box.h"
#include "ui/text/text_utilities.h"
#include "ui/widgets/labels.h"
#include "styles/style_boxes.h"
#include "styles/style_layers.h"
#include "wallet/wallet_session.h"
#include "wallet/wallet_ton_connect_bot.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"

#include <cstring>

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

[[nodiscard]] Window::SessionController *ControllerFor(
		not_null<Main::Session*> session) {
	const auto window = Core::App().activePrimaryWindow();
	const auto controller = window ? window->sessionController() : nullptr;
	return (controller && &controller->session() == session)
		? controller
		: nullptr;
}

struct ResolvedGift {
	QString slug;
	QString title;
	int num = 0;
	std::optional<Data::UniqueGift> unique;
};

[[nodiscard]] MTP::details::SerializedRequest SerializedCall(
		const QByteArray &data) {
	const auto primes = int(data.size() / sizeof(mtpPrime));
	auto request = MTP::details::SerializedRequest::Prepare(primes);
	request->resize(request->size() + primes);
	std::memcpy(
		request->data() + request->size() - primes,
		data.constData(),
		data.size());
	return request;
}

[[nodiscard]] QJsonObject Cancelled() {
	return Error(u"cancelled"_q, u"The request was cancelled"_q);
}

} // namespace

struct VaultWithdraw {
	base::weak_qptr<Ui::BoxContent> box;
	std::shared_ptr<Ui::Show> show;
	Fn<void(QJsonObject)> reply;
	bool started = false;
	bool sending = false;
};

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
	if (_vault || _withdraw) {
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
	_vaultReply = std::move(reply);
	args.done = [=](Wallet::TonConnectBotOutcome outcome) {
		_vaultReleased = base::take(_vault);
		const auto reply = base::take(_vaultReply);
		if (!reply) {
			return;
		}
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

void HostApi::vaultWithdraw(
		const QJsonObject &params,
		bool gift,
		Fn<void(QJsonObject)> reply) {
	const auto session = ActiveSession();
	if (!session) {
		reply(Error(u"not_logged_in"_q, u"Tlgrm is not logged in"_q));
		return;
	}
	_vaultReleased = nullptr;
	if (_vault || _withdraw) {
		reply(Error(
			u"busy"_q,
			u"Another vault request is waiting for the user"_q));
		return;
	}
	auto call = QJsonObject();
	const auto method = gift
		? u"payments.withdrawStarGift"_q
		: u"payments.withdrawStarsRevenueToWallet"_q;
	if (gift) {
		if (!params["stargift"].isObject()) {
			reply(InvalidParams(u"stargift: an InputSavedStarGift"_q));
			return;
		}
		call["stargift"] = params["stargift"];
		if (params["keep_on_profile"].toBool()) {
			call["keep_on_profile"] = true;
		}
	} else {
		if (!params["peer"].isObject()) {
			reply(InvalidParams(u"peer: an InputPeer"_q));
			return;
		}
		call["ton"] = true;
		call["peer"] = params["peer"];
		if (params.contains(u"amount"_q)) {
			auto digits = false;
			params["amount"].toString().toULongLong(&digits);
			if (!digits) {
				reply(InvalidParams(
					u"amount: a nanoton decimal string"_q));
				return;
			}
			call["amount"] = params["amount"];
		}
	}
	const auto function = HostTl::FindFunction(method);
	auto probe = call;
	probe["tmp_password"] = QString();
	if (const auto encoded = HostTl::EncodeCall(*function, probe)
		; !encoded.error.isEmpty()) {
		reply(InvalidParams(encoded.error));
		return;
	}
	auto &wallet = session->wallet();
	const auto presence = wallet.presenceCurrent();
	if (presence != Wallet::Presence::Ready || !wallet.address()) {
		reply(Unavailable(PresenceName(presence)));
		return;
	}
	const auto controller = ControllerFor(session);
	if (!controller) {
		reply(Unavailable(u"no_window"_q));
		return;
	}
	const auto address = wallet.addressFriendly(false);
	const auto note = params["description"].toString().left(kMaxNote);
	const auto keepOnProfile = params["keep_on_profile"].toBool();
	const auto state = std::make_shared<VaultWithdraw>();
	state->show = controller->uiShow();
	state->reply = std::move(reply);
	_withdraw = state;
	const auto finish = [=](QJsonObject result) {
		if (_withdraw == state) {
			_withdraw = nullptr;
		}
		if (const auto reply = base::take(state->reply)) {
			reply(std::move(result));
		}
		if (const auto box = state->box.get()) {
			box->closeBox();
		}
	};
	const auto show = [=](
			QJsonObject call,
			std::shared_ptr<ResolvedGift> resolved) {
		if (_withdraw != state || !state->reply) {
			return;
		}
		const auto send = [=](
				const QByteArray &tmpPassword,
				Fn<void()> done,
				Fn<void(const MTP::Error &)> fail) {
			auto full = call;
			full["tmp_password"] = QString::fromLatin1(
				tmpPassword.toBase64());
			const auto encoded = HostTl::EncodeCall(*function, full);
			state->sending = true;
			session->mtp().sendSerialized(
				MTP::details::GetNextRequestId(),
				SerializedCall(encoded.data),
				MTP::ResponseHandler{ [=](const MTP::Response &response) {
					const auto &primes = response.reply;
					if (!primes.isEmpty() && primes[0] == mtpc_boolTrue) {
						done();
					} else {
						fail(MTP::Error::Local(
							u"WITHDRAW_FALSE"_q,
							method + u" returned false"_q));
					}
					return true;
				}, [=](const MTP::Error &error, const MTP::Response &) {
					fail(error);
					return true;
				} },
				0,
				0,
				0);
		};
		controller->show(Box([=](not_null<Ui::GenericBox*> box) {
			state->box = box;
			box->setTitle(resolved
				? tr::lng_wallet_withdraw_gift_title()
				: tr::lng_wallet_withdraw_revenue_title());
			if (resolved) {
				if (resolved->unique) {
					box->addRow(
						object_ptr<Ui::UniqueGiftCoverWidget>(
							box,
							rpl::single(Ui::UniqueGiftCover{
								*resolved->unique,
							}),
							Ui::UniqueGiftCoverArgs()),
						style::margins());
				}
				box->addRow(object_ptr<Ui::FlatLabel>(
					box,
					rpl::single(tr::bold(u"%1 #%2"_q
						.arg(resolved->title)
						.arg(resolved->num))),
					st::boxLabel));
				box->addRow(object_ptr<Ui::FlatLabel>(
					box,
					tr::lng_wallet_withdraw_to(
						lt_address,
						rpl::single(tr::bold(address)),
						tr::marked),
					st::boxLabel));
				box->addRow(object_ptr<Ui::FlatLabel>(
					box,
					(keepOnProfile
						? tr::lng_wallet_withdraw_keep_yes()
						: tr::lng_wallet_withdraw_keep_no()),
					st::boxLabel));
				box->addRow(object_ptr<Ui::FlatLabel>(
					box,
					tr::lng_wallet_withdraw_requested(
						lt_name,
						rpl::single(QString::fromLatin1(kTeleBoxName))),
					st::boxDividerLabel));
			} else {
				box->addRow(object_ptr<Ui::FlatLabel>(
					box,
					tr::lng_wallet_withdraw_request_text(
						lt_name,
						rpl::single(tr::bold(
							QString::fromLatin1(kTeleBoxName))),
						lt_address,
						rpl::single(tr::bold(address)),
						tr::marked),
					st::boxLabel));
			}
			if (!note.isEmpty()) {
				box->addRow(object_ptr<Ui::FlatLabel>(
					box,
					tr::lng_wallet_connect_request_note(
						lt_text,
						rpl::single(note)),
					st::boxDividerLabel));
			}
			box->addButton(tr::lng_continue(), [=] {
				if (state->started) {
					return;
				}
				state->started = true;
				RequestWithGiftPassword(controller, box, {
					.send = send,
					.succeeded = [=] {
						auto result = QJsonObject{
							{ "withdrawn", true },
							{ "address", address },
						};
						if (resolved) {
							result["slug"] = resolved->slug;
							result["title"] = resolved->title;
							result["num"] = resolved->num;
						}
						finish(Result(result));
					},
					.failed = [=](const MTP::Error &error) {
						finish(Error(
							error.type(),
							u"Telegram answered %1 %2"_q
								.arg(error.code())
								.arg(error.type()),
							QJsonObject{
								{ "rpc_code", error.code() },
								{ "rpc_type", error.type() },
							}));
					},
					.dismissed = [=] {
						finish(Error(
							u"declined"_q,
							u"The user declined"_q));
					},
				});
			});
			box->addButton(tr::lng_cancel(), [=] {
				box->closeBox();
			});
			box->boxClosing() | rpl::on_next([=] {
				if (!state->sending) {
					finish(Error(u"declined"_q, u"The user declined"_q));
				}
			}, box->lifetime());
		}));
	};
	if (!gift) {
		show(call, nullptr);
		return;
	}
	const auto resolve = HostTl::EncodeCall(
		*HostTl::FindFunction(u"payments.getSavedStarGift"_q),
		QJsonObject{ { "stargift", QJsonArray{ params["stargift"] } } });
	if (!resolve.error.isEmpty()) {
		finish(InvalidParams(u"stargift: "_q + resolve.error));
		return;
	}
	session->mtp().sendSerialized(
		MTP::details::GetNextRequestId(),
		SerializedCall(resolve.data),
		MTP::ResponseHandler{ [=](const MTP::Response &response) {
			auto result = MTPpayments_SavedStarGifts();
			auto from = response.reply.constData();
			const auto till = from + response.reply.size();
			if (!result.read(from, till)) {
				finish(Error(
					u"no_such_gift"_q,
					u"Telegram's answer for the gift did not parse"_q));
				return true;
			}
			const auto &data = result.data();
			session->data().processUsers(data.vusers());
			session->data().processChats(data.vchats());
			const auto &gifts = data.vgifts().v;
			if (gifts.isEmpty()
				|| gifts.front().data().vgift().type()
					!= mtpc_starGiftUnique) {
				finish(Error(
					u"no_such_gift"_q,
					u"No collectible gift matches stargift"_q));
				return true;
			}
			const auto &saved = gifts.front().data();
			const auto &unique = saved.vgift().c_starGiftUnique();
			const auto owner = unique.vowner_id()
				? peerFromMTP(*unique.vowner_id())
				: PeerId();
			if (owner != session->userPeerId()) {
				finish(Error(
					u"not_owner"_q,
					u"The gift does not belong to the active account"_q));
				return true;
			} else if (unique.vgift_address()) {
				finish(Error(
					u"already_onchain"_q,
					u"The gift is already on the blockchain"_q));
				return true;
			}
			const auto until = saved.vcan_export_at()
				? saved.vcan_export_at()->v
				: TimeId();
			if (until > base::unixtime::now()) {
				finish(Error(
					u"export_not_yet"_q,
					u"The gift cannot be withdrawn yet"_q,
					QJsonObject{ { "until", double(until) } }));
				return true;
			}
			auto resolved = std::make_shared<ResolvedGift>();
			resolved->slug = qs(unique.vslug());
			resolved->title = qs(unique.vtitle());
			resolved->num = unique.vnum().v;
			if (const auto parsed = Api::FromTL(
					session->user(),
					gifts.front())) {
				if (parsed->info.unique) {
					resolved->unique = *parsed->info.unique;
				}
			}
			auto withdraw = call;
			withdraw["stargift"] = QJsonObject{
				{ "_", u"inputSavedStarGiftSlug"_q },
				{ "slug", resolved->slug },
			};
			show(withdraw, resolved);
			return true;
		}, [=](const MTP::Error &error, const MTP::Response &) {
			finish(Error(
				error.type(),
				u"Telegram answered %1 %2"_q
					.arg(error.code())
					.arg(error.type()),
				QJsonObject{
					{ "rpc_code", error.code() },
					{ "rpc_type", error.type() },
				}));
			return true;
		} },
		0,
		0,
		0);
}

QJsonObject HostApi::vaultCancel() {
	if (_vault && _vault->cancel()) {
		_vaultReleased = base::take(_vault);
		if (const auto reply = base::take(_vaultReply)) {
			reply(Cancelled());
		}
		return Result(QJsonObject{ { "cancelled", true } });
	} else if (const auto state = _withdraw; state && !state->sending) {
		_withdraw = nullptr;
		if (const auto reply = base::take(state->reply)) {
			reply(Cancelled());
		}
		if (const auto box = state->box.get()) {
			box->closeBox();
		}
		state->show->hideLayer();
		return Result(QJsonObject{ { "cancelled", true } });
	}
	return Result(QJsonObject{ { "cancelled", false } });
}

} // namespace MCP
