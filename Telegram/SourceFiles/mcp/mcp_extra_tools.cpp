// Additional MCP tools.
//
// Was mcp_v651_tools.cpp: the name encoded the upstream Telegram version these
// tools were first written against, which says nothing about what they do and
// nothing about Tlgrm's own versioning.
// This file is part of Telegram Desktop MCP integration.
//
// For license and copyright information please follow this link:
// https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL

#include "mcp_server_includes.h"
#include "data/data_chat_filters.h"
#include "data/data_forum.h"
#include "data/data_forum_topic.h"
#include "api/api_text_entities.h"
#include "api/api_invite_links.h"
#include "api/api_peer_photo.h"
#include "api/api_user_names.h"
#include "data/data_user_names.h"
#include "data/data_group_call.h"
#include "calls/calls_instance.h"
#include "calls/calls_call.h"
#include "calls/group/calls_group_call.h"
#include "core/application.h"
#include "data/data_todo_list.h"
#include "data/stickers/data_stickers.h"
#include "data/data_document.h"
#include "tgw/tgw_media.h"

#include <QtCore/QEventLoop>

namespace MCP {

// ============================================================
// V6.5.1 FEATURE TOOLS IMPLEMENTATION (10 tools)
// ============================================================

// ---------- request_message_summary ----------
QJsonObject Server::toolRequestMessageSummary(const QJsonObject &args) {
	if (!_session) {
		QJsonObject error;
		error["error"] = "No active session";
		return error;
	}

	qint64 chatId = args.value("chat_id").toVariant().toLongLong();
	int messageId = args.value("message_id").toInt();

	if (chatId == 0 || messageId == 0) {
		QJsonObject error;
		error["error"] = "chat_id and message_id are required";
		return error;
	}

	QString language = args.value("language").toString();

	// Resolve the peer
	PeerId peerId(chatId);
	const auto peer = _session->data().peerLoaded(peerId);
	if (!peer) {
		QJsonObject error;
		error["error"] = QString("Chat %1 not found").arg(chatId);
		return error;
	}

	// Build MTP flags
	using Flag = MTPmessages_SummarizeText::Flag;
	const auto flags = language.isEmpty()
		? Flag(0)
		: Flag::f_to_lang;

	// Send async request with blocking wait
	QJsonObject result;
	bool done = false;
	QEventLoop loop;

	_session->api().request(MTPmessages_SummarizeText(
		MTP_flags(flags),
		peer->input(),
		MTP_int(messageId),
		language.isEmpty() ? MTPstring() : MTP_string(language),
		// Layer 228 added tone:flags.2?string. We do not set f_tone, so this
		// optional field is absent; the placeholder satisfies the constructor.
		MTPstring()
	)).done([&](const MTPTextWithEntities &response) {
		const auto &data = response.data();
		result["success"] = true;
		result["summary"] = qs(data.vtext());
		result["chat_id"] = chatId;
		result["message_id"] = messageId;
		if (!language.isEmpty()) {
			result["language"] = language;
		}
		done = true;
		loop.quit();
	}).fail([&](const MTP::Error &error) {
		result["success"] = false;
		result["error"] = error.type();
		if (error.type() == u"SUMMARY_FLOOD_PREMIUM"_q) {
			result["premium_required"] = true;
			result["error_description"] = "Rate limit reached. Premium subscription required for more summaries.";
		}
		done = true;
		loop.quit();
	}).send();

	// Wait with timeout
	QTimer::singleShot(15000, &loop, &QEventLoop::quit);
	if (!done) {
		loop.exec();
	}

	if (!done) {
		result["success"] = false;
		result["error"] = "Request timed out after 15 seconds";
	}

	return result;
}

// ---------- list_folders ----------
QJsonObject Server::toolListFolders(const QJsonObject &args) {
	Q_UNUSED(args);

	if (!_session) {
		QJsonObject error;
		error["error"] = "No active session";
		return error;
	}

	const auto &filters = _session->data().chatsFilters().list();
	QJsonArray folders;
	for (const auto &filter : filters) {
		if (filter.id() == 0) continue;
		QJsonObject f;
		f["id"] = filter.id();
		f["title"] = filter.title().text.text;
		f["emoji"] = filter.iconEmoji();
		f["always_count"] = (int)filter.always().size();
		f["never_count"] = (int)filter.never().size();
		f["pinned_count"] = (int)filter.pinned().size();

		QJsonArray flags;
		using Flag = Data::ChatFilter::Flag;
		if (filter.flags() & Flag::Contacts) flags.append("contacts");
		if (filter.flags() & Flag::NonContacts) flags.append("non_contacts");
		if (filter.flags() & Flag::Groups) flags.append("groups");
		if (filter.flags() & Flag::Channels) flags.append("channels");
		if (filter.flags() & Flag::Bots) flags.append("bots");
		if (filter.flags() & Flag::NoMuted) flags.append("exclude_muted");
		if (filter.flags() & Flag::NoRead) flags.append("exclude_read");
		if (filter.flags() & Flag::NoArchived) flags.append("exclude_archived");
		f["flags"] = flags;

		folders.append(f);
	}

	QJsonObject result;
	result["success"] = true;
	result["folders"] = folders;
	result["count"] = folders.size();
	return result;
}

// ---------- create_folder ----------
QJsonObject Server::toolCreateFolder(const QJsonObject &args) {
	if (!_session) {
		QJsonObject error;
		error["error"] = "No active session";
		return error;
	}

	QString title = args.value("title").toString();
	if (title.isEmpty()) {
		QJsonObject error;
		error["error"] = "title is required";
		return error;
	}

	// Generate a new filter ID (max existing + 2, skipping 0 and 1)
	const auto &filters = _session->data().chatsFilters().list();
	FilterId newId = 2;
	for (const auto &filter : filters) {
		if (filter.id() >= newId) {
			newId = filter.id() + 1;
		}
	}

	// Build flags from parameters
	using Flag = Data::ChatFilter::Flag;
	using Flags = Data::ChatFilter::Flags;
	auto filterFlags = Flags(0);
	if (args.value("include_contacts").toBool()) filterFlags |= Flag::Contacts;
	if (args.value("include_non_contacts").toBool()) filterFlags |= Flag::NonContacts;
	if (args.value("include_groups").toBool()) filterFlags |= Flag::Groups;
	if (args.value("include_channels").toBool()) filterFlags |= Flag::Channels;
	if (args.value("include_bots").toBool()) filterFlags |= Flag::Bots;
	if (args.value("exclude_muted").toBool()) filterFlags |= Flag::NoMuted;
	if (args.value("exclude_read").toBool()) filterFlags |= Flag::NoRead;
	if (args.value("exclude_archived").toBool()) filterFlags |= Flag::NoArchived;

	QString iconEmoji = args.value("icon_emoji").toString();

	// Resolve include/exclude chat IDs to History objects
	base::flat_set<not_null<History*>> always;
	base::flat_set<not_null<History*>> never;
	std::vector<not_null<History*>> pinned;

	if (args.contains("include_chat_ids")) {
		const auto ids = args.value("include_chat_ids").toArray();
		for (const auto &v : ids) {
			PeerId pid(v.toVariant().toLongLong());
			if (const auto history = _session->data().historyLoaded(pid)) {
				always.emplace(history);
			}
		}
	}
	if (args.contains("exclude_chat_ids")) {
		const auto ids = args.value("exclude_chat_ids").toArray();
		for (const auto &v : ids) {
			PeerId pid(v.toVariant().toLongLong());
			if (const auto history = _session->data().historyLoaded(pid)) {
				never.emplace(history);
			}
		}
	}

	// Create the ChatFilter
	Data::ChatFilterTitle filterTitle;
	filterTitle.text = TextWithEntities{ title };

	auto filter = Data::ChatFilter(
		newId,
		filterTitle,
		iconEmoji,
		std::nullopt, // colorIndex
		filterFlags,
		std::move(always),
		std::move(pinned),
		std::move(never));

	// Send to server
	_session->api().request(MTPmessages_UpdateDialogFilter(
		MTP_flags(MTPmessages_UpdateDialogFilter::Flag::f_filter),
		MTP_int(newId),
		filter.tl()
	)).done([session = _session](const MTPBool &) {
		session->data().chatsFilters().reload();
	}).send();

	// Also update local state
	_session->data().chatsFilters().set(std::move(filter));

	QJsonObject result;
	result["success"] = true;
	result["folder_id"] = newId;
	result["title"] = title;
	result["status"] = "Folder created";
	return result;
}

// ---------- update_folder ----------
QJsonObject Server::toolUpdateFolder(const QJsonObject &args) {
	if (!_session) {
		QJsonObject error;
		error["error"] = "No active session";
		return error;
	}

	int folderId = args.value("folder_id").toInt();
	if (folderId == 0) {
		QJsonObject error;
		error["error"] = "folder_id is required";
		return error;
	}

	// Find existing filter
	const auto &filters = _session->data().chatsFilters().list();
	const Data::ChatFilter *existing = nullptr;
	for (const auto &filter : filters) {
		if (filter.id() == folderId) {
			existing = &filter;
			break;
		}
	}

	if (!existing) {
		QJsonObject error;
		error["error"] = QString("Folder with id %1 not found").arg(folderId);
		return error;
	}

	// Build updated filter - start from existing
	auto updated = *existing;

	if (args.contains("title")) {
		Data::ChatFilterTitle newTitle;
		newTitle.text = TextWithEntities{ args.value("title").toString() };
		updated = updated.withTitle(newTitle);
	}

	// Build new flags if any flag params provided
	using Flag = Data::ChatFilter::Flag;
	auto newFlags = existing->flags();
	bool flagsChanged = false;

	const auto applyFlag = [&](const char *key, Flag flag) {
		if (args.contains(key)) {
			flagsChanged = true;
			if (args.value(key).toBool()) {
				newFlags |= flag;
			} else {
				newFlags &= ~flag;
			}
		}
	};
	applyFlag("include_contacts", Flag::Contacts);
	applyFlag("include_non_contacts", Flag::NonContacts);
	applyFlag("include_groups", Flag::Groups);
	applyFlag("include_channels", Flag::Channels);
	applyFlag("include_bots", Flag::Bots);
	applyFlag("exclude_muted", Flag::NoMuted);
	applyFlag("exclude_read", Flag::NoRead);
	applyFlag("exclude_archived", Flag::NoArchived);

	// Reconstruct filter if flags changed
	if (flagsChanged || args.contains("icon_emoji")) {
		QString iconEmoji = args.contains("icon_emoji")
			? args.value("icon_emoji").toString()
			: existing->iconEmoji();

		updated = Data::ChatFilter(
			folderId,
			args.contains("title")
				? Data::ChatFilterTitle{ TextWithEntities{ args.value("title").toString() } }
				: existing->title(),
			iconEmoji,
			existing->colorIndex(),
			flagsChanged ? newFlags : existing->flags(),
			existing->always(),
			existing->pinned(),
			existing->never());
	}

	// Send to server
	_session->api().request(MTPmessages_UpdateDialogFilter(
		MTP_flags(MTPmessages_UpdateDialogFilter::Flag::f_filter),
		MTP_int(folderId),
		updated.tl()
	)).send();

	// Update local state
	_session->data().chatsFilters().set(std::move(updated));

	QJsonObject result;
	result["success"] = true;
	result["folder_id"] = folderId;
	result["status"] = "Folder updated";
	return result;
}

// ---------- delete_folder ----------
QJsonObject Server::toolDeleteFolder(const QJsonObject &args) {
	if (!_session) {
		QJsonObject error;
		error["error"] = "No active session";
		return error;
	}

	int folderId = args.value("folder_id").toInt();
	if (folderId == 0) {
		QJsonObject error;
		error["error"] = "folder_id is required";
		return error;
	}

	// Verify folder exists
	const auto &filters = _session->data().chatsFilters().list();
	bool found = false;
	QString folderTitle;
	for (const auto &filter : filters) {
		if (filter.id() == folderId) {
			found = true;
			folderTitle = filter.title().text.text;
			break;
		}
	}

	if (!found) {
		QJsonObject error;
		error["error"] = QString("Folder with id %1 not found").arg(folderId);
		return error;
	}

	// Remove locally and from server
	_session->data().chatsFilters().remove(folderId);

	QJsonObject result;
	result["success"] = true;
	result["folder_id"] = folderId;
	result["deleted_title"] = folderTitle;
	result["status"] = "Folder deleted";
	return result;
}

// ---------- reorder_folders ----------
QJsonObject Server::toolReorderFolders(const QJsonObject &args) {
	if (!_session) {
		QJsonObject error;
		error["error"] = "No active session";
		return error;
	}

	QJsonArray folderIdsJson = args.value("folder_ids").toArray();
	if (folderIdsJson.isEmpty()) {
		QJsonObject error;
		error["error"] = "folder_ids array is required and must not be empty";
		return error;
	}

	// Parse and validate IDs
	std::vector<FilterId> order;
	order.reserve(folderIdsJson.size());
	for (const auto &v : folderIdsJson) {
		order.push_back(v.toInt());
	}

	// Verify all IDs exist
	const auto &filters = _session->data().chatsFilters().list();
	for (const auto id : order) {
		bool found = false;
		for (const auto &filter : filters) {
			if (filter.id() == id) {
				found = true;
				break;
			}
		}
		if (!found) {
			QJsonObject error;
			error["error"] = QString("Folder with id %1 not found").arg(id);
			return error;
		}
	}

	// Apply the new order
	_session->data().chatsFilters().saveOrder(order);

	QJsonObject result;
	result["success"] = true;
	result["status"] = "Folders reordered";

	// Return new order
	QJsonArray newOrder;
	for (const auto id : order) {
		newOrder.append(id);
	}
	result["new_order"] = newOrder;
	return result;
}

// ---------- transfer_group_ownership ----------
QJsonObject Server::toolTransferGroupOwnership(const QJsonObject &args) {
	if (!_session) {
		QJsonObject error;
		error["error"] = "No active session";
		return error;
	}

	qint64 chatId = args.value("chat_id").toVariant().toLongLong();
	qint64 newOwnerId = args.value("new_owner_id").toVariant().toLongLong();

	if (chatId == 0 || newOwnerId == 0) {
		QJsonObject error;
		error["error"] = "chat_id and new_owner_id are required";
		return error;
	}

	QJsonObject result;
	result["error"] = "Not implemented - requires 2FA password input which cannot be provided via MCP";
	QJsonObject info;
	info["api_call"] = "MTPchannels_EditCreator";
	info["description"] = "Transfers ownership of a group or channel to another user. "
		"This requires Two-Factor Authentication (2FA) password confirmation "
		"which must be provided interactively through the GUI.";
	info["parameters_received"] = QJsonObject{
		{"chat_id", chatId},
		{"new_owner_id", newOwnerId}
	};
	info["security_warning"] = "Ownership transfer is IRREVERSIBLE. "
		"Please use Settings > Chat Info > Transfer Ownership in the GUI.";
	result["info"] = info;
	return result;
}

// ---------- craft_star_gift ----------
QJsonObject Server::toolCraftStarGift(const QJsonObject &args) {
	if (!_session) {
		QJsonObject error;
		error["error"] = "No active session";
		return error;
	}

	QJsonArray giftIdsJson = args.value("gift_ids").toArray();
	if (giftIdsJson.isEmpty()) {
		QJsonObject error;
		error["error"] = "gift_ids array is required and must not be empty";
		return error;
	}

	// Build InputSavedStarGift vector from message IDs
	auto inputs = QVector<MTPInputSavedStarGift>();
	QJsonArray parsedIds;
	for (const auto &v : giftIdsJson) {
		int msgId = v.toInt();
		if (msgId > 0) {
			inputs.push_back(MTP_inputSavedStarGiftUser(MTP_int(msgId)));
			parsedIds.append(msgId);
		} else if (v.isString()) {
			// Slug-based identifier
			inputs.push_back(MTP_inputSavedStarGiftSlug(MTP_string(v.toString())));
			parsedIds.append(v.toString());
		}
	}

	if (inputs.isEmpty()) {
		QJsonObject error;
		error["error"] = "No valid gift IDs provided. Use message IDs (integers) or gift slugs (strings).";
		return error;
	}

	// Send craft request with blocking wait
	QJsonObject result;
	bool done = false;
	QEventLoop loop;

	_session->api().request(MTPpayments_CraftStarGift(
		MTP_vector<MTPInputSavedStarGift>(inputs)
	)).done([&](const MTPUpdates &updates) {
		_session->api().applyUpdates(updates);
		result["success"] = true;
		result["status"] = "Gift crafted successfully";
		result["gift_ids_used"] = parsedIds;
		done = true;
		loop.quit();
	}).fail([&](const MTP::Error &error) {
		const auto type = error.type();
		result["success"] = false;
		result["error"] = type;
		const auto waitPrefix = u"STARGIFT_CRAFT_TOO_EARLY_"_q;
		if (type.startsWith(waitPrefix)) {
			int seconds = type.mid(waitPrefix.size()).toInt();
			result["wait_seconds"] = seconds;
			result["error_description"] = QString("Crafting cooldown: wait %1 seconds").arg(seconds);
		}
		done = true;
		loop.quit();
	}).send();

	QTimer::singleShot(15000, &loop, &QEventLoop::quit);
	if (!done) {
		loop.exec();
	}

	if (!done) {
		result["success"] = false;
		result["error"] = "Request timed out after 15 seconds";
	}

	return result;
}

// ---------- get_craft_options ----------
QJsonObject Server::toolGetCraftOptions(const QJsonObject &args) {
	Q_UNUSED(args);

	if (!_session) {
		QJsonObject error;
		error["error"] = "No active session";
		return error;
	}

	// Fetch user's saved gifts that are eligible for crafting
	QJsonObject result;
	bool done = false;
	QEventLoop loop;

	const auto user = _session->user();
	_session->api().request(MTPpayments_GetSavedStarGifts(
		MTP_flags(0),
		user->input(),
		MTP_int(0), // collection_id
		MTP_string(), // offset
		MTP_int(50) // limit
	)).done([&](const MTPpayments_SavedStarGifts &response) {
		const auto &data = response.data();
		_session->data().processUsers(data.vusers());
		_session->data().processChats(data.vchats());

		QJsonArray gifts;
		for (const auto &gift : data.vgifts().v) {
			gift.match([&](const MTPDsavedStarGift &d) {
				QJsonObject g;
				g["date"] = d.vdate().v;
				g["unsaved"] = d.is_unsaved();
				g["pinned"] = d.is_pinned_to_top();
				g["upgradable"] = d.is_can_upgrade();
				g["convert_stars"] = (qint64)d.vconvert_stars().value_or_empty();
				g["upgrade_stars"] = (qint64)d.vupgrade_stars().value_or_empty();
				g["message_id"] = d.vmsg_id().value_or_empty();
				g["saved_id"] = (qint64)d.vsaved_id().value_or_empty();

				// Gift info
				d.vgift().match([&](const MTPDstarGift &sg) {
					g["gift_id"] = QString::number(sg.vid().v);
					g["stars"] = (qint64)sg.vstars().v;
					if (const auto limited = sg.vavailability_total()) {
						g["limited_total"] = limited->v;
					}
				}, [&](const MTPDstarGiftUnique &ug) {
					g["unique"] = true;
					g["unique_id"] = (qint64)ug.vid().v;
					g["title"] = qs(ug.vtitle());
					g["slug"] = qs(ug.vslug());
					g["number"] = ug.vnum().v;
					g["craft_chance_permille"] = ug.vcraft_chance_permille().value_or_empty();
				});

				gifts.append(g);
			});
		}

		result["success"] = true;
		result["gifts"] = gifts;
		result["total_count"] = data.vcount().v;
		if (const auto next = data.vnext_offset()) {
			result["next_offset"] = qs(*next);
		}
		done = true;
		loop.quit();
	}).fail([&](const MTP::Error &error) {
		result["success"] = false;
		result["error"] = error.type();
		done = true;
		loop.quit();
	}).send();

	QTimer::singleShot(15000, &loop, &QEventLoop::quit);
	if (!done) {
		loop.exec();
	}

	if (!done) {
		result["success"] = false;
		result["error"] = "Request timed out after 15 seconds";
	}

	return result;
}

// ---------- export_topic ----------
QJsonObject Server::toolExportTopic(const QJsonObject &args) {
	if (!_session) {
		QJsonObject error;
		error["error"] = "No active session";
		return error;
	}

	qint64 chatId = args.value("chat_id").toVariant().toLongLong();
	int topicId = args.value("topic_id").toInt();

	if (chatId == 0 || topicId == 0) {
		QJsonObject error;
		error["error"] = "chat_id and topic_id are required";
		return error;
	}

	int limit = args.value("limit").toInt(100);
	if (limit > 500) limit = 500;
	QString format = args.value("format").toString("json");

	if (format != "json" && format != "text") {
		QJsonObject error;
		error["error"] = "format must be 'json' or 'text'";
		return error;
	}

	// Resolve the peer
	PeerId peerId(chatId);
	const auto peer = _session->data().peerLoaded(peerId);
	if (!peer) {
		QJsonObject error;
		error["error"] = QString("Chat %1 not found").arg(chatId);
		return error;
	}

	const auto channel = peer->asChannel();
	if (!channel) {
		QJsonObject error;
		error["error"] = "Chat is not a channel/supergroup";
		return error;
	}

	if (!channel->isForum()) {
		QJsonObject error;
		error["error"] = "Chat does not have forum topics enabled";
		return error;
	}

	// Fetch topic messages via MTPmessages_GetReplies
	QJsonObject result;
	bool done = false;
	QEventLoop loop;

	_session->api().request(MTPmessages_GetReplies(
		peer->input(),
		MTP_int(topicId),
		MTP_int(0), // offset_id
		MTP_int(0), // offset_date
		MTP_int(0), // add_offset
		MTP_int(limit),
		MTP_int(0), // max_id
		MTP_int(0), // min_id
		MTP_long(0) // hash
	)).done([&](const MTPmessages_Messages &response) {
		response.match([&](const MTPDmessages_messages &d) {
			_session->data().processUsers(d.vusers());
			_session->data().processChats(d.vchats());
			processTopicMessages(d.vmessages().v, format, result);
		}, [&](const MTPDmessages_messagesSlice &d) {
			_session->data().processUsers(d.vusers());
			_session->data().processChats(d.vchats());
			result["total_count"] = d.vcount().v;
			processTopicMessages(d.vmessages().v, format, result);
		}, [&](const MTPDmessages_channelMessages &d) {
			_session->data().processUsers(d.vusers());
			_session->data().processChats(d.vchats());
			result["total_count"] = d.vcount().v;
			processTopicMessages(d.vmessages().v, format, result);
		}, [&](const MTPDmessages_messagesNotModified &d) {
			result["total_count"] = d.vcount().v;
			result["not_modified"] = true;
		});

		result["success"] = true;
		result["chat_id"] = chatId;
		result["topic_id"] = topicId;
		result["format"] = format;
		done = true;
		loop.quit();
	}).fail([&](const MTP::Error &error) {
		result["success"] = false;
		result["error"] = error.type();
		done = true;
		loop.quit();
	}).send();

	QTimer::singleShot(15000, &loop, &QEventLoop::quit);
	if (!done) {
		loop.exec();
	}

	if (!done) {
		result["success"] = false;
		result["error"] = "Request timed out after 15 seconds";
	}

	return result;
}

// Helper for export_topic: process message list into result
void Server::processTopicMessages(
		const QVector<MTPMessage> &messages,
		const QString &format,
		QJsonObject &result) {
	if (format == "json") {
		QJsonArray msgs;
		for (const auto &msg : messages) {
			msg.match([&](const MTPDmessage &d) {
				QJsonObject m;
				m["id"] = d.vid().v;
				m["date"] = d.vdate().v;
				m["text"] = qs(d.vmessage());
				if (const auto fromId = d.vfrom_id()) {
					fromId->match([&](const MTPDpeerUser &u) {
						m["from_user_id"] = (qint64)u.vuser_id().v;
					}, [&](const MTPDpeerChat &c) {
						m["from_chat_id"] = (qint64)c.vchat_id().v;
					}, [&](const MTPDpeerChannel &c) {
						m["from_channel_id"] = (qint64)c.vchannel_id().v;
					});
				}
				if (const auto replyTo = d.vreply_to()) {
					replyTo->match([&](const MTPDmessageReplyHeader &r) {
						if (const auto replyId = r.vreply_to_msg_id()) {
							m["reply_to_message_id"] = replyId->v;
						}
					}, [&](const MTPDmessageReplyStoryHeader &) {
						// story reply, skip
					});
				}
				m["out"] = d.is_out();
				msgs.append(m);
			}, [&](const MTPDmessageService &d) {
				QJsonObject m;
				m["id"] = d.vid().v;
				m["date"] = d.vdate().v;
				m["service"] = true;
				msgs.append(m);
			}, [&](const MTPDmessageEmpty &d) {
				// skip empty messages
			});
		}
		result["messages"] = msgs;
		result["message_count"] = msgs.size();
	} else {
		// text format
		QStringList lines;
		for (const auto &msg : messages) {
			msg.match([&](const MTPDmessage &d) {
				const auto date = QDateTime::fromSecsSinceEpoch(d.vdate().v);
				const auto dateStr = date.toString("yyyy-MM-dd HH:mm:ss");
				QString fromStr = "Unknown";
				if (const auto fromId = d.vfrom_id()) {
					fromId->match([&](const MTPDpeerUser &u) {
						if (const auto user = _session->data().userLoaded(UserId(u.vuser_id().v))) {
							fromStr = user->name();
						} else {
							fromStr = QString("User#%1").arg(u.vuser_id().v);
						}
					}, [&](const auto &) {});
				}
				const auto text = qs(d.vmessage());
				lines.append(QString("[%1] %2: %3").arg(dateStr, fromStr, text));
			}, [&](const MTPDmessageService &d) {
				const auto date = QDateTime::fromSecsSinceEpoch(d.vdate().v);
				lines.append(QString("[%1] [service message]").arg(
					date.toString("yyyy-MM-dd HH:mm:ss")));
			}, [&](const MTPDmessageEmpty &) {});
		}
		result["text"] = lines.join("\n");
		result["message_count"] = lines.size();
	}
}

// ---------- get_welcome_messages (layer 229: ephemeral.getWelcomeMessages) ----------
// Honest MTProto read: blocks on the async reply and returns the real
// ephemeral.WelcomeMessages, never a "submitted" placeholder.
QJsonObject Server::toolGetWelcomeMessages(const QJsonObject &args) {
	if (!_session) {
		QJsonObject error;
		error["success"] = false;
		error["error"] = "No active session";
		return error;
	}
	const auto peer = resolvePeer(args.value("chat_id").toVariant().toLongLong());
	if (!peer) {
		QJsonObject error;
		error["success"] = false;
		error["error"] = "Peer not found";
		return error;
	}
	QJsonObject result;
	QEventLoop loop;
	_session->api().request(MTPephemeral_GetWelcomeMessages(
		peer->input(),
		MTP_long(0) // hash = 0 → always return the full list
	)).done([&](const MTPephemeral_WelcomeMessages &response) {
		response.match([&](const MTPDephemeral_welcomeMessages &data) {
			QJsonArray msgs;
			for (const auto &message : data.vmessages().v) {
				const auto &md = message.data();
				QJsonObject o;
				o["id"] = md.vid().v;
				o["message"] = qs(md.vmessage());
				o["date"] = qint64(md.vdate().v);
				msgs.append(o);
			}
			result["success"] = true;
			result["count"] = msgs.size();
			result["welcome_messages"] = msgs;
		}, [&](const MTPDephemeral_welcomeMessagesNotModified &) {
			result["success"] = true;
			result["not_modified"] = true;
			result["welcome_messages"] = QJsonArray();
		});
		loop.quit();
	}).fail([&](const MTP::Error &error) {
		result["success"] = false;
		result["error"] = error.type();
		loop.quit();
	}).send();
	QTimer::singleShot(15000, &loop, &QEventLoop::quit);
	loop.exec();
	return result;
}

// ---------- delete_welcome_message (layer 229: ephemeral.deleteWelcomeMessage) ----------
QJsonObject Server::toolDeleteWelcomeMessage(const QJsonObject &args) {
	if (!_session) {
		QJsonObject error;
		error["success"] = false;
		error["error"] = "No active session";
		return error;
	}
	const auto peer = resolvePeer(args.value("chat_id").toVariant().toLongLong());
	if (!peer) {
		QJsonObject error;
		error["success"] = false;
		error["error"] = "Peer not found";
		return error;
	}
	const int id = args.value("message_id").toInt();
	QJsonObject result;
	QEventLoop loop;
	_session->api().request(MTPephemeral_DeleteWelcomeMessage(
		peer->input(),
		MTP_int(id)
	)).done([&](const MTPBool &response) {
		result["success"] = mtpIsTrue(response);
		loop.quit();
	}).fail([&](const MTP::Error &error) {
		result["success"] = false;
		result["error"] = error.type();
		loop.quit();
	}).send();
	QTimer::singleShot(15000, &loop, &QEventLoop::quit);
	loop.exec();
	return result;
}

// ---------- delete_all_welcome_messages (layer 229) ----------
QJsonObject Server::toolDeleteAllWelcomeMessages(const QJsonObject &args) {
	if (!_session) {
		QJsonObject error;
		error["success"] = false;
		error["error"] = "No active session";
		return error;
	}
	const auto peer = resolvePeer(args.value("chat_id").toVariant().toLongLong());
	if (!peer) {
		QJsonObject error;
		error["success"] = false;
		error["error"] = "Peer not found";
		return error;
	}
	QJsonObject result;
	QEventLoop loop;
	_session->api().request(MTPephemeral_DeleteAllWelcomeMessages(
		peer->input()
	)).done([&](const MTPBool &response) {
		result["success"] = mtpIsTrue(response);
		loop.quit();
	}).fail([&](const MTP::Error &error) {
		result["success"] = false;
		result["error"] = error.type();
		loop.quit();
	}).send();
	QTimer::singleShot(15000, &loop, &QEventLoop::quit);
	loop.exec();
	return result;
}

// ---------- set_admin_rights (layer 229: channels.editAdmin, incl. manage_welcome_messages) ----------
QJsonObject Server::toolSetAdminRights(const QJsonObject &args) {
	if (!_session) {
		QJsonObject error;
		error["success"] = false;
		error["error"] = "No active session";
		return error;
	}
	const auto peer = resolvePeer(args.value("chat_id").toVariant().toLongLong());
	const auto channel = peer ? peer->asChannel() : nullptr;
	if (!channel) {
		QJsonObject error;
		error["success"] = false;
		error["error"] = "Channel/supergroup not found (channels.editAdmin needs a channel)";
		return error;
	}
	const auto target = resolvePeer(args.value("user_id").toVariant().toLongLong());
	const auto user = target ? target->asUser() : nullptr;
	if (!user) {
		QJsonObject error;
		error["success"] = false;
		error["error"] = "User not found";
		return error;
	}
	const auto rights = args.value("rights").toObject();
	using Flag = MTPDchatAdminRights::Flag;
	auto flags = MTPDchatAdminRights::Flags(0);
	const auto set = [&](const char *key, Flag f) {
		if (rights.value(QString::fromLatin1(key)).toBool()) {
			flags |= f;
		}
	};
	set("change_info", Flag::f_change_info);
	set("post_messages", Flag::f_post_messages);
	set("edit_messages", Flag::f_edit_messages);
	set("delete_messages", Flag::f_delete_messages);
	set("ban_users", Flag::f_ban_users);
	set("invite_users", Flag::f_invite_users);
	set("pin_messages", Flag::f_pin_messages);
	set("add_admins", Flag::f_add_admins);
	set("anonymous", Flag::f_anonymous);
	set("manage_call", Flag::f_manage_call);
	set("other", Flag::f_other);
	set("manage_topics", Flag::f_manage_topics);
	set("post_stories", Flag::f_post_stories);
	set("edit_stories", Flag::f_edit_stories);
	set("delete_stories", Flag::f_delete_stories);
	set("manage_direct_messages", Flag::f_manage_direct_messages);
	set("manage_welcome_messages", Flag::f_manage_welcome_messages);
	const auto rank = args.value("rank").toString();
	QJsonObject result;
	QEventLoop loop;
	auto methodFlags = MTPchannels_EditAdmin::Flags(0);
	if (!rank.isEmpty()) {
		methodFlags |= MTPchannels_EditAdmin::Flag::f_rank;
	}
	_session->api().request(MTPchannels_EditAdmin(
		MTP_flags(methodFlags),
		channel->inputChannel(),
		user->inputUser(),
		MTP_chatAdminRights(MTP_flags(flags)),
		MTP_string(rank)
	)).done([&](const MTPUpdates &) {
		// ponytail: report the server's acceptance; the returned Updates reach the
		// client through the normal update stream, so we do not re-apply them here.
		result["success"] = true;
		loop.quit();
	}).fail([&](const MTP::Error &error) {
		result["success"] = false;
		result["error"] = error.type();
		loop.quit();
	}).send();
	QTimer::singleShot(15000, &loop, &QEventLoop::quit);
	loop.exec();
	return result;
}

// ---------- get_web_page (layer 229 IV: messages.getWebPage) ----------
QJsonObject Server::toolGetWebPage(const QJsonObject &args) {
	if (!_session) {
		QJsonObject error;
		error["success"] = false;
		error["error"] = "No active session";
		return error;
	}
	const auto url = args.value("url").toString();
	if (url.isEmpty()) {
		QJsonObject error;
		error["success"] = false;
		error["error"] = "url is required";
		return error;
	}
	QJsonObject result;
	QEventLoop loop;
	_session->api().request(MTPmessages_GetWebPage(
		MTP_string(url),
		MTP_int(0)
	)).done([&](const MTPmessages_WebPage &response) {
		response.data().vwebpage().match([&](const MTPDwebPage &data) {
			result["success"] = true;
			result["id"] = qint64(data.vid().v);
			result["url"] = qs(data.vurl());
			result["display_url"] = qs(data.vdisplay_url());
			result["type"] = qs(data.vtype().value_or_empty());
			result["site_name"] = qs(data.vsite_name().value_or_empty());
			result["title"] = qs(data.vtitle().value_or_empty());
			result["description"] = qs(data.vdescription().value_or_empty());
			result["author"] = qs(data.vauthor().value_or_empty());
			result["has_instant_view"] = data.vcached_page() ? true : false;
		}, [&](const auto &) {
			result["success"] = true;
			result["has_webpage"] = false;
		});
		loop.quit();
	}).fail([&](const MTP::Error &error) {
		result["success"] = false;
		result["error"] = error.type();
		loop.quit();
	}).send();
	QTimer::singleShot(15000, &loop, &QEventLoop::quit);
	loop.exec();
	return result;
}

// ---------- get_channel_full (layer 229: channels.getFullChannel, decodes has_welcome_messages) ----------
QJsonObject Server::toolGetChannelFull(const QJsonObject &args) {
	if (!_session) {
		QJsonObject error;
		error["success"] = false;
		error["error"] = "No active session";
		return error;
	}
	const auto peer = resolvePeer(args.value("chat_id").toVariant().toLongLong());
	const auto channel = peer ? peer->asChannel() : nullptr;
	if (!channel) {
		QJsonObject error;
		error["success"] = false;
		error["error"] = "Channel/supergroup not found (getFullChannel needs a channel)";
		return error;
	}
	QJsonObject result;
	QEventLoop loop;
	_session->api().request(MTPchannels_GetFullChannel(
		channel->inputChannel()
	)).done([&](const MTPmessages_ChatFull &response) {
		response.data().vfull_chat().match([&](const MTPDchannelFull &data) {
			result["success"] = true;
			result["id"] = qint64(data.vid().v);
			result["about"] = qs(data.vabout());
			result["has_welcome_messages"] = data.is_has_welcome_messages();
			result["paid_messages_available"] = data.is_paid_messages_available();
			result["stargifts_available"] = data.is_stargifts_available();
			result["stargifts_count"] = data.vstargifts_count().value_or_empty();
			result["send_paid_messages_stars"] = qint64(data.vsend_paid_messages_stars().value_or_empty());
			result["participants_count"] = data.vparticipants_count().value_or_empty();
		}, [&](const auto &) {
			// chatFull (basic group) or communityFull (layer 229) — channel-only flags omitted.
			result["success"] = true;
			result["note"] = "not a channel (basic group or community); channel-only flags omitted";
		});
		loop.quit();
	}).fail([&](const MTP::Error &error) {
		result["success"] = false;
		result["error"] = error.type();
		loop.quit();
	}).send();
	QTimer::singleShot(15000, &loop, &QEventLoop::quit);
	loop.exec();
	return result;
}

// Wave 4 - invite links, join requests, recommendations (real MTP).
QJsonObject Server::toolProcessJoinRequest(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto chatId = args["chat_id"].toVariant().toLongLong();
	const auto userId = args["user_id"].toVariant().toLongLong();
	const auto approve = args.value("approve").toBool();
	const auto peer = resolvePeer(PeerId(chatId));
	if (!peer) {
		return toolError("Chat not found");
	}
	const auto userPeer = resolvePeer(PeerId(userId));
	const auto user = userPeer ? userPeer->asUser() : nullptr;
	if (!user) {
		return toolError("User not found");
	}
	using Flag = MTPmessages_HideChatJoinRequest::Flag;
	auto flags = MTPmessages_HideChatJoinRequest::Flags(0);
	if (approve) {
		flags |= Flag::f_approved;
	}
	return awaitMtp([&](auto done, auto fail) {
		_session->api().request(MTPmessages_HideChatJoinRequest(
			MTP_flags(flags),
			peer->input(),
			user->inputUser()
		)).done([=](const MTPUpdates &result) {
			_session->api().applyUpdates(result);
			auto value = QJsonObject();
			value["success"] = true;
			value["chat_id"] = chatId;
			value["user_id"] = userId;
			value["approved"] = approve;
			done(value);
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

QJsonObject Server::toolDeleteInviteLink(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto chatId = args["chat_id"].toVariant().toLongLong();
	const auto link = args["link"].toString();
	if (link.isEmpty()) {
		return toolError("link is required");
	}
	const auto peer = resolvePeer(PeerId(chatId));
	if (!peer) {
		return toolError("Chat not found");
	}
	return awaitMtp([&](auto done, auto fail) {
		_session->api().request(MTPmessages_DeleteExportedChatInvite(
			peer->input(),
			MTP_string(link)
		)).done([=]() {
			auto value = QJsonObject();
			value["success"] = true;
			value["link"] = link;
			done(value);
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

QJsonObject Server::toolGetRecommendedChannels(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto chatId = args.value("chat_id").toVariant().toLongLong();
	using Flag = MTPchannels_GetChannelRecommendations::Flag;
	auto flags = MTPchannels_GetChannelRecommendations::Flags(0);
	auto input = MTP_inputChannelEmpty();
	if (chatId) {
		const auto peer = resolvePeer(PeerId(chatId));
		const auto channel = peer ? peer->asChannel() : nullptr;
		if (!channel) {
			return toolError("Channel not found");
		}
		flags |= Flag::f_channel;
		input = channel->inputChannel();
	}
	return awaitMtp([&](auto done, auto fail) {
		_session->api().request(MTPchannels_GetChannelRecommendations(
			MTP_flags(flags),
			input
		)).done([=](const MTPmessages_Chats &result) {
			const auto &chats = result.match([](const auto &data)
					-> const MTPVector<MTPChat> & {
				return data.vchats();
			});
			_session->data().processChats(chats);
			auto list = QJsonArray();
			for (const auto &chat : chats.v) {
				chat.match([&](const MTPDchannel &d) {
					auto o = QJsonObject();
					o["id"] = qint64(d.vid().v);
					o["title"] = qs(d.vtitle());
					if (const auto u = d.vusername()) {
						o["username"] = qs(*u);
					}
					list.append(o);
				}, [](const auto &) {
				});
			}
			auto value = QJsonObject();
			value["success"] = true;
			value["channels"] = list;
			value["count"] = list.size();
			done(value);
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

// Wave 6 - invite-link create/edit/revoke/list and pending join requests.
namespace {

[[nodiscard]] QJsonObject DescribeInvite(const MTPExportedChatInvite &invite) {
	auto o = QJsonObject();
	invite.match([&](const MTPDchatInviteExported &d) {
		o["link"] = qs(d.vlink());
		o["admin_id"] = qint64(d.vadmin_id().v);
		o["date"] = d.vdate().v;
		o["revoked"] = d.is_revoked();
		o["permanent"] = d.is_permanent();
		o["request_needed"] = d.is_request_needed();
		o["usage"] = d.vusage().value_or_empty();
		o["requested"] = d.vrequested().value_or_empty();
		if (const auto title = d.vtitle()) {
			o["title"] = qs(*title);
		}
		if (const auto expire = d.vexpire_date()) {
			o["expire_date"] = expire->v;
		}
		if (const auto limit = d.vusage_limit()) {
			o["usage_limit"] = limit->v;
		}
		if (d.vsubscription_pricing()) {
			o["is_subscription"] = true;
		}
	}, [&](const MTPDchatInvitePublicJoinRequests &) {
		o["public_join_requests"] = true;
	});
	return o;
}

// The admin UI's link list lives in Api::InviteLinks; refetch it after writes so it is not stale.
void RefreshInviteLinks(
		not_null<Main::Session*> session,
		not_null<PeerData*> peer) {
	session->api().inviteLinks().requestMyLinks(peer);
}

} // namespace

QJsonObject Server::toolCreateInviteLink(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto peer = resolvePeer(
		PeerId(args["chat_id"].toVariant().toLongLong()));
	if (!peer) {
		return toolError("Chat not found");
	}
	const auto title = args.value("title").toString();
	const auto expireDate = args.value("expire_date").toInt();
	const auto usageLimit = args.value("usage_limit").toInt();
	const auto requestNeeded = args.value("request_needed").toBool();
	if (requestNeeded && usageLimit) {
		return toolError(
			"usage_limit cannot be combined with request_needed");
	}
	using Flag = MTPmessages_ExportChatInvite::Flag;
	const auto flags = (title.isEmpty() ? Flag(0) : Flag::f_title)
		| (expireDate ? Flag::f_expire_date : Flag(0))
		| (usageLimit ? Flag::f_usage_limit : Flag(0))
		| (requestNeeded ? Flag::f_request_needed : Flag(0));
	const auto session = _session;
	return awaitMtp([&](auto done, auto fail) {
		_session->api().request(MTPmessages_ExportChatInvite(
			MTP_flags(flags),
			peer->input(),
			MTP_int(expireDate),
			MTP_int(usageLimit),
			MTP_string(title),
			MTP_starsSubscriptionPricing(MTP_int(0), MTP_long(0))
		)).done([=](const MTPExportedChatInvite &result) {
			RefreshInviteLinks(session, peer);
			auto value = DescribeInvite(result);
			value["success"] = true;
			done(value);
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

QJsonObject Server::toolEditInviteLink(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto link = args["link"].toString();
	if (link.isEmpty()) {
		return toolError("link is required");
	}
	const auto peer = resolvePeer(
		PeerId(args["chat_id"].toVariant().toLongLong()));
	if (!peer) {
		return toolError("Chat not found");
	}
	// Only the fields the caller names are sent; the rest keep their current value.
	using Flag = MTPmessages_EditExportedChatInvite::Flag;
	auto flags = MTPmessages_EditExportedChatInvite::Flags(0);
	if (args.contains("title")) flags |= Flag::f_title;
	if (args.contains("expire_date")) flags |= Flag::f_expire_date;
	if (args.contains("usage_limit")) flags |= Flag::f_usage_limit;
	if (args.contains("request_needed")) flags |= Flag::f_request_needed;
	if (flags == MTPmessages_EditExportedChatInvite::Flags(0)) {
		return toolError("Nothing to change: pass at least one of title, "
			"expire_date, usage_limit, request_needed");
	}
	const auto session = _session;
	return awaitMtp([&](auto done, auto fail) {
		_session->api().request(MTPmessages_EditExportedChatInvite(
			MTP_flags(flags),
			peer->input(),
			MTP_string(link),
			MTP_int(args.value("expire_date").toInt()),
			MTP_int(args.value("usage_limit").toInt()),
			MTP_bool(args.value("request_needed").toBool()),
			MTP_string(args.value("title").toString())
		)).done([=](const MTPmessages_ExportedChatInvite &result) {
			auto value = QJsonObject();
			result.match([&](const auto &data) {
				session->data().processUsers(data.vusers());
				value = DescribeInvite(data.vinvite());
			});
			RefreshInviteLinks(session, peer);
			value["success"] = true;
			done(value);
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

QJsonObject Server::toolRevokeInviteLink(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto link = args["link"].toString();
	if (link.isEmpty()) {
		return toolError("link is required");
	}
	const auto peer = resolvePeer(
		PeerId(args["chat_id"].toVariant().toLongLong()));
	if (!peer) {
		return toolError("Chat not found");
	}
	using Flag = MTPmessages_EditExportedChatInvite::Flag;
	const auto session = _session;
	return awaitMtp([&](auto done, auto fail) {
		_session->api().request(MTPmessages_EditExportedChatInvite(
			MTP_flags(Flag::f_revoked),
			peer->input(),
			MTP_string(link),
			MTPint(),
			MTPint(),
			MTP_bool(false),
			MTPstring()
		)).done([=](const MTPmessages_ExportedChatInvite &result) {
			auto value = QJsonObject();
			result.match([&](const MTPDmessages_exportedChatInvite &data) {
				session->data().processUsers(data.vusers());
				value = DescribeInvite(data.vinvite());
			}, [&](const MTPDmessages_exportedChatInviteReplaced &data) {
				// Revoking the permanent link makes Telegram issue a new one in its place.
				session->data().processUsers(data.vusers());
				value = DescribeInvite(data.vinvite());
				value["replacement"] = DescribeInvite(data.vnew_invite());
			});
			RefreshInviteLinks(session, peer);
			value["success"] = true;
			done(value);
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

QJsonObject Server::toolListInviteLinks(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto peer = resolvePeer(
		PeerId(args["chat_id"].toVariant().toLongLong()));
	if (!peer) {
		return toolError("Chat not found");
	}
	auto admin = MTP_inputUserSelf();
	if (const auto adminId = args.value("admin_id").toVariant().toLongLong()) {
		const auto adminPeer = resolvePeer(PeerId(adminId));
		const auto user = adminPeer ? adminPeer->asUser() : nullptr;
		if (!user) {
			return toolError("Admin user not found");
		}
		admin = user->inputUser();
	}
	const auto limit = std::clamp(args.value("limit").toInt(50), 1, 100);
	const auto offsetDate = args.value("offset_date").toInt();
	const auto offsetLink = args.value("offset_link").toString();
	using Flag = MTPmessages_GetExportedChatInvites::Flag;
	const auto flags = (args.value("revoked").toBool()
			? Flag::f_revoked
			: Flag(0))
		| (offsetLink.isEmpty() ? Flag(0) : Flag::f_offset_link);
	const auto session = _session;
	return awaitMtp([&](auto done, auto fail) {
		_session->api().request(MTPmessages_GetExportedChatInvites(
			MTP_flags(flags),
			peer->input(),
			admin,
			MTP_int(offsetDate),
			MTP_string(offsetLink),
			MTP_int(limit)
		)).done([=](const MTPmessages_ExportedChatInvites &result) {
			const auto &data = result.data();
			session->data().processUsers(data.vusers());
			auto list = QJsonArray();
			auto last = QJsonObject();
			for (const auto &invite : data.vinvites().v) {
				last = DescribeInvite(invite);
				list.append(last);
			}
			auto value = QJsonObject();
			value["success"] = true;
			value["total"] = data.vcount().v;
			value["invites"] = list;
			// Pass both back as offset_date/offset_link to get the next page.
			if (list.size() == limit && last.contains("link")) {
				value["next_offset_date"] = last["date"];
				value["next_offset_link"] = last["link"];
			}
			done(value);
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

QJsonObject Server::toolListJoinRequests(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto peer = resolvePeer(
		PeerId(args["chat_id"].toVariant().toLongLong()));
	if (!peer) {
		return toolError("Chat not found");
	}
	const auto link = args.value("link").toString();
	const auto query = args.value("query").toString();
	const auto limit = std::clamp(args.value("limit").toInt(50), 1, 100);
	const auto offsetDate = args.value("offset_date").toInt();
	auto offsetUser = MTP_inputUserEmpty();
	if (const auto id = args.value("offset_user_id").toVariant().toLongLong()) {
		const auto offsetPeer = resolvePeer(PeerId(id));
		const auto user = offsetPeer ? offsetPeer->asUser() : nullptr;
		if (!user) {
			return toolError("offset_user_id not found");
		}
		offsetUser = user->inputUser();
	}
	using Flag = MTPmessages_GetChatInviteImporters::Flag;
	const auto flags = Flag::f_requested
		| (link.isEmpty() ? Flag(0) : Flag::f_link)
		| (query.isEmpty() ? Flag(0) : Flag::f_q);
	const auto session = _session;
	return awaitMtp([&](auto done, auto fail) {
		_session->api().request(MTPmessages_GetChatInviteImporters(
			MTP_flags(flags),
			peer->input(),
			MTP_string(link),
			MTP_string(query),
			MTP_int(offsetDate),
			offsetUser,
			MTP_int(limit)
		)).done([=](const MTPmessages_ChatInviteImporters &result) {
			const auto &data = result.data();
			session->data().processUsers(data.vusers());
			auto list = QJsonArray();
			auto last = QJsonObject();
			for (const auto &importer : data.vimporters().v) {
				const auto &d = importer.data();
				auto o = QJsonObject();
				const auto user = session->data().user(d.vuser_id());
				o["user_id"] = qint64(user->id.value);
				o["name"] = user->name();
				if (const auto username = user->username()
					; !username.isEmpty()) {
					o["username"] = username;
				}
				o["date"] = d.vdate().v;
				if (const auto about = d.vabout()) {
					o["about"] = qs(*about);
				}
				o["via_chatlist"] = d.is_via_chatlist();
				last = o;
				list.append(o);
			}
			auto value = QJsonObject();
			value["success"] = true;
			value["total"] = data.vcount().v;
			value["requests"] = list;
			// Pass both back as offset_date/offset_user_id to get the next page.
			if (list.size() == limit) {
				value["next_offset_date"] = last["date"];
				value["next_offset_user_id"] = last["user_id"];
			}
			done(value);
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

// Wave 7 - chat photo and boosts status.
QJsonObject Server::toolSetChatPhoto(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto chatId = args["chat_id"].toVariant().toLongLong();
	const auto peer = resolvePeer(PeerId(chatId));
	if (!peer) {
		return toolError("Chat not found");
	}
	// Api::PeerPhoto reports success only, so a refused upload would surface as a timeout; check rights first.
	const auto chat = peer->asChat();
	const auto channel = peer->asChannel();
	if (!(chat && chat->canEditInformation())
		&& !(channel && channel->canEditInformation())) {
		return toolError(
			"Not a group or channel where you can change the photo");
	}
	const auto path = args["path"].toString();
	auto image = QImage(path);
	if (image.isNull()) {
		return toolError(QString("Cannot read an image from '%1'").arg(path));
	}
	const auto api = &_session->api();
	return awaitMtp([&](auto done, auto fail) {
		api->peerPhoto().upload(
			peer,
			Api::PeerPhoto::UserPhoto{ .image = std::move(image) },
			[=] {
				auto value = QJsonObject();
				value["success"] = true;
				value["chat_id"] = chatId;
				done(value);
			});
	}, 60000);
}

QJsonObject Server::toolGetBoostsStatus(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto chatId = args["chat_id"].toVariant().toLongLong();
	const auto peer = resolvePeer(PeerId(chatId));
	if (!peer) {
		return toolError("Chat not found");
	}
	return awaitMtp([&](auto done, auto fail) {
		_session->api().request(MTPpremium_GetBoostsStatus(
			peer->input()
		)).done([=](const MTPpremium_BoostsStatus &result) {
			const auto &data = result.data();
			auto value = QJsonObject();
			value["success"] = true;
			value["chat_id"] = chatId;
			value["level"] = data.vlevel().v;
			value["boosts"] = data.vboosts().v;
			value["current_level_boosts"] = data.vcurrent_level_boosts().v;
			if (const auto next = data.vnext_level_boosts()) {
				value["next_level_boosts"] = next->v;
			}
			value["gift_boosts"] = data.vgift_boosts().value_or_empty();
			value["boost_url"] = qs(data.vboost_url());
			value["my_boost"] = data.is_my_boost();
			if (const auto audience = data.vpremium_audience()) {
				const auto &percent = audience->data();
				value["premium_audience_part"] = percent.vpart().v;
				value["premium_audience_total"] = percent.vtotal().v;
			}
			done(value);
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

// Wave 9 - usernames, including collectible (Fragment) ones.
namespace {

// No chat_id means your own account; otherwise a channel, group or bot you manage.
[[nodiscard]] PeerData *UsernameOwner(
		not_null<Main::Session*> session,
		PeerData *peer,
		bool hasChatId) {
	return hasChatId ? peer : session->user().get();
}

} // namespace

QJsonObject Server::toolListUsernames(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto hasChatId = args.contains("chat_id");
	const auto peer = UsernameOwner(
		_session,
		resolvePeer(args["chat_id"].toVariant().toLongLong()),
		hasChatId);
	if (!peer) {
		return toolError("No such chat in this client's data");
	}
	const auto session = _session;
	const auto report = [=](
			const tl::conditional<MTPVector<MTPUsername>> &list,
			const tl::conditional<MTPstring> &single) {
		auto items = QJsonArray();
		if (list) {
			for (const auto &entry : Api::Usernames::FromTL(*list)) {
				auto item = QJsonObject();
				item["username"] = entry.username;
				item["active"] = entry.active;
				item["editable"] = entry.editable;
				// Only the one base username is editable; the rest are collectible ones bought on Fragment.
				item["collectible"] = !entry.editable;
				items.append(item);
			}
		} else if (single) {
			auto item = QJsonObject();
			item["username"] = qs(*single);
			item["active"] = true;
			item["editable"] = true;
			item["collectible"] = false;
			items.append(item);
		}
		auto value = QJsonObject();
		value["success"] = true;
		value["chat_id"] = qint64(peer->id.value);
		value["usernames"] = items;
		value["count"] = items.size();
		return value;
	};
	return awaitMtp([&](auto done, auto fail) {
		if (const auto channel = peer->asChannel()) {
			session->api().request(MTPchannels_GetChannels(
				MTP_vector<MTPInputChannel>(1, channel->inputChannel())
			)).done([=](const MTPmessages_Chats &result) {
				session->data().processChats(result.match([](
						const auto &data) {
					return data.vchats();
				}));
				auto value = toolError("Telegram returned no channel");
				result.match([&](const auto &data) {
					for (const auto &chat : data.vchats().v) {
						chat.match([&](const MTPDchannel &c) {
							value = report(c.vusernames(), c.vusername());
						}, [](const auto &) {
						});
					}
				});
				done(value);
			}).fail([=](const MTP::Error &error) {
				fail(error.type());
			}).send();
		} else if (const auto user = peer->asUser()) {
			session->api().request(MTPusers_GetUsers(
				MTP_vector<MTPInputUser>(1, user->isSelf()
					? MTP_inputUserSelf()
					: user->inputUser())
			)).done([=](const MTPVector<MTPUser> &result) {
				session->data().processUsers(result);
				auto value = toolError("Telegram returned no user");
				for (const auto &entry : result.v) {
					entry.match([&](const MTPDuser &u) {
						value = report(u.vusernames(), u.vusername());
					}, [](const auto &) {
					});
				}
				done(value);
			}).fail([=](const MTP::Error &error) {
				fail(error.type());
			}).send();
		} else {
			fail("Basic groups have no usernames");
		}
	});
}

QJsonObject Server::toolToggleUsername(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto hasChatId = args.contains("chat_id");
	const auto peer = UsernameOwner(
		_session,
		resolvePeer(args["chat_id"].toVariant().toLongLong()),
		hasChatId);
	if (!peer) {
		return toolError("No such chat in this client's data");
	}
	const auto username = args["username"].toString().trimmed();
	if (username.isEmpty()) {
		return toolError("username is required");
	}
	const auto active = args.value("active").toBool(true);
	const auto session = _session;
	return awaitMtp([&](auto done, auto fail) {
		const auto finish = [=](const MTPBool &result) {
			// Refresh the client's own copy so the profile shows the change.
			session->api().usernames().requestToCache(peer);
			auto value = QJsonObject();
			value["success"] = mtpIsTrue(result);
			value["chat_id"] = qint64(peer->id.value);
			value["username"] = username;
			value["active"] = active;
			done(value);
		};
		const auto failed = [=](const MTP::Error &error) {
			fail(error.type());
		};
		if (peer->isSelf()) {
			session->api().request(MTPaccount_ToggleUsername(
				MTP_string(username),
				MTP_bool(active)
			)).done(finish).fail(failed).send();
		} else if (const auto channel = peer->asChannel()) {
			session->api().request(MTPchannels_ToggleUsername(
				channel->inputChannel(),
				MTP_string(username),
				MTP_bool(active)
			)).done(finish).fail(failed).send();
		} else if (const auto user = peer->asUser(); user && user->isBot()) {
			session->api().request(MTPbots_ToggleUsername(
				user->inputUser(),
				MTP_string(username),
				MTP_bool(active)
			)).done(finish).fail(failed).send();
		} else {
			fail("Usernames can only be toggled for yourself, a channel, "
				"a supergroup or a bot you own");
		}
	});
}

QJsonObject Server::toolReorderUsernames(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto hasChatId = args.contains("chat_id");
	const auto peer = UsernameOwner(
		_session,
		resolvePeer(args["chat_id"].toVariant().toLongLong()),
		hasChatId);
	if (!peer) {
		return toolError("No such chat in this client's data");
	}
	auto order = QVector<MTPstring>();
	auto names = QJsonArray();
	for (const auto &entry : args["order"].toArray()) {
		order.push_back(MTP_string(entry.toString()));
		names.append(entry.toString());
	}
	if (order.isEmpty()) {
		return toolError("order is required: the active usernames in the "
			"order to show them");
	}
	const auto session = _session;
	return awaitMtp([&](auto done, auto fail) {
		const auto finish = [=](const MTPBool &result) {
			session->api().usernames().requestToCache(peer);
			auto value = QJsonObject();
			value["success"] = mtpIsTrue(result);
			value["chat_id"] = qint64(peer->id.value);
			value["order"] = names;
			done(value);
		};
		const auto failed = [=](const MTP::Error &error) {
			fail(error.type());
		};
		if (peer->isSelf()) {
			session->api().request(MTPaccount_ReorderUsernames(
				MTP_vector(order)
			)).done(finish).fail(failed).send();
		} else if (const auto channel = peer->asChannel()) {
			session->api().request(MTPchannels_ReorderUsernames(
				channel->inputChannel(),
				MTP_vector(order)
			)).done(finish).fail(failed).send();
		} else if (const auto user = peer->asUser(); user && user->isBot()) {
			session->api().request(MTPbots_ReorderUsernames(
				user->inputUser(),
				MTP_vector(order)
			)).done(finish).fail(failed).send();
		} else {
			fail("Usernames can only be reordered for yourself, a channel, "
				"a supergroup or a bot you own");
		}
	});
}

// Wave 10 - read-only call tools; answering, hanging up and media stay in the UI.
namespace {

[[nodiscard]] QString CallStateName(Calls::Call::State state) {
	using State = Calls::Call::State;
	switch (state) {
	case State::Starting: return u"starting"_q;
	case State::WaitingInit:
	case State::WaitingInitAck: return u"connecting"_q;
	case State::ExchangingKeys: return u"exchanging_keys"_q;
	case State::Established: return u"established"_q;
	case State::Requesting: return u"requesting"_q;
	case State::Waiting: return u"ringing"_q;
	case State::WaitingIncoming: return u"incoming"_q;
	case State::WaitingUserConfirmation: return u"waiting_confirmation"_q;
	case State::Busy: return u"busy"_q;
	case State::HangingUp:
	case State::FailedHangingUp:
	case State::MigrationHangingUp: return u"hanging_up"_q;
	case State::Failed: return u"failed"_q;
	case State::Ended: return u"ended"_q;
	case State::EndedByOtherDevice: return u"ended_by_other_device"_q;
	}
	return u"unknown"_q;
}

[[nodiscard]] QString GroupCallStateName(Calls::GroupCall::State state) {
	using State = Calls::GroupCall::State;
	switch (state) {
	case State::Creating: return u"creating"_q;
	case State::Waiting: return u"waiting"_q;
	case State::Joining: return u"joining"_q;
	case State::Connecting: return u"connecting"_q;
	case State::Joined: return u"joined"_q;
	case State::FailedHangingUp:
	case State::HangingUp: return u"hanging_up"_q;
	case State::Failed: return u"failed"_q;
	case State::Ended: return u"ended"_q;
	}
	return u"unknown"_q;
}

[[nodiscard]] QString MuteStateName(Calls::MuteState state) {
	switch (state) {
	case Calls::MuteState::Active: return u"unmuted"_q;
	case Calls::MuteState::PushToTalk: return u"push_to_talk"_q;
	case Calls::MuteState::Muted: return u"muted"_q;
	case Calls::MuteState::ForceMuted: return u"muted_by_admin"_q;
	case Calls::MuteState::RaisedHand: return u"raised_hand"_q;
	}
	return u"unknown"_q;
}

[[nodiscard]] QJsonObject DescribeGroupCallParticipant(
		const MTPGroupCallParticipant &participant) {
	const auto &d = participant.data();
	auto result = QJsonObject();
	result["peer_id"] = qint64(peerFromMTP(d.vpeer()).value);
	result["muted"] = d.is_muted();
	result["can_self_unmute"] = d.is_can_self_unmute();
	result["self"] = d.is_self();
	result["video"] = bool(d.vvideo());
	result["screen_sharing"] = bool(d.vpresentation());
	result["raised_hand"] = bool(d.vraise_hand_rating());
	result["joined_date"] = qint64(d.vdate().v);
	if (const auto active = d.vactive_date()) {
		result["active_date"] = qint64(active->v);
	}
	if (const auto volume = d.vvolume()) {
		// Telegram sends volume in hundredths of a percent.
		result["volume_percent"] = volume->v / 100;
	}
	if (const auto about = d.vabout()) {
		result["about"] = qs(*about);
	}
	return result;
}

} // namespace

QJsonObject Server::toolGetActiveCall(const QJsonObject &args) {
	Q_UNUSED(args);
	if (!_session) {
		return toolError("No active session");
	}
	auto value = QJsonObject();
	value["success"] = true;
	auto &calls = Core::App().calls();
	if (const auto call = calls.currentCall()
		; call && (&call->user()->session() == _session)) {
		auto entry = QJsonObject();
		entry["user_id"] = qint64(call->user()->id.value);
		entry["name"] = call->user()->name();
		entry["direction"] = (call->type() == Calls::CallType::Incoming)
			? u"incoming"_q
			: u"outgoing"_q;
		entry["state"] = CallStateName(call->state());
		entry["muted"] = call->muted();
		entry["video"] = call->isSharingVideo();
		entry["duration_seconds"] = qint64(call->getDurationMs() / 1000);
		value["call"] = entry;
	} else {
		value["call"] = QJsonValue::Null;
	}
	if (const auto call = calls.currentGroupCall()
		; call && (&call->peer()->session() == _session)) {
		auto entry = QJsonObject();
		entry["chat_id"] = qint64(call->peer()->id.value);
		entry["chat_name"] = call->peer()->name();
		if (const auto data = call->peer()->groupCall()) {
			entry["title"] = data->title();
			entry["participants_count"] = data->fullCount();
		}
		entry["state"] = GroupCallStateName(call->state());
		entry["mute_state"] = MuteStateName(call->muted());
		entry["rtmp_stream"] = call->rtmp();
		if (const auto date = call->scheduleDate()) {
			entry["schedule_date"] = qint64(date);
		}
		value["group_call"] = entry;
	} else {
		value["group_call"] = QJsonValue::Null;
	}
	return value;
}

QJsonObject Server::toolGetGroupCallInfo(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto chatId = args["chat_id"].toVariant().toLongLong();
	const auto peer = resolvePeer(chatId);
	const auto data = peer ? peer->groupCall() : nullptr;
	if (!data) {
		return toolError(QString("Chat %1 has no voice or video chat that "
			"this client knows of").arg(chatId));
	}
	const auto session = _session;
	return awaitMtp([&](auto done, auto fail) {
		session->api().request(MTPphone_GetGroupCall(
			data->input(),
			MTP_int(0)
		)).done([=](const MTPphone_GroupCall &result) {
			const auto &r = result.data();
			session->data().processUsers(r.vusers());
			session->data().processChats(r.vchats());
			auto value = QJsonObject();
			r.vcall().match([&](const MTPDgroupCall &c) {
				value["success"] = true;
				value["chat_id"] = chatId;
				value["title"] = c.vtitle() ? qs(*c.vtitle()) : QString();
				value["participants_count"] = c.vparticipants_count().v;
				value["join_muted"] = c.is_join_muted();
				value["can_change_join_muted"] = c.is_can_change_join_muted();
				value["rtmp_stream"] = c.is_rtmp_stream();
				value["listeners_hidden"] = c.is_listeners_hidden();
				value["recording"] = bool(c.vrecord_start_date());
				value["recording_video"] = c.is_record_video_active();
				value["can_start_video"] = c.is_can_start_video();
				value["messages_enabled"] = c.is_messages_enabled();
				if (const auto date = c.vschedule_date()) {
					value["schedule_date"] = qint64(date->v);
				}
				if (const auto date = c.vrecord_start_date()) {
					value["record_start_date"] = qint64(date->v);
				}
				if (const auto link = c.vinvite_link()) {
					value["invite_link"] = qs(*link);
				}
			}, [&](const MTPDgroupCallDiscarded &) {
				value = toolError("This voice chat has ended");
			});
			done(value);
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

QJsonObject Server::toolGetGroupCallParticipants(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto chatId = args["chat_id"].toVariant().toLongLong();
	const auto peer = resolvePeer(chatId);
	const auto data = peer ? peer->groupCall() : nullptr;
	if (!data) {
		return toolError(QString("Chat %1 has no voice or video chat that "
			"this client knows of").arg(chatId));
	}
	const auto limit = clampLimit(args.value("limit").toInt(100), 100, 500);
	const auto offset = args.value("offset").toString();
	const auto session = _session;
	return awaitMtp([&](auto done, auto fail) {
		session->api().request(MTPphone_GetGroupParticipants(
			data->input(),
			MTP_vector<MTPInputPeer>(),
			MTP_vector<MTPint>(),
			MTP_string(offset),
			MTP_int(limit)
		)).done([=](const MTPphone_GroupParticipants &result) {
			const auto &r = result.data();
			session->data().processUsers(r.vusers());
			session->data().processChats(r.vchats());
			auto list = QJsonArray();
			for (const auto &participant : r.vparticipants().v) {
				auto entry = DescribeGroupCallParticipant(participant);
				if (const auto p = session->data().peerLoaded(
						PeerId(entry["peer_id"].toVariant().toLongLong()))) {
					entry["name"] = p->name();
				}
				list.append(entry);
			}
			auto value = QJsonObject();
			value["success"] = true;
			value["chat_id"] = chatId;
			value["total"] = r.vcount().v;
			value["participants"] = list;
			value["count"] = list.size();
			// Pass this back as offset for the next page; empty means the list is complete.
			value["next_offset"] = qs(r.vnext_offset());
			done(value);
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

QJsonObject Server::toolExportGroupCallInvite(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto chatId = args["chat_id"].toVariant().toLongLong();
	const auto peer = resolvePeer(chatId);
	const auto data = peer ? peer->groupCall() : nullptr;
	if (!data) {
		return toolError(QString("Chat %1 has no voice or video chat that "
			"this client knows of").arg(chatId));
	}
	const auto speaker = args.value("can_self_unmute").toBool(false);
	using Flag = MTPphone_ExportGroupCallInvite::Flag;
	const auto session = _session;
	return awaitMtp([&](auto done, auto fail) {
		session->api().request(MTPphone_ExportGroupCallInvite(
			MTP_flags(speaker ? Flag::f_can_self_unmute : Flag(0)),
			data->input()
		)).done([=](const MTPphone_ExportedGroupCallInvite &result) {
			auto value = QJsonObject();
			value["success"] = true;
			value["chat_id"] = chatId;
			value["link"] = qs(result.data().vlink());
			value["can_self_unmute"] = speaker;
			done(value);
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

QJsonObject Server::toolGetGroupCallRtmpUrl(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto chatId = args["chat_id"].toVariant().toLongLong();
	const auto peer = resolvePeer(chatId);
	if (!peer) {
		return toolError(QString("No chat %1 in this client's data").arg(chatId));
	}
	// revoke issues a new stream key and breaks any encoder still using the old one.
	const auto revoke = args.value("revoke").toBool(false);
	const auto session = _session;
	return awaitMtp([&](auto done, auto fail) {
		session->api().request(MTPphone_GetGroupCallStreamRtmpUrl(
			MTP_flags(0),
			peer->input(),
			MTP_bool(revoke)
		)).done([=](const MTPphone_GroupCallStreamRtmpUrl &result) {
			const auto &r = result.data();
			auto value = QJsonObject();
			value["success"] = true;
			value["chat_id"] = chatId;
			value["url"] = qs(r.vurl());
			value["key"] = qs(r.vkey());
			value["revoked"] = revoke;
			done(value);
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

// Wave 11 - reporting, faved stickers / saved GIFs, to-do lists.
namespace {

[[nodiscard]] std::optional<MTPReportReason> ReportReasonToTL(
		const QString &reason) {
	if (reason == "spam") return MTP_inputReportReasonSpam();
	if (reason == "violence") return MTP_inputReportReasonViolence();
	if (reason == "pornography") return MTP_inputReportReasonPornography();
	if (reason == "child_abuse") return MTP_inputReportReasonChildAbuse();
	if (reason == "copyright") return MTP_inputReportReasonCopyright();
	if (reason == "geo_irrelevant") return MTP_inputReportReasonGeoIrrelevant();
	if (reason == "fake") return MTP_inputReportReasonFake();
	if (reason == "illegal_drugs") return MTP_inputReportReasonIllegalDrugs();
	if (reason == "personal_details") {
		return MTP_inputReportReasonPersonalDetails();
	}
	if (reason == "other") return MTP_inputReportReasonOther();
	return std::nullopt;
}

[[nodiscard]] MTPVector<MTPTodoItem> TodoItemsToTL(
		const QJsonArray &items,
		int firstId) {
	auto result = QVector<MTPTodoItem>();
	for (const auto &item : items) {
		result.push_back(MTP_todoItem(
			MTP_int(firstId++),
			MTP_textWithEntities(
				MTP_string(item.toString()),
				MTP_vector<MTPMessageEntity>())));
	}
	return MTP_vector(result);
}

[[nodiscard]] QVector<MTPint> IdsToTL(const QJsonArray &ids) {
	auto result = QVector<MTPint>();
	for (const auto &id : ids) {
		result.push_back(MTP_int(id.toInt()));
	}
	return result;
}

} // namespace

QJsonObject Server::toolReportPeer(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto chatId = args["chat_id"].toVariant().toLongLong();
	const auto peer = resolvePeer(chatId);
	if (!peer) {
		return toolError(QString("No chat %1 in this client's data").arg(chatId));
	}
	const auto reason = ReportReasonToTL(args["reason"].toString());
	if (!reason) {
		return toolError("reason must be one of: spam, violence, pornography, "
			"child_abuse, copyright, geo_irrelevant, fake, illegal_drugs, "
			"personal_details, other");
	}
	const auto comment = args.value("comment").toString();
	const auto session = _session;
	return awaitMtp([&](auto done, auto fail) {
		session->api().request(MTPaccount_ReportPeer(
			peer->input(),
			*reason,
			MTP_string(comment)
		)).done([=](const MTPBool &result) {
			auto value = QJsonObject();
			value["success"] = mtpIsTrue(result);
			value["chat_id"] = chatId;
			value["reason"] = args["reason"].toString();
			done(value);
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

QJsonObject Server::toolReportMessages(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto chatId = args["chat_id"].toVariant().toLongLong();
	const auto peer = resolvePeer(chatId);
	if (!peer) {
		return toolError(QString("No chat %1 in this client's data").arg(chatId));
	}
	const auto ids = IdsToTL(args["message_ids"].toArray());
	if (ids.isEmpty()) {
		return toolError("message_ids is required");
	}
	// Telegram walks the reporter through a menu; each answer names the option to send next.
	const auto option = QByteArray::fromBase64(
		args.value("option").toString().toLatin1());
	const auto comment = args.value("comment").toString();
	const auto session = _session;
	return awaitMtp([&](auto done, auto fail) {
		session->api().request(MTPmessages_Report(
			peer->input(),
			MTP_vector(ids),
			MTP_bytes(option),
			MTP_string(comment)
		)).done([=](const MTPReportResult &result) {
			auto value = QJsonObject();
			value["success"] = true;
			value["chat_id"] = chatId;
			result.match([&](const MTPDreportResultChooseOption &data) {
				auto options = QJsonArray();
				for (const auto &entry : data.voptions().v) {
					const auto &o = entry.data();
					options.append(QJsonObject{
						{ "text", qs(o.vtext()) },
						{ "option", QString::fromLatin1(o.voption().v.toBase64()) },
					});
				}
				value["status"] = "choose_option";
				value["title"] = qs(data.vtitle());
				value["options"] = options;
				value["next_step"] = "Call report_messages again with the same "
					"message_ids and one of these option values.";
			}, [&](const MTPDreportResultAddComment &data) {
				value["status"] = "add_comment";
				value["comment_optional"] = data.is_optional();
				value["option"] = QString::fromLatin1(
					data.voption().v.toBase64());
				value["next_step"] = "Call report_messages again with this "
					"option and a comment.";
			}, [&](const MTPDreportResultReported &) {
				value["status"] = "reported";
			});
			done(value);
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

QJsonObject Server::toolFaveSticker(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto peer = resolvePeer(args["chat_id"].toVariant().toLongLong());
	const auto item = peer
		? _session->data().message(peer->id, MsgId(args["message_id"].toInt()))
		: nullptr;
	const auto media = item ? item->media() : nullptr;
	const auto document = media ? media->document() : nullptr;
	if (!document || !document->sticker()) {
		return toolError("That message is not a sticker loaded in this client");
	}
	const auto unfave = args.value("unfave").toBool(false);
	const auto session = _session;
	return awaitMtp([&](auto done, auto fail) {
		session->api().request(MTPmessages_FaveSticker(
			document->mtpInput(),
			MTP_bool(unfave)
		)).done([=](const MTPBool &result) {
			session->api().requestSpecialStickersForce(true, false, false);
			auto value = QJsonObject();
			value["success"] = mtpIsTrue(result);
			value["document_id"] = QString::number(document->id);
			value["faved"] = !unfave;
			done(value);
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

QJsonObject Server::toolSaveGif(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto peer = resolvePeer(args["chat_id"].toVariant().toLongLong());
	const auto item = peer
		? _session->data().message(peer->id, MsgId(args["message_id"].toInt()))
		: nullptr;
	const auto media = item ? item->media() : nullptr;
	const auto document = media ? media->document() : nullptr;
	if (!document || !document->isGifv()) {
		return toolError("That message is not a GIF loaded in this client");
	}
	const auto unsave = args.value("unsave").toBool(false);
	const auto session = _session;
	return awaitMtp([&](auto done, auto fail) {
		session->api().request(MTPmessages_SaveGif(
			document->mtpInput(),
			MTP_bool(unsave)
		)).done([=](const MTPBool &result) {
			// The saved-GIF list is throttled; clearing the stamp makes this refresh go out now.
			session->data().stickers().setLastSavedGifsUpdate(0);
			session->api().updateSavedGifs();
			auto value = QJsonObject();
			value["success"] = mtpIsTrue(result);
			value["document_id"] = QString::number(document->id);
			value["saved"] = !unsave;
			done(value);
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

QJsonObject Server::toolSendTodoList(const QJsonObject &args) {
	const auto title = args["title"].toString().trimmed();
	const auto items = args["tasks"].toArray();
	if (title.isEmpty()) {
		return toolError("title is required");
	}
	if (items.isEmpty() || items.size() > TodoListData::kMaxOptions) {
		return toolError(QString("tasks must hold 1 to %1 tasks"
			).arg(TodoListData::kMaxOptions));
	}
	using Flag = MTPDtodoList::Flag;
	const auto flags = (args.value("others_can_append").toBool()
			? Flag::f_others_can_append
			: Flag(0))
		| (args.value("others_can_complete").toBool()
			? Flag::f_others_can_complete
			: Flag(0));
	return sendInputMedia(
		args["chat_id"].toVariant().toLongLong(),
		MTP_inputMediaTodo(MTP_todoList(
			MTP_flags(flags),
			MTP_textWithEntities(
				MTP_string(title),
				MTP_vector<MTPMessageEntity>()),
			TodoItemsToTL(items, 1))),
		args.value("reply_to_message_id").toVariant().toLongLong(),
		args.value("silent").toBool(false),
		"todo_list");
}

QJsonObject Server::toolGetTodoList(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto chatId = args["chat_id"].toVariant().toLongLong();
	const auto messageId = args["message_id"].toInt();
	const auto peer = resolvePeer(chatId);
	const auto item = peer
		? _session->data().message(peer->id, MsgId(messageId))
		: nullptr;
	const auto media = item ? item->media() : nullptr;
	const auto todo = media ? media->todolist() : nullptr;
	if (!todo) {
		return toolError("That message is not a to-do list loaded in this client");
	}
	auto tasks = QJsonArray();
	for (const auto &task : todo->items) {
		auto entry = QJsonObject();
		entry["id"] = task.id;
		entry["text"] = task.text.text;
		entry["completed"] = (task.completionDate != 0);
		if (task.completedBy) {
			entry["completed_by"] = qint64(task.completedBy->id.value);
			entry["completed_date"] = qint64(task.completionDate);
		}
		tasks.append(entry);
	}
	auto value = QJsonObject();
	value["success"] = true;
	value["chat_id"] = chatId;
	value["message_id"] = messageId;
	value["title"] = todo->title.text;
	value["others_can_append"] = todo->othersCanAppend();
	value["others_can_complete"] = todo->othersCanComplete();
	value["tasks"] = tasks;
	return value;
}

QJsonObject Server::toolToggleTodoTasks(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto chatId = args["chat_id"].toVariant().toLongLong();
	const auto messageId = args["message_id"].toInt();
	const auto peer = resolvePeer(chatId);
	if (!peer) {
		return toolError(QString("No chat %1 in this client's data").arg(chatId));
	}
	const auto completed = IdsToTL(args["completed_ids"].toArray());
	const auto incompleted = IdsToTL(args["incompleted_ids"].toArray());
	if (completed.isEmpty() && incompleted.isEmpty()) {
		return toolError("Pass completed_ids and/or incompleted_ids");
	}
	const auto session = _session;
	return awaitMtp([&](auto done, auto fail) {
		session->api().request(MTPmessages_ToggleTodoCompleted(
			peer->input(),
			MTP_int(messageId),
			MTP_vector(completed),
			MTP_vector(incompleted)
		)).done([=](const MTPUpdates &result) {
			session->api().applyUpdates(result);
			auto value = QJsonObject();
			value["success"] = true;
			value["chat_id"] = chatId;
			value["message_id"] = messageId;
			value["completed_ids"] = args["completed_ids"];
			value["incompleted_ids"] = args["incompleted_ids"];
			done(value);
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

QJsonObject Server::toolAppendTodoTasks(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto chatId = args["chat_id"].toVariant().toLongLong();
	const auto messageId = args["message_id"].toInt();
	const auto peer = resolvePeer(chatId);
	const auto item = peer
		? _session->data().message(peer->id, MsgId(messageId))
		: nullptr;
	const auto media = item ? item->media() : nullptr;
	const auto todo = media ? media->todolist() : nullptr;
	if (!todo) {
		return toolError("That message is not a to-do list loaded in this client");
	}
	const auto items = args["tasks"].toArray();
	if (items.isEmpty()) {
		return toolError("tasks is required");
	}
	// New task ids continue after the highest existing one, as the official client numbers them.
	auto nextId = 1;
	for (const auto &task : todo->items) {
		nextId = std::max(nextId, task.id + 1);
	}
	const auto list = TodoItemsToTL(items, nextId);
	const auto session = _session;
	return awaitMtp([&](auto done, auto fail) {
		session->api().request(MTPmessages_AppendTodoList(
			peer->input(),
			MTP_int(messageId),
			list
		)).done([=](const MTPUpdates &result) {
			session->api().applyUpdates(result);
			auto value = QJsonObject();
			value["success"] = true;
			value["chat_id"] = chatId;
			value["message_id"] = messageId;
			value["first_new_id"] = nextId;
			value["added"] = items.size();
			done(value);
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

} // namespace MCP

// Layer 234 additions: transcription models, bot invites, AI compose style, widgets.
namespace MCP {

QJsonObject Server::toolListTranscriptionModels(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto version = args.value("version").toInt(0);
	const auto session = _session;
	return awaitMtp([&](auto done, auto fail) {
		session->api().request(MTPmessages_GetTranscriptionModels(
			MTP_int(version)
		)).done([=](const MTPVector<MTPTranscriptionModel> &result) {
			auto models = QJsonArray();
			for (const auto &model : result.v) {
				const auto &data = model.data();
				const auto document = session->data().processDocument(
					data.vdocument());
				auto languages = QJsonArray();
				for (const auto &language : data.vlanguages().v) {
					languages.append(qs(language));
				}
				models.append(QJsonObject{
					{ "version", data.vversion().v },
					{ "languages", languages },
					{ "document_id", QString::number(document->id) },
					{ "file_name", document->filename() },
					{ "size", qint64(document->size) },
				});
			}
			done(QJsonObject{
				{ "success", true },
				{ "models", models },
				{ "count", models.size() },
			});
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

QJsonObject Server::toolInviteUsersToBot(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto peer = resolvePeer(args["bot_id"].toVariant().toLongLong());
	const auto bot = peer ? peer->asUser() : nullptr;
	if (!bot || !bot->isBot()) {
		return toolError("bot_id must be the user id of a bot this client knows");
	}
	auto users = QVector<MTPInputUser>();
	for (const auto &id : args["user_ids"].toArray()) {
		const auto p = resolvePeer(id.toVariant().toLongLong());
		const auto user = p ? p->asUser() : nullptr;
		if (!user) {
			return toolError(QString("user_ids: no user %1 in this client's data"
				).arg(id.toVariant().toLongLong()));
		}
		users.push_back(user->inputUser());
	}
	if (users.isEmpty()) {
		return toolError("user_ids must list at least one user");
	}
	const auto session = _session;
	const auto count = int(users.size());
	return awaitMtp([&](auto done, auto fail) {
		session->api().request(MTPmessages_InviteUsersToBot(
			bot->inputUser(),
			MTP_vector<MTPInputUser>(users)
		)).done([=](const MTPBool &result) {
			done(QJsonObject{
				{ "success", mtpIsTrue(result) },
				{ "invited", count },
			});
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

QJsonObject Server::toolSetChatAiStyle(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto chatId = args["chat_id"].toVariant().toLongLong();
	const auto peer = resolvePeer(chatId);
	if (!peer) {
		return toolError(QString("No chat %1 in this client's data").arg(chatId));
	}
	const auto tone = args.value("tone").toString();
	const auto prompt = args.value("custom_prompt").toString();
	const auto toLang = args.value("to_lang").toString();
	const auto emojify = args.value("emojify").toBool();
	const auto proofread = args.value("proofread").toBool();
	const auto clear = tone.isEmpty() && prompt.isEmpty() && toLang.isEmpty()
		&& !emojify && !proofread;
	using StyleFlag = MTPDinputAiComposeStyle::Flag;
	const auto styleFlags = ((tone.isEmpty() && prompt.isEmpty())
			? StyleFlag()
			: StyleFlag::f_tone)
		| (toLang.isEmpty() ? StyleFlag() : StyleFlag::f_to_lang)
		| (emojify ? StyleFlag::f_emojify : StyleFlag())
		| (proofread ? StyleFlag::f_proofread : StyleFlag());
	const auto style = MTP_inputAiComposeStyle(
		MTP_flags(styleFlags),
		prompt.isEmpty()
			? MTP_inputAiComposeToneDefault(MTP_string(tone))
			: MTP_inputAiComposeToneSingleUse(MTP_string(prompt)),
		MTP_string(toLang));
	using Flag = MTPaicompose_SetChatStyle::Flag;
	const auto session = _session;
	return awaitMtp([&](auto done, auto fail) {
		session->api().request(MTPaicompose_SetChatStyle(
			MTP_flags(clear ? Flag() : Flag::f_style),
			peer->input(),
			style
		)).done([=](const MTPBool &result) {
			done(QJsonObject{
				{ "success", mtpIsTrue(result) },
				{ "chat_id", chatId },
				{ "cleared", clear },
			});
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

// The widget's HTML is untrusted bot code, so only its metadata and data blobs are returned.
QJsonObject Server::toolGetMessageWidget(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto chatId = args["chat_id"].toVariant().toLongLong();
	const auto msgId = args["message_id"].toVariant().toLongLong();
	const auto peer = resolvePeer(chatId);
	const auto item = peer
		? _session->data().message(peer->id, MsgId(msgId))
		: nullptr;
	if (!item) {
		return toolError(QString("Message %1 in chat %2 is not loaded"
			).arg(msgId).arg(chatId));
	}
	const auto widget = dynamic_cast<Tgw::WidgetMedia*>(item->media());
	if (!widget) {
		return toolError("This message has no HTML widget");
	}
	const auto &fields = widget->fields();
	auto result = QJsonObject{
		{ "success", true },
		{ "chat_id", chatId },
		{ "message_id", msgId },
		{ "width", fields.anchors.width },
		{ "height", fields.anchors.height },
		{ "is_copy", fields.flags.isCopy },
		{ "can_query", fields.flags.canQuery },
		{ "background_query", fields.flags.backgroundQuery },
		{ "payload_bytes", int(fields.payload.size()) },
	};
	if (fields.widgetId) {
		result["widget_id"] = QString::number(*fields.widgetId);
	}
	if (fields.state.publicData) {
		result["public_data"] = QString::fromUtf8(*fields.state.publicData);
	}
	if (fields.state.chatData) {
		result["chat_data"] = QString::fromUtf8(*fields.state.chatData);
	}
	return result;
}

} // namespace MCP
