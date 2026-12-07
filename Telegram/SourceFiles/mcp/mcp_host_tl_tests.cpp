// This file is part of Telegram Desktop MCP integration.
//
// For license and copyright information please follow this link:
// https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL

#include "mcp/mcp_host_tl.h"

#include "scheme.h"
#include "mtproto/details/mtproto_dump_to_text.h"

#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>

#include <cstdio>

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

} // namespace

int main() {
	TestGetHistory();
	TestSendMessage();
	TestDecode();
	std::printf("host tl: %d checks, %d failed\n", Checks, Failures);
	return Failures ? 1 : 0;
}
