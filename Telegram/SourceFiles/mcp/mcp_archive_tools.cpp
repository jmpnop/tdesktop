// This file is part of Telegram Desktop MCP integration.
// Extracted from mcp_server_complete.cpp for modular organization.
//
// For license and copyright information please follow this link:
// https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL

#include "mcp_server_includes.h"

namespace MCP {
// ===== ARCHIVE TOOL IMPLEMENTATIONS =====

QJsonObject Server::toolArchiveChat(const QJsonObject &args) {
	if (!_archiver) {
		return toolError("Archiver not available");
	}
	const auto chatId = args["chat_id"].toVariant().toLongLong();
	const auto limit = clampLimit(args.value("limit").toInt(1000), 1000);

	// Report which precondition failed. This used to answer "Failed to
	// archive chat" for every cause -- an unknown chat, an archiver that was
	// never started, and a genuine write error were indistinguishable, so
	// the one actionable case (start the archiver) looked like a bug.
	if (!resolvePeer(chatId)) {
		return toolError(QString("Chat %1 is not loaded in this client")
			.arg(chatId));
	}
	if (!_archiver->isRunning()) {
		return toolError("Archiver is not running; start it before archiving");
	}
	const auto archived = _archiver->archiveChat(chatId, limit);
	if (archived < 0) {
		switch (archived) {
		case ChatArchiver::NotRunning:
			return toolError("Archiver is not running; start it first");
		case ChatArchiver::InvalidPeerId:
			return toolError(QString("chat_id %1 names no user, chat or "
				"channel").arg(chatId));
		case ChatArchiver::PeerNotLoaded:
			return toolError(QString("Chat %1 is not loaded in this client; "
				"open it once so its history is available").arg(chatId));
		}
		return toolError("Archiver could not carry out the request");
	}

	// Zero archived is a success, not a failure: the chat had nothing new.
	// Reporting the count lets the caller tell the two apart, which a bare
	// boolean never could.
	QJsonObject result;
	result["success"] = true;
	result["chat_id"] = chatId;
	result["requested_limit"] = limit;
	result["archived_count"] = archived;
	return result;
}

// The git-style version chain of a single message. Every edit appended a
// version and a deletion preserved the last content, so this returns the trail
// the message itself no longer shows -- created, each edit, and the deletion.
QJsonObject Server::toolGetMessageHistory(const QJsonObject &args) {
	if (!_archiver) {
		return toolError("Archiver not available");
	}
	const auto chatId = args["chat_id"].toVariant().toLongLong();
	const auto messageId = args["message_id"].toVariant().toLongLong();
	if (chatId == 0 || messageId == 0) {
		return toolError("chat_id and message_id are required and non-zero");
	}
	if (!_archiver->isRunning()) {
		return toolError("Archiver is not running; start it to record and "
			"read message history");
	}
	const auto versions = _archiver->messageHistory(chatId, messageId);
	QJsonObject result;
	result["success"] = true;
	result["chat_id"] = chatId;
	result["message_id"] = messageId;
	result["count"] = versions.size();
	result["versions"] = versions;
	return result;
}

// Aggregate retention counters for the whole version store.
QJsonObject Server::toolGetRetentionStats(const QJsonObject &args) {
	Q_UNUSED(args);
	if (!_archiver) {
		return toolError("Archiver not available");
	}
	if (!_archiver->isRunning()) {
		return toolError("Archiver is not running");
	}
	QJsonObject result = _archiver->retentionStats();
	result["success"] = true;
	return result;
}

// The messages that have a version chain, latest state first — a browsable
// index into get_message_history.
QJsonObject Server::toolListMessageHistory(const QJsonObject &args) {
	if (!_archiver) {
		return toolError("Archiver not available");
	}
	if (!_archiver->isRunning()) {
		return toolError("Archiver is not running");
	}
	const auto limit = clampLimit(args.value("limit").toInt(50));
	QJsonObject result;
	result["success"] = true;
	result["messages"] = _archiver->listTrackedMessages(limit);
	return result;
}

QJsonObject Server::toolListArchivedChats(const QJsonObject &args) {
	Q_UNUSED(args);

	if (!_archiver) {
		QJsonObject error;
		error["error"] = "Archiver not available";
		return error;
	}

	QJsonArray chats = _archiver->listArchivedChats();

	QJsonObject result;
	result["chats"] = chats;
	result["count"] = chats.size();

	return result;
}

QJsonObject Server::toolGetArchiveStats(const QJsonObject &args) {
	Q_UNUSED(args);

	if (!_archiver) {
		QJsonObject error;
		error["error"] = "Archiver not available";
		return error;
	}

	auto stats = _archiver->getStats();

	QJsonObject result;
	result["total_messages"] = stats.totalMessages;
	result["total_chats"] = stats.totalChats;
	result["total_users"] = stats.totalUsers;
	result["ephemeral_captured"] = stats.ephemeralCaptured;
	result["media_downloaded"] = stats.mediaDownloaded;
	result["database_size_bytes"] = stats.databaseSize;
	result["last_archived"] = stats.lastArchived.toString(Qt::ISODate);
	result["success"] = true;

	return result;
}

QJsonObject Server::toolGetEphemeralMessages(const QJsonObject &args) {
	if (!_archiver) {
		QJsonObject error;
		error["error"] = "Archiver not available";
		return error;
	}

	qint64 chatId = args.value("chat_id").toVariant().toLongLong();
	QString type = args.value("type").toString();  // "self_destruct", "view_once", "vanishing", or empty for all
	int limit = clampLimit(args.value("limit").toInt(50));

	// Query ephemeral messages from database
	QSqlQuery query(_archiver->database());

	QString sql;
	if (chatId > 0 && !type.isEmpty()) {
		sql = QString("SELECT message_id, chat_id, from_user_id, text, date, ephemeral_type, ttl "
			"FROM messages WHERE chat_id = ? AND ephemeral_type = ? "
			"ORDER BY date DESC LIMIT ?");
		query.prepare(sql);
		query.addBindValue(chatId);
		query.addBindValue(type);
		query.addBindValue(limit);
	} else if (chatId > 0) {
		sql = QString("SELECT message_id, chat_id, from_user_id, text, date, ephemeral_type, ttl "
			"FROM messages WHERE chat_id = ? AND ephemeral_type IS NOT NULL "
			"ORDER BY date DESC LIMIT ?");
		query.prepare(sql);
		query.addBindValue(chatId);
		query.addBindValue(limit);
	} else if (!type.isEmpty()) {
		sql = QString("SELECT message_id, chat_id, from_user_id, text, date, ephemeral_type, ttl "
			"FROM messages WHERE ephemeral_type = ? "
			"ORDER BY date DESC LIMIT ?");
		query.prepare(sql);
		query.addBindValue(type);
		query.addBindValue(limit);
	} else {
		sql = QString("SELECT message_id, chat_id, from_user_id, text, date, ephemeral_type, ttl "
			"FROM messages WHERE ephemeral_type IS NOT NULL "
			"ORDER BY date DESC LIMIT ?");
		query.prepare(sql);
		query.addBindValue(limit);
	}

	QJsonArray messages;
	if (query.exec()) {
		while (query.next()) {
			QJsonObject msg;
			msg["message_id"] = query.value(0).toLongLong();
			msg["chat_id"] = query.value(1).toLongLong();
			msg["from_user_id"] = query.value(2).toLongLong();
			msg["text"] = query.value(3).toString();
			msg["date"] = query.value(4).toLongLong();
			msg["ephemeral_type"] = query.value(5).toString();
			msg["ttl_seconds"] = query.value(6).toInt();
			messages.append(msg);
		}
	}

	QJsonObject result;
	result["messages"] = messages;
	result["count"] = messages.size();
	result["success"] = true;

	if (!type.isEmpty()) {
		result["type"] = type;
	}
	if (chatId > 0) {
		result["chat_id"] = chatId;
	}

	return result;
}

QJsonObject Server::toolSearchArchive(const QJsonObject &args) {
	if (!_archiver) {
		QJsonObject error;
		error["error"] = "Archiver not available";
		return error;
	}

	QString query = args["query"].toString();
	qint64 chatId = args.value("chat_id").toVariant().toLongLong();
	int limit = clampLimit(args.value("limit").toInt(50));

	QJsonArray results = _archiver->searchMessages(chatId, query, limit);

	QJsonObject result;
	result["results"] = results;
	result["count"] = results.size();
	result["query"] = query;

	return result;
}

QJsonObject Server::toolPurgeArchive(const QJsonObject &args) {
	if (!_archiver) {
		QJsonObject error;
		error["error"] = "Archiver not available";
		return error;
	}

	const int daysToKeep = args["days_to_keep"].toInt();
	if (daysToKeep <= 0) {
		return toolError("days_to_keep must be a positive integer");
	}

	qint64 cutoffTimestamp = QDateTime::currentSecsSinceEpoch() - (daysToKeep * 86400);
	int deleted = _archiver->purgeOldMessages(cutoffTimestamp);

	QJsonObject result;
	result["success"] = true;
	result["deleted_count"] = deleted;
	result["days_kept"] = daysToKeep;

	return result;
}

} // namespace MCP
