// This file is part of Telegram Desktop MCP integration.
//
// For license and copyright information please follow this link:
// https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL

#pragma once

#include "scheme.h"

#include <QtCore/QJsonObject>

#include <optional>

namespace MCP::Host {

struct NotifySettingsCall {
	MTPInputNotifyPeer peer;
	MTPPeerNotifySettings settings;
};

[[nodiscard]] std::optional<NotifySettingsCall> ReadNotifySettingsCall(
	const QByteArray &call);

enum class AffectedCall {
	None,
	Deletion,
	Read,
};

[[nodiscard]] AffectedCall ClassifyAffectedCall(const QString &method);

[[nodiscard]] std::optional<MTPFeedSettings> ReadFeedSettingsResult(
	const QString &method,
	const QByteArray &reply);

[[nodiscard]] std::optional<MTPagent_Settings> ReadAgentSettingsResult(
	const QString &method,
	const QByteArray &reply);

[[nodiscard]] QJsonObject TranscriptionEvent(
	const QString &peer,
	const MTPDupdateTranscribedAudio &data);
[[nodiscard]] QJsonObject TranscriptionEvent(
	const MTPDupdateTranscribedAudioFile &data);

} // namespace MCP::Host
