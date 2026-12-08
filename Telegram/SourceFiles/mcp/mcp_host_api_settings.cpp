// This file is part of Telegram Desktop MCP integration.
//
// For license and copyright information please follow this link:
// https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL

#include "mcp/mcp_host_api.h"

#include "mcp/mcp_host_api_common.h"
#include "data/data_auto_download.h"
#include "main/main_session_settings.h"

namespace MCP {
namespace {

using namespace Host;

struct SettingKey {
	QString key;
	QString type;
	double min = 0.;
	double max = 0.;
	Fn<QJsonValue(not_null<Main::Session*>)> get;
	Fn<void(not_null<Main::Session*>, const QJsonValue&)> set;
};

[[nodiscard]] const std::vector<SettingKey> &Keys() {
	static const auto result = [] {
		using namespace ::Data::AutoDownload;
		const auto sources = std::array{
			std::pair{ Source::User, "private_chats" },
			std::pair{ Source::Group, "groups" },
			std::pair{ Source::Channel, "channels" },
		};
		const auto types = std::array{
			std::pair{ Type::Photo, "photo" },
			std::pair{ Type::AutoPlayVideo, "video" },
			std::pair{ Type::VoiceMessage, "voice_message" },
			std::pair{ Type::AutoPlayVideoMessage, "video_message" },
			std::pair{ Type::Music, "music" },
			std::pair{ Type::AutoPlayGIF, "gif" },
			std::pair{ Type::File, "file" },
		};
		auto list = std::vector<SettingKey>();
		for (const auto &[source, sourceName] : sources) {
			for (const auto &[type, typeName] : types) {
				list.push_back({
					.key = u"autoDownload.%1.%2"_q
						.arg(QLatin1String(sourceName))
						.arg(QLatin1String(typeName)),
					.type = u"bytes"_q,
					.max = double(kMaxBytesLimit),
					.get = [=](not_null<Main::Session*> session) {
						return QJsonValue(double(session->settings()
							.autoDownload().bytesLimit(source, type)));
					},
					.set = [=](
							not_null<Main::Session*> session,
							const QJsonValue &value) {
						session->settings().autoDownload().setBytesLimit(
							source,
							type,
							int64(value.toDouble()));
						session->saveSettingsDelayed();
					},
				});
			}
		}
		return list;
	}();
	return result;
}

[[nodiscard]] const SettingKey *FindKey(const QString &key) {
	for (const auto &entry : Keys()) {
		if (entry.key == key) {
			return &entry;
		}
	}
	return nullptr;
}

[[nodiscard]] QJsonObject Row(
		const SettingKey &entry,
		not_null<Main::Session*> session) {
	return QJsonObject{
		{ "key", entry.key },
		{ "type", entry.type },
		{ "value", entry.get(session) },
		{ "min", entry.min },
		{ "max", entry.max },
	};
}

} // namespace

QJsonObject HostApi::settingsCall(
		const QString &action,
		const QJsonObject &params) {
	const auto session = ActiveSession();
	if (!session) {
		return Error(u"not_logged_in"_q, u"Tlgrm is not logged in"_q);
	} else if (action == u"list"_q) {
		auto rows = QJsonArray();
		for (const auto &entry : Keys()) {
			rows.append(Row(entry, session));
		}
		return Result(QJsonObject{ { "settings", rows } });
	}
	const auto key = params["key"].toString();
	const auto entry = FindKey(key);
	if (!entry) {
		return InvalidParams(u"key: unknown setting \"%1\"; see host.settings.list"_q
			.arg(key));
	} else if (action == u"get"_q) {
		return Result(Row(*entry, session));
	}
	const auto value = params["value"];
	const auto number = value.toDouble(-1.);
	if (!value.isDouble()
		|| number != double(int64(number))
		|| number < entry->min
		|| number > entry->max) {
		return InvalidParams(u"value: %1 must be an integer from %2 to %3"_q
			.arg(key)
			.arg(int64(entry->min))
			.arg(int64(entry->max)));
	}
	entry->set(session, value);
	return Result(Row(*entry, session));
}

} // namespace MCP
