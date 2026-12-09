// This file is part of Telegram Desktop MCP integration.
// Deleted channel and group listing.
//
// For license and copyright information please follow this link:
// https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL

#include "mcp_server_includes.h"

namespace MCP {

QJsonObject Server::toolListDeletedChannels(const QJsonObject &args) {
	if (!_session) {
		QJsonObject result;
		result["success"] = false;
		result["error"] = "No active session";
		return result;
	}

	QJsonArray channelsArray;

	auto scanList = [&](not_null<Dialogs::MainList*> list) {
		for (const auto &row : *list->indexed()) {
			if (!row || !row->thread()) continue;
			auto peer = row->thread()->peer();
			if (!peer) continue;

			bool isDeleted = false;
			QString type;

			if (peer->isChannel()) {
				auto channel = peer->asChannel();
				if (channel->isForbidden()) {
					isDeleted = true;
					type = channel->isMegagroup() ? "supergroup" : "channel";
				}
			} else if (peer->isChat()) {
				auto chat = peer->asChat();
				if (chat->isForbidden() || chat->isDeactivated()) {
					isDeleted = true;
					type = "group";
				}
			}

			if (!isDeleted) continue;

			QJsonObject obj;
			obj["peer_id"] = qint64(peer->id.value);
			obj["name"] = peer->name();
			obj["type"] = type;

			// Get last 5 messages as summary
			QJsonArray messagesArray;
			if (auto history = _session->data().historyLoaded(peer->id)) {
				int count = 0;
				// Iterate blocks in reverse to get newest messages first
				for (auto blockIt = history->blocks.rbegin();
					 blockIt != history->blocks.rend() && count < 5;
					 ++blockIt) {
					const auto &block = *blockIt;
					if (!block) continue;
					for (auto msgIt = block->messages.rbegin();
						 msgIt != block->messages.rend() && count < 5;
						 ++msgIt) {
						const auto &elem = *msgIt;
						auto item = elem->data();
						if (!item || item->isService()) continue;

						QJsonObject msgObj;
						msgObj["id"] = qint64(item->id.bare);
						msgObj["date"] = QDateTime::fromSecsSinceEpoch(
							item->date()).toString(Qt::ISODate);

						QString text = item->originalText().text;
						if (text.length() > 200) {
							text = text.left(200) + "...";
						}
						msgObj["text"] = text;

						if (const auto from = item->from()) {
							msgObj["from"] = from->name();
						}

						if (item->media()) {
							if (item->media()->document()) {
								msgObj["has_media"] = "document";
							} else if (item->media()->photo()) {
								msgObj["has_media"] = "photo";
							}
						}

						messagesArray.append(msgObj);
						count++;
					}
				}
			}

			obj["last_messages"] = messagesArray;
			obj["message_preview_count"] = messagesArray.size();
			channelsArray.append(obj);
		}
	};

	scanList(_session->data().chatsList());
	if (auto folder = _session->data().folderLoaded(1)) {
		scanList(folder->chatsList());
	}

	QJsonObject result;
	result["success"] = true;
	result["count"] = channelsArray.size();
	result["deleted_channels"] = channelsArray;
	return result;
}

} // namespace MCP
