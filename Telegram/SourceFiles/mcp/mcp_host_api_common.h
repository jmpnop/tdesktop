// This file is part of Telegram Desktop MCP integration.
//
// For license and copyright information please follow this link:
// https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL

#pragma once

#include "core/application.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "main/main_account.h"
#include "main/main_domain.h"
#include "main/main_session.h"
#include "mcp/mcp_host_tl.h"

#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>

class HistoryItem;

namespace MCP::Host {

constexpr auto kHostErrorCode = -32010;

[[nodiscard]] inline QJsonObject Result(QJsonObject value) {
	return QJsonObject{ { "result", std::move(value) } };
}

[[nodiscard]] inline QJsonObject Error(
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

constexpr auto kAccountMismatchCode = -32011;

[[nodiscard]] inline QJsonObject InvalidParams(const QString &message) {
	return QJsonObject{ { "error", QJsonObject{
		{ "code", -32602 },
		{ "message", message },
	} } };
}

[[nodiscard]] inline QString AccountName(not_null<Main::Session*> session) {
	const auto user = session->user();
	const auto username = user->username();
	return username.isEmpty()
		? u"id:"_q + QString::number(peerToUser(user->id).bare)
		: '@' + username;
}

[[nodiscard]] inline QString AccountId(Main::Session *session) {
	return session
		? QString::number(peerToUser(session->user()->id).bare)
		: QString();
}

[[nodiscard]] inline QString AccountName(Main::Session *session) {
	return session ? AccountName(not_null(session)) : QString();
}

[[nodiscard]] inline Main::Session *ActiveSession() {
	const auto &domain = Core::App().domain();
	return domain.started() ? domain.active().maybeSession() : nullptr;
}

[[nodiscard]] inline QString PeerString(not_null<PeerData*> peer) {
	return QString::number(peer->id.value);
}

// A user, chat or channel peer id, or an empty PeerId when the value isn't one.
[[nodiscard]] inline PeerId PeerIdFromJson(const QJsonValue &value) {
	auto ok = false;
	const auto raw = value.isString()
		? value.toString().trimmed().toULongLong(&ok)
		: quint64(value.toVariant().toLongLong(&ok));
	const auto id = PeerId(raw);
	return (ok && raw && (peerIsUser(id) || peerIsChat(id) || peerIsChannel(id)))
		? id
		: PeerId();
}

[[nodiscard]] inline PeerData *ResolvePeer(
		not_null<Main::Session*> session,
		const QJsonValue &value) {
	const auto id = PeerIdFromJson(value);
	return id ? session->data().peerLoaded(id) : nullptr;
}

[[nodiscard]] QJsonObject MessageJson(not_null<HistoryItem*> item);

template <typename Type>
[[nodiscard]] HostTl::Decoded TlDecoded(
		const Type &value,
		const QString &type) {
	static_assert(
		tl::is_boxed_v<Type>,
		"A bare MTP value writes no constructor id: pass the boxed type.");
	auto buffer = mtpBuffer();
	value.write(buffer);
	const auto bytes = QByteArray(
		reinterpret_cast<const char*>(buffer.constData()),
		buffer.size() * sizeof(mtpPrime));
	return HostTl::Decode(bytes, type);
}

template <typename Type>
[[nodiscard]] QJsonValue TlJson(const Type &value, const QString &type) {
	auto decoded = TlDecoded(value, type);
	return decoded.error.isEmpty()
		? std::move(decoded.value)
		: QJsonValue(QJsonObject{
			{ "_", u"undecodable"_q },
			{ "error", decoded.error },
		});
}

} // namespace MCP::Host
