// News feed, staking, bot profile widget and local dictation tools (Telegram 7.5,
// API layer 236) for the Telegram Desktop MCP integration.
//
// Staking moves are not here: wallet.stake and wallet.unstake only prepare a TON
// message the local wallet signs behind the vault unlock, like the on-chain gift
// moves, so they stay in the app. get_staking_info reads the same numbers.
//
// For license and copyright information please follow this link:
// https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL

#include "mcp_server_includes.h"

#include "data/data_document.h"
#include "data/data_media_types.h"
#include "data/data_user.h"
#include "history/history.h"
#include "history/history_item.h"
#include "speech/speech_transcriber.h"

namespace MCP {
namespace {

// The feed of channels the user added to News; the For You feed is separate.
constexpr auto kAddedFeedFilterId = 0;

[[nodiscard]] QJsonObject FeedPositionJson(const MTPFeedPosition &position) {
	const auto &data = position.data();
	return QJsonObject{
		{ "date", data.vdate().v },
		{ "chat_id", qint64(peerFromMTP(data.vpeer()).value) },
		{ "message_id", data.vid().v },
	};
}

[[nodiscard]] QString WidgetBytes(const std::optional<QByteArray> &bytes) {
	return bytes ? QString::fromUtf8(*bytes) : QString();
}

} // namespace

// Positions name a message by date, chat and id, as get_news_feed returns them.
std::optional<MTPFeedPosition> Server::feedPosition(const QJsonValue &value) {
	const auto object = value.toObject();
	const auto peer = resolvePeer(int64Arg(object.value("chat_id")));
	const auto date = object.value("date").toInt();
	const auto id = object.value("message_id").toInt();
	if (!peer || !date || id <= 0) {
		return std::nullopt;
	}
	return MTP_feedPosition(MTP_int(date), peerToMTP(peer->id), MTP_int(id));
}

QJsonArray Server::feedMessagesJson(const MTPVector<MTPMessage> &messages) {
	auto result = QJsonArray();
	for (const auto &message : messages.v) {
		const auto item = _session->data().addNewMessage(
			message,
			MessageFlags(),
			NewMessageType::Existing);
		if (!item) {
			continue;
		}
		auto entry = extractMessageJson(item);
		entry["chat_id"] = qint64(item->history()->peer->id.value);
		entry["chat_name"] = item->history()->peer->name();
		result.append(entry);
	}
	return result;
}

QJsonObject Server::toolGetNewsFeed(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto offset = args.contains("offset")
		? feedPosition(args.value("offset"))
		: std::nullopt;
	if (args.contains("offset") && !offset) {
		return toolError("offset must be a next_offset object from "
			"get_news_feed: date, chat_id and message_id of a known chat");
	}
	const auto limit = clampLimit(args.value("limit").toInt(20), 20, 100);
	using Flag = MTPfeed_GetFeed::Flag;
	const auto session = _session;
	return awaitMtp([&](auto done, auto fail) {
		session->api().request(MTPfeed_GetFeed(
			MTP_flags(offset ? Flag::f_offset_position : Flag()),
			MTP_int(kAddedFeedFilterId),
			MTPFeedSourcesSettings(),
			offset.value_or(MTPFeedPosition()),
			MTP_int(0), // add_offset
			MTP_int(limit),
			MTPFeedPosition(), // max_position
			MTPFeedPosition(), // min_position
			MTP_long(0) // hash
		)).done([=](const MTPfeed_FeedMessages &result) {
			result.match([&](const MTPDfeed_feedMessages &data) {
				session->data().processUsers(data.vusers());
				session->data().processChats(data.vchats());
				const auto messages = feedMessagesJson(data.vmessages());
				auto value = QJsonObject{
					{ "success", true },
					{ "messages", messages },
					{ "count", messages.size() },
				};
				if (const auto min = data.vmin_position()) {
					value["next_offset"] = FeedPositionJson(*min);
				}
				if (const auto read = data.vread_max_position()) {
					value["read_max_position"] = FeedPositionJson(*read);
				}
				done(value);
			}, [&](const MTPDfeed_feedMessagesNotModified &) {
				done(QJsonObject{
					{ "success", true },
					{ "messages", QJsonArray() },
					{ "count", 0 },
				});
			});
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

QJsonObject Server::toolGetForYouFeed(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto query = args.value("query").toString().trimmed();
	const auto limit = clampLimit(args.value("limit").toInt(20), 20, 100);
	using Flag = MTPfeed_GetForYou::Flag;
	const auto flags = (query.isEmpty() ? Flag() : Flag::f_query)
		| (args.value("refresh").toBool() ? Flag::f_refresh : Flag());
	const auto session = _session;
	return awaitMtp([&](auto done, auto fail) {
		session->api().request(MTPfeed_GetForYou(
			MTP_flags(flags),
			MTP_string(query),
			MTP_int(limit)
		)).done([=](const MTPfeed_ForYouFeed &result) {
			const auto &data = result.data();
			session->data().processUsers(data.vusers());
			session->data().processChats(data.vchats());
			auto items = QJsonArray();
			for (const auto &item : data.vitems().v) {
				item.match([&](const MTPDfeedItemMessage &fields) {
					const auto list = feedMessagesJson(
						MTP_vector<MTPMessage>(1, fields.vmessage()));
					if (!list.isEmpty()) {
						auto entry = list.at(0).toObject();
						entry["item"] = "message";
						items.append(entry);
					}
				}, [&](const MTPDfeedItemMessageGroup &fields) {
					items.append(QJsonObject{
						{ "item", "group" },
						{ "messages", feedMessagesJson(fields.vmessages()) },
					});
				}, [&](const MTPDfeedItemInterestCategories &) {
					items.append(QJsonObject{
						{ "item", "interest_categories" },
						{ "note", "The app asks for interests here; see "
							"list_feed_interests." },
					});
				});
			}
			auto value = QJsonObject{
				{ "success", true },
				{ "items", items },
				{ "count", items.size() },
			};
			if (const auto id = data.vrecommendation_id()) {
				value["recommendation_id"] = QString::number(id->v);
			}
			done(value);
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

QJsonObject Server::toolMarkFeedRead(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto position = feedPosition(args.value("max_position"));
	if (!position) {
		return toolError("max_position is required: date, chat_id and "
			"message_id of the newest post to mark read, from get_news_feed");
	}
	const auto session = _session;
	return awaitMtp([&](auto done, auto fail) {
		session->api().request(MTPfeed_ReadFeed(
			MTP_int(kAddedFeedFilterId),
			*position
		)).done([=](const MTPUpdates &result) {
			session->api().applyUpdates(result);
			done(QJsonObject{
				{ "success", true },
				{ "max_position", FeedPositionJson(*position) },
			});
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

QJsonObject Server::toolListFeedInterests(const QJsonObject &args) {
	Q_UNUSED(args);
	if (!_session) {
		return toolError("No active session");
	}
	const auto session = _session;
	return awaitMtp([&](auto done, auto fail) {
		session->api().request(MTPfeed_GetInterestCategories(
			MTP_long(0) // hash
		)).done([=](const MTPfeed_InterestCategories &result) {
			result.match([&](const MTPDfeed_interestCategories &data) {
				auto selected = QJsonArray();
				for (const auto &id : data.vselected().v) {
					selected.append(id.v);
				}
				auto categories = QJsonArray();
				for (const auto &category : data.vcategories().v) {
					const auto &fields = category.data();
					auto entry = QJsonObject{
						{ "id", fields.vid().v },
						{ "title", qs(fields.vtitle()) },
						{ "selected", selected.contains(fields.vid().v) },
					};
					if (const auto emoji = fields.vemoji()) {
						entry["emoji"] = qs(*emoji);
					}
					categories.append(entry);
				}
				done(QJsonObject{
					{ "success", true },
					{ "categories", categories },
					{ "selected", selected },
				});
			}, [&](const MTPDfeed_interestCategoriesNotModified &) {
				fail(u"FEED_INTERESTS_NOT_MODIFIED"_q);
			});
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

QJsonObject Server::toolSetFeedInterests(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	if (!args.value("category_ids").isArray()) {
		return toolError("category_ids is required: the ids from "
			"list_feed_interests to keep selected; an empty array clears them");
	}
	auto ids = QVector<MTPint>();
	auto echoed = QJsonArray();
	for (const auto &value : args.value("category_ids").toArray()) {
		ids.push_back(MTP_int(value.toInt()));
		echoed.append(value.toInt());
	}
	const auto session = _session;
	return awaitMtp([&](auto done, auto fail) {
		session->api().request(MTPfeed_SetInterestCategories(
			MTP_vector<MTPint>(ids)
		)).done([=](const MTPBool &result) {
			done(QJsonObject{
				{ "success", mtpIsTrue(result) },
				{ "category_ids", echoed },
			});
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

QJsonObject Server::toolRateFeedPost(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto peer = resolvePeer(int64Arg(args.value("chat_id")));
	const auto msgId = args.value("message_id").toInt();
	const auto rating = args.value("rating").toString();
	if (!peer || msgId <= 0) {
		return toolError("chat_id of a known channel and message_id are "
			"required");
	} else if (rating != "like" && rating != "dislike") {
		return toolError("rating must be like or dislike");
	}
	const auto session = _session;
	const auto finish = [=](auto done) {
		return [=](const MTPBool &result) {
			done(QJsonObject{
				{ "success", mtpIsTrue(result) },
				{ "chat_id", qint64(peer->id.value) },
				{ "message_id", msgId },
				{ "rating", rating },
			});
		};
	};
	return awaitMtp([&](auto done, auto fail) {
		const auto failed = [=](const MTP::Error &error) {
			fail(error.type());
		};
		if (rating == "like") {
			session->api().request(MTPfeed_LikePost(
				peer->input(),
				MTP_int(msgId)
			)).done(finish(done)).fail(failed).send();
		} else {
			session->api().request(MTPfeed_DislikePost(
				peer->input(),
				MTP_int(msgId)
			)).done(finish(done)).fail(failed).send();
		}
	});
}

QJsonObject Server::toolSetChannelInNews(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto peer = resolvePeer(int64Arg(args.value("channel_id")));
	const auto channel = peer ? peer->asBroadcast() : nullptr;
	if (!channel) {
		return toolError("channel_id must be a known broadcast channel");
	} else if (!args.contains("in_news")) {
		return toolError("in_news is required: true adds the channel to "
			"News, false removes it");
	}
	const auto inNews = args.value("in_news").toBool();
	const auto session = _session;
	return awaitMtp([&](auto done, auto fail) {
		session->api().request(MTPchannels_EditChannelNews(
			channel->inputChannel(),
			MTP_bool(inNews)
		)).done([=](const MTPUpdates &result) {
			session->api().applyUpdates(result);
			done(QJsonObject{
				{ "success", true },
				{ "channel_id", qint64(channel->id.value) },
				{ "in_news", inNews },
			});
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

QJsonObject Server::toolJoinChannel(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto peer = resolvePeer(int64Arg(args.value("channel_id")));
	const auto channel = peer ? peer->asChannel() : nullptr;
	if (!channel) {
		return toolError("channel_id must be a channel or supergroup this "
			"client knows (resolve a username first)");
	}
	const auto forNews = args.value("for_news").toBool();
	using Flag = MTPchannels_JoinChannel::Flag;
	const auto session = _session;
	return awaitMtp([&](auto done, auto fail) {
		session->api().request(MTPchannels_JoinChannel(
			MTP_flags(forNews ? Flag::f_for_news : Flag()),
			channel->inputChannel()
		)).done([=](const MTPmessages_ChatInviteJoinResult &result) {
			auto value = QJsonObject{
				{ "success", true },
				{ "channel_id", qint64(channel->id.value) },
				{ "for_news", forNews },
			};
			result.match([&](const MTPDmessages_chatInviteJoinResultOk &data) {
				session->api().applyUpdates(data.vupdates());
			}, [&](const MTPDmessages_chatInviteJoinResultWebView &) {
				value["success"] = false;
				value["error"] = "Joining needs a bot web view, which "
					"only the app can show";
			});
			done(value);
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

QJsonObject Server::toolGetStakingInfo(const QJsonObject &args) {
	Q_UNUSED(args);
	if (!_session) {
		return toolError("No active session");
	}
	const auto session = _session;
	return awaitMtp([&](auto done, auto fail) {
		session->api().request(MTPwallet_GetStakingInfo(
		)).done([=](const MTPwallet_StakingInfo &result) {
			const auto &data = result.data();
			done(QJsonObject{
				{ "success", true },
				{ "apr", data.vapr().v },
				{ "staked_nano", qint64(data.vstaked().v) },
				{ "available_nano", qint64(data.vavailable().v) },
				{ "pending_nano", qint64(data.vpending_ton().v) },
				{ "round_closes_at", data.vround_closes_at().v },
				{ "halted", data.is_halted() },
				{ "deposits_closed", data.is_deposits_closed() },
				{ "note", "Staking and unstaking are signed by the wallet "
					"in the app; this server only reads." },
			});
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

QJsonObject Server::toolGetBotProfileWidget(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto peer = resolvePeer(int64Arg(args.value("bot_id")));
	const auto bot = peer ? peer->asUser() : nullptr;
	if (!bot || !bot->isBot()) {
		return toolError("bot_id must be a bot this client knows");
	}
	const auto widget = bot->botProfileWidget();
	if (!widget) {
		return QJsonObject{
			{ "success", true },
			{ "bot_id", qint64(bot->id.value) },
			{ "has_widget", false },
			{ "note", "No profile widget is known; get_full_user loads the "
				"bot's full profile, which carries it." },
		};
	}
	auto value = QJsonObject{
		{ "success", true },
		{ "bot_id", qint64(bot->id.value) },
		{ "has_widget", true },
		{ "can_query", widget->canQuery },
		{ "background_query", widget->backgroundQuery },
		{ "payload_bytes", int(widget->payload.size()) },
		{ "note", "The widget's HTML is bot code and is never returned "
			"or run." },
	};
	if (widget->chatData) {
		value["chat_data"] = WidgetBytes(widget->chatData);
	}
	if (widget->publicData) {
		value["public_data"] = WidgetBytes(widget->publicData);
	}
	if (!args.value("refresh").toBool()) {
		return value;
	}
	const auto hash = widget->publicDataHash.value_or(0);
	const auto session = _session;
	return awaitMtp([&](auto done, auto fail) {
		session->api().request(MTPbots_GetProfileWidgetPublicData(
			bot->inputUser(),
			MTP_long(hash)
		)).done([=](const MTPmessages_WidgetPublicData &result) {
			auto refreshed = value;
			result.match([&](const MTPDmessages_widgetPublicData &data) {
				refreshed["public_data"] = qs(data.vdata());
				refreshed["public_data_period"] = data.vperiod().v;
			}, [&](const MTPDmessages_widgetPublicDataNotModified &) {
				refreshed["public_data_not_modified"] = true;
			});
			done(refreshed);
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

QJsonObject Server::toolSetBotSettings(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto peer = resolvePeer(int64Arg(args.value("bot_id")));
	const auto bot = peer ? peer->asUser() : nullptr;
	if (!bot || !bot->isBot()) {
		return toolError("bot_id must be a bot you own");
	}
	using Flag = MTPbots_SetBotSettings::Flag;
	auto flags = MTPbots_SetBotSettings::Flags(Flag::f_bot);
	auto changed = QJsonObject();
	const auto flag = [&](const char *key, Flag value) -> MTPBool {
		if (!args.contains(key)) {
			return MTPBool();
		}
		flags |= value;
		changed[key] = args.value(key).toBool();
		return MTP_bool(args.value(key).toBool());
	};
	const auto inlineMode = flag("inline_mode", Flag::f_inline_mode);
	const auto inlineGeo = flag("inline_geo", Flag::f_inline_geo);
	const auto noChats = flag("no_chats", Flag::f_nochats);
	const auto chatHistory = flag("chat_history", Flag::f_chat_history);
	const auto business = flag("business", Flag::f_business);
	const auto canManageBots = flag("can_manage_bots", Flag::f_can_manage_bots);
	const auto guestChat = flag("guest_chat", Flag::f_guestchat);
	const auto guard = flag("guard", Flag::f_guard);
	const auto forumView = flag("forum_view", Flag::f_forum_view);
	const auto forumTopics = flag(
		"forum_can_manage_topics",
		Flag::f_forum_can_manage_topics);
	const auto forumSidebar = flag("forum_sidebar", Flag::f_forum_sidebar);
	const auto botToBot = flag(
		"bot_to_bot_communication",
		Flag::f_bot_to_bot_communication_mode);
	const auto placeholder = args.value("inline_placeholder").toString();
	if (args.contains("inline_placeholder")) {
		flags |= Flag::f_inline_placeholder;
		changed["inline_placeholder"] = placeholder;
	}
	const auto feedback = args.value("inline_feedback").toInt();
	if (args.contains("inline_feedback")) {
		flags |= Flag::f_inline_feedback;
		changed["inline_feedback"] = feedback;
	}
	const auto callbackMode = args.value("callback_mode").toString();
	if (args.contains("callback_mode")) {
		flags |= Flag::f_callback_mode;
		changed["callback_mode"] = callbackMode;
	}
	if (changed.isEmpty()) {
		return toolError("Pass at least one setting to change");
	}
	const auto session = _session;
	return awaitMtp([&](auto done, auto fail) {
		session->api().request(MTPbots_SetBotSettings(
			MTP_flags(flags),
			bot->inputUser(),
			inlineMode,
			MTP_string(placeholder),
			inlineGeo,
			MTP_int(feedback),
			noChats,
			chatHistory,
			business,
			canManageBots,
			guestChat,
			guard,
			forumView,
			forumTopics,
			forumSidebar,
			botToBot,
			MTP_string(callbackMode)
		)).done([=](const MTPUser &result) {
			session->data().processUser(result);
			done(QJsonObject{
				{ "success", true },
				{ "bot_id", qint64(bot->id.value) },
				{ "changed", changed },
			});
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

QJsonObject Server::toolReportNotSpam(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto peer = resolvePeer(int64Arg(args.value("chat_id")));
	if (!peer) {
		return toolError("chat_id must be a chat this client knows");
	}
	const auto session = _session;
	return awaitMtp([&](auto done, auto fail) {
		session->api().request(MTPmessages_ReportNotSpam(
			peer->input()
		)).done([=](const MTPBool &result) {
			if (mtpIsTrue(result)) {
				peer->setSpamMarked(false);
			}
			done(QJsonObject{
				{ "success", mtpIsTrue(result) },
				{ "chat_id", qint64(peer->id.value) },
			});
		}).fail([=](const MTP::Error &error) {
			fail(error.type());
		}).send();
	});
}

QJsonObject Server::toolTranscribeVoiceLocal(const QJsonObject &args) {
	if (!_session) {
		return toolError("No active session");
	}
	const auto peer = resolvePeer(int64Arg(args.value("chat_id")));
	const auto msgId = MsgId(args.value("message_id").toInt());
	const auto item = peer
		? _session->data().message(peer->id, msgId)
		: nullptr;
	if (!item) {
		return toolError("No loaded message with this chat_id and "
			"message_id");
	}
	const auto media = item->media();
	const auto document = media ? media->document() : nullptr;
	if (!document || (!document->isVoiceMessage()
			&& !document->isAudioFile()
			&& !document->isVideoMessage())) {
		return toolError("The message has no voice, audio or round video");
	}
	using Result = Speech::TranscriptionResult;
	auto text = QString();
	auto transcriber = std::unique_ptr<Speech::Transcriber>();
	auto value = awaitMtp([&](auto done, auto fail) {
		transcriber = std::make_unique<Speech::Transcriber>(
			document,
			item->fullId(),
			[&](std::vector<Speech::Transcriber::Unit> units) {
				for (const auto &unit : units) {
					if (!text.isEmpty() && !unit.join) {
						text.append(QChar(' '));
					}
					text.append(unit.text);
				}
			},
			[&, done, fail](Result result) {
				switch (result) {
				case Result::Done:
					done(QJsonObject{
						{ "success", true },
						{ "text", text },
						{ "engine", "local" },
					});
					break;
				case Result::Unavailable:
					fail(u"Local dictation is unavailable: download a "
						"speech model in Settings > Dictation first"_q);
					break;
				case Result::TooLong:
					fail(u"The recording is too long for local "
						"dictation"_q);
					break;
				case Result::Failed:
					fail(u"Local dictation failed to decode or recognize "
						"the recording"_q);
					break;
				}
			});
		transcriber->start();
	}, 180000);
	transcriber = nullptr;
	value["chat_id"] = qint64(peer->id.value);
	value["message_id"] = qint64(msgId.bare);
	return value;
}

} // namespace MCP
