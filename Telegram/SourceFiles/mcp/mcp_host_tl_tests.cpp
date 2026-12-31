// This file is part of Telegram Desktop MCP integration.
//
// For license and copyright information please follow this link:
// https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL

#include "mcp/mcp_host_journal.h"
#include "mcp/mcp_host_notify.h"
#include "data/data_delete_up_to.h"
#include "mcp/mcp_host_tl.h"

#include "scheme.h"
#include "mtproto/details/mtproto_dump_to_text.h"

#include <QtCore/QJsonArray>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonDocument>
#include <QtCore/QTemporaryDir>

#include <chrono>
#include <cstdio>
#include <filesystem>

namespace MTP::details {

bool DumpToTextCore(
		DumpToTextBuffer &to,
		const mtpPrime *&from,
		const mtpPrime *end,
		mtpTypeId cons,
		uint32 level,
		mtpPrime vcons) {
	return false;
}

} // namespace MTP::details

namespace {

int Failures = 0;
int Checks = 0;

void Check(bool condition, const char *what) {
	++Checks;
	if (!condition) {
		++Failures;
		std::fprintf(stderr, "FAIL: %s\n", what);
	}
}

template <typename Request>
QByteArray Typed(const Request &request) {
	auto buffer = mtpBuffer();
	request.write(buffer);
	return QByteArray(
		reinterpret_cast<const char*>(buffer.constData()),
		buffer.size() * sizeof(mtpPrime));
}

QJsonObject Json(const char *text) {
	return QJsonDocument::fromJson(QByteArray(text)).object();
}

void TestGetHistory() {
	const auto function = MCP::HostTl::FindFunction(u"messages.getHistory"_q);
	Check(function != nullptr, "messages.getHistory is in the table");
	if (!function) {
		return;
	}
	const auto call = MCP::HostTl::EncodeCall(*function, Json(R"({
		"peer": {"_": "inputPeerUser", "user_id": "1234567890123", "access_hash": "-5"},
		"offset_id": 10, "offset_date": 0, "add_offset": 0, "limit": 50,
		"max_id": 0, "min_id": 0, "hash": "0"
	})"));
	Check(call.error.isEmpty(), "getHistory encodes");
	Check(call.resultType == u"messages.Messages"_q, "getHistory result type");
	const auto typed = Typed(MTPmessages_GetHistory(
		MTP_inputPeerUser(MTP_long(1234567890123LL), MTP_long(-5)),
		MTP_int(10),
		MTP_int(0),
		MTP_int(0),
		MTP_int(50),
		MTP_int(0),
		MTP_int(0),
		MTP_long(0)));
	Check(call.data == typed, "getHistory bytes match the generated serializer");
}

void TestSendMessage() {
	const auto function = MCP::HostTl::FindFunction(u"messages.sendMessage"_q);
	if (!function) {
		Check(false, "messages.sendMessage is in the table");
		return;
	}
	const auto call = MCP::HostTl::EncodeCall(*function, Json(R"({
		"silent": true, "no_webpage": false,
		"peer": {"_": "inputPeerSelf"},
		"message": "héllo, a string long enough to pass the short form? no",
		"random_id": "77",
		"entities": [{"_": "messageEntityBold", "offset": 0, "length": 5}],
		"schedule_date": 1800000000
	})"));
	Check(call.error.isEmpty(), "sendMessage encodes");
	using Flag = MTPmessages_SendMessage::Flag;
	const auto typed = Typed(MTPmessages_SendMessage(
		MTP_flags(Flag::f_silent | Flag::f_entities | Flag::f_schedule_date),
		MTP_inputPeerSelf(),
		MTPInputReplyTo(),
		MTP_string(u"héllo, a string long enough to pass the short form? no"_q),
		MTP_long(77),
		MTPReplyMarkup(),
		MTP_vector<MTPMessageEntity>(
			1,
			MTP_messageEntityBold(MTP_int(0), MTP_int(5))),
		MTP_int(1800000000),
		MTPint(),
		MTPInputPeer(),
		MTPInputQuickReplyShortcut(),
		MTPlong(),
		MTPlong(),
		MTPSuggestedPost(),
		MTPInputRichMessage()));
	Check(call.data == typed, "sendMessage bytes match the generated serializer");

	const auto text = QString(300, QChar('x'));
	auto longParams = Json(R"({"peer": {"_": "inputPeerSelf"}, "random_id": "1"})");
	longParams["message"] = text;
	const auto longCall = MCP::HostTl::EncodeCall(*function, longParams);
	const auto longTyped = Typed(MTPmessages_SendMessage(
		MTP_flags(Flag(0)),
		MTP_inputPeerSelf(),
		MTPInputReplyTo(),
		MTP_string(text),
		MTP_long(1),
		MTPReplyMarkup(),
		MTPVector<MTPMessageEntity>(),
		MTPint(),
		MTPint(),
		MTPInputPeer(),
		MTPInputQuickReplyShortcut(),
		MTPlong(),
		MTPlong(),
		MTPSuggestedPost(),
		MTPInputRichMessage()));
	Check(longCall.data == longTyped, "a string of 254+ bytes matches");

	const auto missing = MCP::HostTl::EncodeCall(*function, Json(R"({
		"peer": {"_": "inputPeerSelf"}, "random_id": "1"
	})"));
	Check(missing.error.startsWith(u"message:"_q), "a missing field is named");
	const auto unknown = MCP::HostTl::EncodeCall(*function, Json(R"({
		"peer": {"_": "inputPeerSelf"}, "message": "x", "random_id": "1",
		"mesage": "typo"
	})"));
	Check(unknown.error.startsWith(u"mesage:"_q), "an unknown field is named");
	const auto wrong = MCP::HostTl::EncodeCall(*function, Json(R"({
		"peer": {"_": "inputUserSelf"}, "message": "x", "random_id": "1"
	})"));
	Check(wrong.error.startsWith(u"peer:"_q), "a constructor of the wrong type is refused");
}

void TestDecode() {
	using Flag = MTPDmessages_messagesSlice::Flag;
	const auto typed = Typed(MTPmessages_Messages(MTP_messages_messagesSlice(
		MTP_flags(Flag::f_inexact | Flag::f_offset_id_offset),
		MTP_int(42),
		MTPint(),
		MTP_int(5),
		MTPSearchPostsFlood(),
		MTP_vector<MTPMessage>(
			1,
			MTP_messageEmpty(MTP_flags(0), MTP_int(7), MTPPeer())),
		MTP_vector<MTPForumTopic>(),
		MTP_vector<MTPChat>(1, MTP_chatEmpty(MTP_long(9))),
		MTP_vector<MTPUser>(1, MTP_userEmpty(MTP_long(1234567890123LL))))));
	const auto decoded = MCP::HostTl::Decode(typed, u"messages.Messages"_q);
	Check(decoded.error.isEmpty(), "messagesSlice decodes");
	const auto object = decoded.value.toObject();
	Check(object["_"].toString() == u"messages.messagesSlice"_q, "constructor name");
	Check(object["inexact"].toBool(), "a set true flag reads as true");
	Check(!object.contains(u"next_rate"_q), "an unset flag field is absent");
	Check(object["offset_id_offset"].toInt() == 5, "a set flag field is read");
	Check(object["count"].toInt() == 42, "int field");
	Check(object["messages"].toArray().at(0).toObject()["id"].toInt() == 7, "nested vector object");
	Check(object["users"].toArray().at(0).toObject()["id"].toString()
		== u"1234567890123"_q, "long reads as a decimal string");

	const auto truncated = MCP::HostTl::Decode(typed.left(typed.size() - 4), u"messages.Messages"_q);
	Check(!truncated.error.isEmpty(), "a truncated answer is an error, not a value");

	const auto yes = Typed(MTPBool(MTP_boolTrue()));
	Check(MCP::HostTl::Decode(yes, u"Bool"_q).value.toBool(), "Bool decodes");
}


MCP::Host::JournalCipher Cipher(char key) {
	return {
		.encrypt = [=](const QByteArray &plain) {
			auto result = QByteArray("J") + key + plain;
			for (auto i = 2; i < result.size(); ++i) {
				result[i] = char(result[i] ^ key);
			}
			return result;
		},
		.decrypt = [=](const QByteArray &sealed)
		-> std::optional<QByteArray> {
			if (sealed.size() < 2 || sealed[0] != 'J' || sealed[1] != key) {
				return std::nullopt;
			}
			auto result = sealed.mid(2);
			for (auto &c : result) {
				c = char(c ^ key);
			}
			return result;
		},
	};
}

QJsonObject Event(int n) {
	return QJsonObject{
		{ "kind", "newMessage" },
		{ "n", n },
		{ "text", QString(100, QChar('x')) },
	};
}

void TestJournalAppendAndReopen() {
	auto dir = QTemporaryDir();
	const auto path = dir.path() + "/j";
	const auto limits = MCP::Host::JournalLimits{ .segmentEntries = 4 };
	{
		auto journal = MCP::Host::Journal(path, Cipher('a'), limits);
		for (auto i = 1; i <= 10; ++i) {
			Check(journal.append(Event(i)) == i, "journal seqs count from 1");
		}
		Check(journal.headSeq() == 10, "journal head after appends");
		Check(journal.entries() == 10, "journal keeps every entry");
	}
	auto journal = MCP::Host::Journal(path, Cipher('a'), limits);
	Check(journal.headSeq() == 10, "journal head survives a reopen");
	Check(journal.append(Event(11)) == 11, "journal seq continues after reopen");
	const auto all = journal.read(0, 100);
	Check(all.size() == 11, "journal reads back every entry");
	Check(!all.empty() && all.front().event["n"].toInt() == 1,
		"journal read starts at the oldest");
}

void TestJournalReplayAfterSeq() {
	auto dir = QTemporaryDir();
	auto journal = MCP::Host::Journal(
		dir.path() + "/j",
		Cipher('a'),
		{ .segmentEntries = 3 });
	for (auto i = 1; i <= 9; ++i) {
		journal.append(Event(i));
	}
	const auto page = journal.read(4, 3);
	Check(page.size() == 3, "journal replay honours the limit");
	Check(page.size() == 3
		&& page[0].seq == 5
		&& page[2].seq == 7
		&& !page[0].gapTo
		&& page[0].event["n"].toInt() == 5,
		"journal replay starts after the seq");
	Check(journal.read(9, 10).empty(), "journal replay at head is empty");
}

void TestJournalGaps() {
	auto dir = QTemporaryDir();
	auto now = int64(QDateTime::currentSecsSinceEpoch());
	auto journal = MCP::Host::Journal(
		dir.path() + "/count",
		Cipher('a'),
		{ .segmentEntries = 10, .maxEntries = 30 },
		[&] { return now; });
	for (auto i = 1; i <= 55; ++i) {
		journal.append(Event(i));
	}
	Check(journal.entries() <= 30, "journal prunes past maxEntries");
	const auto tail = journal.tailSeq();
	Check(tail > 1, "journal tail moves on pruning");
	const auto page = journal.read(0, 5);
	Check(!page.empty()
		&& page[0].seq == 1
		&& page[0].gapTo == tail - 1,
		"journal reports pruned seqs as one gap");
	Check(page.size() > 1 && page[1].seq == tail,
		"journal continues after the gap");

	auto bytes = MCP::Host::Journal(
		dir.path() + "/bytes",
		Cipher('a'),
		{ .segmentEntries = 5, .maxBytes = 2000 });
	for (auto i = 1; i <= 40; ++i) {
		bytes.append(Event(i));
	}
	Check(bytes.bytes() <= 2000 + 5 * 200, "journal prunes past maxBytes");
	Check(bytes.tailSeq() > 1, "journal byte pruning moves the tail");

	const auto agePath = dir.path() + "/age";
	auto age = MCP::Host::Journal(
		agePath,
		Cipher('a'),
		{ .segmentEntries = 2, .maxAgeSeconds = 100 },
		[&] { return now; });
	for (auto i = 1; i <= 4; ++i) {
		age.append(Event(i));
	}
	auto error = std::error_code();
	std::filesystem::last_write_time(
		QFile::encodeName(agePath + "/0000000000000001.seg").toStdString(),
		std::filesystem::file_time_type::clock::now() - std::chrono::seconds(1000),
		error);
	Check(!error, "journal age mtime is set");
	now += 10;
	age.append(Event(5));
	Check(age.tailSeq() == 3, "journal prunes segments past maxAgeSeconds");
}

void TestJournalWrongKey() {
	auto dir = QTemporaryDir();
	const auto path = dir.path() + "/j";
	{
		auto journal = MCP::Host::Journal(path, Cipher('a'));
		for (auto i = 1; i <= 3; ++i) {
			journal.append(Event(i));
		}
	}
	auto journal = MCP::Host::Journal(path, Cipher('b'));
	const auto page = journal.read(0, 10);
	Check(page.size() == 1 && page[0].seq == 1 && page[0].gapTo == 3,
		"journal reports undecryptable records as a gap");
	Check(journal.append(Event(4)) == 4, "journal keeps its seq under a new key");
}

void TestJournalTagging() {
	const auto tagged = MCP::Host::TaggedEvent(Event(1), "@me", "42");
	Check(tagged["account"].toString() == "@me", "event carries account");
	Check(tagged["account_id"].toString() == "42", "event carries account_id");
	Check(MCP::Host::JournaledKind("removed")
		&& MCP::Host::JournaledKind("joinRequests")
		&& !MCP::Host::JournaledKind("unreadChanged")
		&& !MCP::Host::JournaledKind("accountAdded"),
		"only message kinds are journaled");
}


void TestEntitiesRoundTrip() {
	const auto text = QString::fromUtf8("\xF0\x9F\x98\x80 bold link");
	const auto entities = MTPVector<MTPMessageEntity>(MTP_vector<MTPMessageEntity>({
		MTP_messageEntityBold(MTP_int(3), MTP_int(4)),
		MTP_messageEntityTextUrl(
			MTP_int(8),
			MTP_int(4),
			MTP_string("https://t.me")),
		MTP_messageEntityCustomEmoji(
			MTP_int(0),
			MTP_int(2),
			MTP_long(5000000000000000001LL)),
		MTP_messageEntityFormattedDate(
			MTP_flags(MTPDmessageEntityFormattedDate::Flag::f_short_date),
			MTP_int(8),
			MTP_int(4),
			MTP_int(1796878608)),
	}));
	const auto decoded = MCP::HostTl::Decode(
		Typed(entities),
		u"Vector<MessageEntity>"_q);
	Check(decoded.error.isEmpty(), "entities decode");
	const auto list = decoded.value.toArray();
	Check(list.size() == 4, "every entity decodes");
	const auto bold = list.at(0).toObject();
	Check(bold["_"].toString() == u"messageEntityBold"_q
		&& bold["offset"].toInt() == 3
		&& bold["length"].toInt() == 4
		&& text.mid(3, 4) == u"bold"_q,
		"offsets count UTF-16 units past an emoji");
	Check(list.at(2).toObject()["document_id"].toString()
		== u"5000000000000000001"_q,
		"custom emoji id reads as a decimal string");
	Check(list.at(3).toObject()["short_date"].toBool(),
		"formatted date flags decode");

	const auto function = MCP::HostTl::FindFunction(u"messages.sendMessage"_q);
	auto params = Json(R"({"peer": {"_": "inputPeerSelf"}, "random_id": "1"})");
	params["message"] = text;
	params["entities"] = list;
	const auto call = MCP::HostTl::EncodeCall(*function, params);
	using Flag = MTPmessages_SendMessage::Flag;
	Check(call.error.isEmpty() && call.data == Typed(MTPmessages_SendMessage(
		MTP_flags(Flag::f_entities),
		MTP_inputPeerSelf(),
		MTPInputReplyTo(),
		MTP_string(text),
		MTP_long(1),
		MTPReplyMarkup(),
		entities,
		MTPint(),
		MTPint(),
		MTPInputPeer(),
		MTPInputQuickReplyShortcut(),
		MTPlong(),
		MTPlong(),
		MTPSuggestedPost(),
		MTPInputRichMessage())),
		"decoded entities encode back to the same bytes");
}

void TestRichMessage() {
	const auto rich = MTP_inputRichMessage(
		MTP_flags(0),
		MTP_vector<MTPPageBlock>(1, MTP_pageBlockParagraph(
			MTP_textBold(MTP_textPlain(MTP_string("Hello"))))),
		MTPVector<MTPInputPhoto>(),
		MTPVector<MTPInputDocument>(),
		MTPVector<MTPInputUser>());
	const auto decoded = MCP::HostTl::Decode(
		Typed(MTPInputRichMessage(rich)),
		u"InputRichMessage"_q);
	Check(decoded.error.isEmpty(), "rich message decodes");
	const auto object = decoded.value.toObject();
	const auto block = object["blocks"].toArray().at(0).toObject();
	Check(object["_"].toString() == u"inputRichMessage"_q
		&& block["_"].toString() == u"pageBlockParagraph"_q
		&& block["text"].toObject()["text"].toObject()["text"].toString()
			== u"Hello"_q,
		"rich message blocks decode as nested TL JSON");
}


void TestUploadedInputFile() {
	const auto bare = MTP_inputFile(
		MTP_long(77),
		MTP_int(1),
		MTP_string("a.png"),
		MTP_string("0123456789abcdef0123456789abcdef"));
	Check(!MCP::HostTl::Decode(Typed(bare), u"InputFile"_q).error.isEmpty(),
		"a bare InputFile has no constructor id and does not decode");
	const auto small = MTPInputFile(bare);
	const auto big = MTPInputFile(MTP_inputFileBig(
		MTP_long(78),
		MTP_int(30),
		MTP_string("b.mp4")));
	const auto smallJson = MCP::HostTl::Decode(Typed(small), u"InputFile"_q);
	const auto bigJson = MCP::HostTl::Decode(Typed(big), u"InputFile"_q);
	Check(smallJson.error.isEmpty()
		&& smallJson.value.toObject()["_"].toString() == u"inputFile"_q
		&& smallJson.value.toObject()["id"].toString() == u"77"_q
		&& smallJson.value.toObject()["md5_checksum"].toString().size() == 32,
		"an uploaded small file decodes as inputFile");
	Check(bigJson.error.isEmpty()
		&& bigJson.value.toObject()["_"].toString() == u"inputFileBig"_q
		&& bigJson.value.toObject()["parts"].toInt() == 30,
		"an uploaded big file decodes as inputFileBig");

	const auto function = MCP::HostTl::FindFunction(u"messages.uploadMedia"_q);
	for (const auto &[file, json] : {
			std::pair{ small, smallJson.value },
			std::pair{ big, bigJson.value } }) {
		auto params = Json(R"({"peer": {"_": "inputPeerSelf"}})");
		params["media"] = QJsonObject{
			{ "_", "inputMediaUploadedPhoto" },
			{ "file", json },
		};
		const auto call = MCP::HostTl::EncodeCall(*function, params);
		Check(call.error.isEmpty() && call.data == Typed(MTPmessages_UploadMedia(
			MTP_flags(0),
			MTPstring(),
			MTP_inputPeerSelf(),
			MTP_inputMediaUploadedPhoto(
				MTP_flags(0),
				file,
				MTPVector<MTPInputDocument>(),
				MTPint(),
				MTPInputDocument()))),
			"an uploaded file's JSON feeds inputMediaUploadedPhoto unchanged");
	}
}


void TestNotifySettingsCall() {
	using Flag = MTPDinputPeerNotifySettings::Flag;
	const auto mute = MCP::Host::ReadNotifySettingsCall(Typed(
		MTPaccount_UpdateNotifySettings(
			MTP_inputNotifyPeer(MTP_inputPeerSelf()),
			MTP_inputPeerNotifySettings(
				MTP_flags(Flag::f_mute_until | Flag::f_silent),
				MTPBool(),
				MTP_boolTrue(),
				MTP_int(1796938000),
				MTPNotificationSound(),
				MTPBool(),
				MTPBool(),
				MTPNotificationSound()))));
	Check(mute.has_value(), "a mute call reads back");
	if (mute) {
		const auto &data = mute->settings.data();
		Check(mute->peer.type() == mtpc_inputNotifyPeer
			&& data.vmute_until()
			&& data.vmute_until()->v == 1796938000
			&& data.vsilent()
			&& data.vsilent()->type() == mtpc_boolTrue
			&& !data.vshow_previews()
			&& !data.vother_sound(),
			"a mute carries mute_until and silent, nothing else");
	}
	const auto unmute = MCP::Host::ReadNotifySettingsCall(Typed(
		MTPaccount_UpdateNotifySettings(
			MTP_inputNotifyUsers(),
			MTP_inputPeerNotifySettings(
				MTP_flags(Flag::f_mute_until),
				MTPBool(),
				MTPBool(),
				MTP_int(0),
				MTPNotificationSound(),
				MTPBool(),
				MTPBool(),
				MTPNotificationSound()))));
	Check(unmute
		&& unmute->peer.type() == mtpc_inputNotifyUsers
		&& unmute->settings.data().vmute_until()->v == 0,
		"a default-scope unmute reads back");
	Check(!MCP::Host::ReadNotifySettingsCall(Typed(
		MTPaccount_UpdateNotifySettings(
			MTP_inputNotifyPeer(MTP_inputPeerEmpty()),
			MTP_inputPeerNotifySettings(
				MTP_flags(0),
				MTPBool(),
				MTPBool(),
				MTPint(),
				MTPNotificationSound(),
				MTPBool(),
				MTPBool(),
				MTPNotificationSound())))),
		"an empty peer is never applied");
	Check(!MCP::Host::ReadNotifySettingsCall(QByteArray("xx")),
		"a foreign call is ignored");
}

void TestFeedSettingsSync() {
	const auto function = MCP::HostTl::FindFunction(
		u"feed.setForYouSettings"_q);
	Check(function != nullptr, "feed.setForYouSettings is in the table");
	if (!function) {
		return;
	}
	const auto call = MCP::HostTl::EncodeCall(*function, Json(R"({
		"translate_to_lang": "de", "do_not_translate_langs": ["en", "ru"]
	})"));
	using CallFlag = MTPfeed_SetForYouSettings::Flag;
	Check(call.error.isEmpty()
		&& call.resultType == u"FeedSettings"_q
		&& call.data == Typed(MTPfeed_SetForYouSettings(
			MTP_flags(CallFlag::f_translate_to_lang
				| CallFlag::f_do_not_translate_langs),
			MTP_string("de"),
			MTP_vector<MTPstring>({ MTP_string("en"), MTP_string("ru") }))),
		"setForYouSettings JSON encodes like the generated serializer");

	using Flag = MTPDfeedSettings::Flag;
	const auto reply = Typed(MTPFeedSettings(MTP_feedSettings(
		MTP_flags(Flag::f_open_added
			| Flag::f_for_you_translate_to_lang
			| Flag::f_for_you_do_not_translate_langs),
		MTP_vector<MTPint>({ MTP_int(3) }),
		MTP_string("de"),
		MTP_vector<MTPstring>({ MTP_string("en"), MTP_string("ru") }))));
	const auto applied = MCP::Host::ReadFeedSettingsResult(
		u"feed.setForYouSettings"_q,
		reply);
	Check(applied.has_value(), "the setForYouSettings result is applied");
	if (applied) {
		const auto &data = applied->data();
		Check(data.is_open_added()
			&& !data.is_expanded_view()
			&& data.vfilter_ids().v.size() == 1
			&& data.vfor_you_translate_to_lang()
			&& data.vfor_you_translate_to_lang()->v == QByteArray("de")
			&& data.vfor_you_do_not_translate_langs()
			&& data.vfor_you_do_not_translate_langs()->v.size() == 2,
			"the applied settings carry what Telegram answered");
	}
	const auto decoded = MCP::HostTl::Decode(reply, u"FeedSettings"_q);
	Check(decoded.error.isEmpty()
		&& decoded.value.toObject()["for_you_translate_to_lang"].toString()
			== u"de"_q,
		"TeleBox sees the same settings as JSON");
	for (const auto &method : {
			u"feed.getSettings"_q,
			u"feed.setSelectedTab"_q,
			u"feed.setExpandedView"_q }) {
		Check(MCP::Host::ReadFeedSettingsResult(method, reply).has_value(),
			"every FeedSettings method is applied");
	}
	Check(!MCP::Host::ReadFeedSettingsResult(u"feed.translatePosts"_q, reply),
		"another method's result is never applied");
	Check(!MCP::Host::ReadFeedSettingsResult(
			u"feed.getSettings"_q,
			reply.left(reply.size() - 4)),
		"a truncated result is never applied");
}

void TestAgentSettingsSync() {
	using Flag = MTPDagent_settings::Flag;
	const auto reply = Typed(MTPagent_Settings(MTP_agent_settings(
		MTP_flags(Flag::f_active_provider
			| Flag::f_model
			| Flag::f_model_name
			| Flag::f_effort
			| Flag::f_effort_supported),
		MTP_vector<MTPagent_ProviderKey>({ MTP_agent_providerKey(
			MTP_string("anthropic"),
			MTP_string("abcd"),
			MTP_int(1798650000)) }),
		MTP_string("anthropic"),
		MTP_string("claude-opus-5-5"),
		MTP_string("Claude Opus 5.5"),
		MTP_string("high"))));
	for (const auto &method : {
			u"agent.getSettings"_q,
			u"agent.setModel"_q,
			u"agent.setEffort"_q,
			u"agent.connect"_q,
			u"agent.disconnect"_q,
			u"agent.setActiveProvider"_q }) {
		Check(MCP::Host::ReadAgentSettingsResult(method, reply).has_value(),
			"every agent.Settings method is applied");
	}
	const auto read = MCP::Host::ReadAgentSettingsResult(
		u"agent.setModel"_q,
		reply);
	if (read) {
		const auto update = MTP_updateAgentSettings(*read);
		const auto &data = update.c_updateAgentSettings().vsettings().data();
		Check(data.is_effort_supported()
			&& data.vkeys().v.size() == 1
			&& data.vactive_provider()->v == QByteArray("anthropic")
			&& data.vmodel()->v == QByteArray("claude-opus-5-5")
			&& data.veffort()->v == QByteArray("high"),
			"the agent settings handed to apply carry the reply");
	}
	Check(!MCP::Host::ReadAgentSettingsResult(u"agent.getProviders"_q, reply),
		"agent.getProviders is never applied as settings");
	Check(!MCP::Host::ReadAgentSettingsResult(
			u"agent.getSettings"_q,
			reply.left(reply.size() - 4)),
		"a truncated agent.Settings is never applied");
}

void TestTranscriptionEvent() {
	using Flag = MTPDupdateTranscribedAudio::Flag;
	const auto pending = MTP_updateTranscribedAudio(
		MTP_flags(Flag::f_pending),
		MTP_peerUser(MTP_long(42)),
		MTP_int(7),
		MTP_long(1234567890123LL),
		MTP_string("hel"),
		MTPVector<MTPTranscriptionTimestamp>());
	const auto first = MCP::Host::TranscriptionEvent(
		u"42"_q,
		pending.c_updateTranscribedAudio());
	Check(first["kind"].toString() == u"transcription"_q
		&& first["peer"].toString() == u"42"_q
		&& first["msg_id"].toInt() == 7
		&& first["transcription_id"].toString() == u"1234567890123"_q
		&& first["pending"].toBool()
		&& first["text"].toString() == u"hel"_q
		&& !first.contains(u"timestamps"_q),
		"a pending transcription event carries the partial text");
	const auto final = MTP_updateTranscribedAudio(
		MTP_flags(Flag::f_timestamps),
		MTP_peerUser(MTP_long(42)),
		MTP_int(7),
		MTP_long(1234567890123LL),
		MTP_string("hello world"),
		MTP_vector<MTPTranscriptionTimestamp>({
			MTP_transcriptionTimestamp(MTP_int(0), MTP_int(0)),
			MTP_transcriptionTimestamp(MTP_int(6), MTP_int(480)) }));
	const auto second = MCP::Host::TranscriptionEvent(
		u"42"_q,
		final.c_updateTranscribedAudio());
	const auto stamps = second["timestamps"].toArray();
	Check(!second["pending"].toBool()
		&& second["text"].toString() == u"hello world"_q
		&& second["transcription_id"] == first["transcription_id"]
		&& stamps.size() == 2
		&& stamps.at(1).toObject()["offset"].toInt() == 6
		&& stamps.at(1).toObject()["time_ms"].toInt() == 480,
		"the final transcription event carries the text and timestamps");
	const auto file = MTP_updateTranscribedAudioFile(
		MTP_flags(0),
		MTP_long(5),
		MTP_string("file text"),
		MTPVector<MTPTranscriptionTimestamp>());
	const auto third = MCP::Host::TranscriptionEvent(
		file.c_updateTranscribedAudioFile());
	Check(third["kind"].toString() == u"transcription"_q
		&& third["peer"].isNull()
		&& third["msg_id"].isNull()
		&& third["transcription_id"].toString() == u"5"_q
		&& third["text"].toString() == u"file text"_q,
		"a file transcription event has no peer or message");
}

void TestDeleteUpTo() {
	Check(Data::DeletedUpTo(10, 0, 10, 0)
		&& Data::DeletedUpTo(3, 0, 10, 0)
		&& !Data::DeletedUpTo(11, 0, 10, 0),
		"updateDeleteMessagesUpTo removes ids up to max_id");
	Check(Data::DeletedUpTo(5, 100, 10, 100)
		&& !Data::DeletedUpTo(5, 200, 10, 100)
		&& !Data::DeletedUpTo(5, 0, 10, 100),
		"with top_msg_id only that topic's messages are removed");
}

void TestAffectedCalls() {
	using MCP::Host::AffectedCall;
	using MCP::Host::ClassifyAffectedCall;
	for (const auto &method : {
			u"channels.deleteMessages"_q,
			u"messages.deleteMessages"_q,
			u"messages.deleteHistory"_q,
			u"messages.deleteTopicHistory"_q,
			u"messages.deleteSavedHistory"_q,
			u"channels.deleteParticipantHistory"_q }) {
		Check(ClassifyAffectedCall(method) == AffectedCall::Deletion,
			"every pts-box delete is applied locally");
	}
	for (const auto &method : {
			u"messages.readHistory"_q,
			u"messages.readMessageContents"_q,
			u"messages.readMentions"_q,
			u"messages.readReactions"_q,
			u"messages.readPollVotes"_q,
			u"messages.unpinAllMessages"_q }) {
		Check(ClassifyAffectedCall(method) == AffectedCall::Read,
			"every pts-box read applies its pts");
	}
	Check(ClassifyAffectedCall(u"messages.deletePhoneCallHistory"_q)
			== AffectedCall::None
		&& ClassifyAffectedCall(u"channels.readHistory"_q)
			== AffectedCall::None
		&& ClassifyAffectedCall(u"messages.sendMessage"_q)
			== AffectedCall::None,
		"other methods are left alone");
}

} // namespace

int main() {
	TestGetHistory();
	TestSendMessage();
	TestDecode();
	TestJournalAppendAndReopen();
	TestJournalReplayAfterSeq();
	TestJournalGaps();
	TestJournalWrongKey();
	TestJournalTagging();
	TestEntitiesRoundTrip();
	TestRichMessage();
	TestUploadedInputFile();
	TestNotifySettingsCall();
	TestFeedSettingsSync();
	TestAgentSettingsSync();
	TestTranscriptionEvent();
	TestDeleteUpTo();
	TestAffectedCalls();
	std::printf("host tl: %d checks, %d failed\n", Checks, Failures);
	return Failures ? 1 : 0;
}
