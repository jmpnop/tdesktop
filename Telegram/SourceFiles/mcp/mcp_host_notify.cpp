// This file is part of Telegram Desktop MCP integration.
//
// For license and copyright information please follow this link:
// https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL

#include "mcp/mcp_host_notify.h"

#include <QtCore/QJsonArray>

namespace MCP::Host {
namespace {

[[nodiscard]] bool HasPeer(const MTPInputNotifyPeer &peer) {
	const auto filled = [](const MTPInputPeer &input) {
		return input.type() != mtpc_inputPeerEmpty;
	};
	return peer.match([&](const MTPDinputNotifyPeer &data) {
		return filled(data.vpeer());
	}, [&](const MTPDinputNotifyForumTopic &data) {
		return filled(data.vpeer());
	}, [](const auto &) {
		return true;
	});
}

template <typename Result>
[[nodiscard]] std::optional<Result> ReadWhole(const QByteArray &reply) {
	const auto primes = reinterpret_cast<const mtpPrime*>(reply.constData());
	auto from = primes;
	const auto end = primes + reply.size() / sizeof(mtpPrime);
	auto result = Result();
	if (!result.read(from, end) || from != end) {
		return std::nullopt;
	}
	return result;
}

[[nodiscard]] QJsonObject TranscriptionEventBase(
		bool pending,
		uint64 transcriptionId,
		const MTPstring &text,
		const MTPVector<MTPTranscriptionTimestamp> *timestamps) {
	auto result = QJsonObject{
		{ "kind", QStringLiteral("transcription") },
		{ "transcription_id", QString::number(transcriptionId) },
		{ "pending", pending },
		{ "text", QString::fromUtf8(text.v) },
	};
	if (timestamps) {
		auto list = QJsonArray();
		for (const auto &timestamp : timestamps->v) {
			const auto &data = timestamp.data();
			list.append(QJsonObject{
				{ "offset", data.voffset().v },
				{ "time_ms", data.vtime_ms().v },
			});
		}
		result["timestamps"] = list;
	}
	return result;
}

} // namespace

std::optional<NotifySettingsCall> ReadNotifySettingsCall(
		const QByteArray &call) {
	const auto primes = reinterpret_cast<const mtpPrime*>(call.constData());
	auto from = primes;
	const auto end = primes + call.size() / sizeof(mtpPrime);
	auto peer = MTPInputNotifyPeer();
	auto input = MTPInputPeerNotifySettings();
	if (from == end
		|| mtpTypeId(*from++) != mtpc_account_updateNotifySettings
		|| !peer.read(from, end)
		|| !input.read(from, end)
		|| from != end
		|| !HasPeer(peer)) {
		return std::nullopt;
	}
	const auto &data = input.data();
	using In = MTPDinputPeerNotifySettings::Flag;
	using Out = MTPDpeerNotifySettings::Flag;
	const auto in = data.vflags().v;
	const auto out = Out(0)
		| ((in & In::f_show_previews) ? Out::f_show_previews : Out(0))
		| ((in & In::f_silent) ? Out::f_silent : Out(0))
		| ((in & In::f_mute_until) ? Out::f_mute_until : Out(0))
		| ((in & In::f_sound) ? Out::f_other_sound : Out(0))
		| ((in & In::f_stories_muted) ? Out::f_stories_muted : Out(0))
		| ((in & In::f_stories_hide_sender)
			? Out::f_stories_hide_sender
			: Out(0))
		| ((in & In::f_stories_sound) ? Out::f_stories_other_sound : Out(0));
	const auto boolOr = [](const MTPBool *value) {
		return value ? *value : MTPBool();
	};
	const auto soundOr = [](const MTPNotificationSound *value) {
		return value ? *value : MTPNotificationSound();
	};
	return NotifySettingsCall{
		.peer = peer,
		.settings = MTP_peerNotifySettings(
			MTP_flags(out),
			boolOr(data.vshow_previews()),
			boolOr(data.vsilent()),
			data.vmute_until() ? *data.vmute_until() : MTPint(),
			MTPNotificationSound(),
			MTPNotificationSound(),
			soundOr(data.vsound()),
			boolOr(data.vstories_muted()),
			boolOr(data.vstories_hide_sender()),
			MTPNotificationSound(),
			MTPNotificationSound(),
			soundOr(data.vstories_sound())),
	};
}

AffectedCall ClassifyAffectedCall(const QString &method) {
	const auto is = [&](const char *name) {
		return (method == QLatin1String(name));
	};
	if (is("channels.deleteMessages")
		|| is("messages.deleteMessages")
		|| is("messages.deleteHistory")
		|| is("messages.deleteTopicHistory")
		|| is("messages.deleteSavedHistory")
		|| is("channels.deleteParticipantHistory")) {
		return AffectedCall::Deletion;
	} else if (is("messages.readHistory")
		|| is("messages.readMessageContents")
		|| is("messages.readMentions")
		|| is("messages.readReactions")
		|| is("messages.readPollVotes")
		|| is("messages.unpinAllMessages")) {
		return AffectedCall::Read;
	}
	return AffectedCall::None;
}

std::optional<MTPFeedSettings> ReadFeedSettingsResult(
		const QString &method,
		const QByteArray &reply) {
	const auto returnsSettings = (method == QLatin1String("feed.getSettings"))
		|| (method == QLatin1String("feed.setSelectedTab"))
		|| (method == QLatin1String("feed.setExpandedView"))
		|| (method == QLatin1String("feed.setForYouSettings"));
	if (!returnsSettings) {
		return std::nullopt;
	}
	return ReadWhole<MTPFeedSettings>(reply);
}

std::optional<MTPagent_Settings> ReadAgentSettingsResult(
		const QString &method,
		const QByteArray &reply) {
	const auto returnsSettings = (method == QLatin1String("agent.getSettings"))
		|| (method == QLatin1String("agent.setModel"))
		|| (method == QLatin1String("agent.setEffort"))
		|| (method == QLatin1String("agent.connect"))
		|| (method == QLatin1String("agent.disconnect"))
		|| (method == QLatin1String("agent.setActiveProvider"));
	if (!returnsSettings) {
		return std::nullopt;
	}
	return ReadWhole<MTPagent_Settings>(reply);
}

QJsonObject TranscriptionEvent(
		const QString &peer,
		const MTPDupdateTranscribedAudio &data) {
	auto result = TranscriptionEventBase(
		data.is_pending(),
		data.vtranscription_id().v,
		data.vtext(),
		data.vtimestamps());
	result["peer"] = peer;
	result["msg_id"] = double(data.vmsg_id().v);
	return result;
}

QJsonObject TranscriptionEvent(const MTPDupdateTranscribedAudioFile &data) {
	auto result = TranscriptionEventBase(
		data.is_pending(),
		data.vtranscription_id().v,
		data.vtext(),
		data.vtimestamps());
	result["peer"] = QJsonValue(QJsonValue::Null);
	result["msg_id"] = QJsonValue(QJsonValue::Null);
	return result;
}

} // namespace MCP::Host
