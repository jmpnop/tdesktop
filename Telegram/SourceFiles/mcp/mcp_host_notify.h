// This file is part of Telegram Desktop MCP integration.
//
// For license and copyright information please follow this link:
// https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL

#pragma once

#include "scheme.h"

#include <optional>

namespace MCP::Host {

struct NotifySettingsCall {
	MTPInputNotifyPeer peer;
	MTPPeerNotifySettings settings;
};

[[nodiscard]] std::optional<NotifySettingsCall> ReadNotifySettingsCall(
	const QByteArray &call);

[[nodiscard]] std::optional<MTPFeedSettings> ReadFeedSettingsResult(
	const QString &method,
	const QByteArray &reply);

} // namespace MCP::Host
