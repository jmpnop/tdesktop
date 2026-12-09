// This file is part of Telegram Desktop MCP Server.
// Licensed under GPLv3 with OpenSSL exception.

#include "mcp/deleted_account_archiver.h"
#include "data/data_session.h"
#include "data/data_peer.h"
#include "data/data_peer_id.h"
#include "data/data_document.h"
#include "data/data_photo.h"
#include "data/data_user.h"
#include "data/data_chat.h"
#include "data/data_channel.h"
#include "data/data_folder.h"
#include "dialogs/dialogs_main_list.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/view/history_view_element.h"
#include "main/main_session.h"
#include "apiwrap.h"
#include "api/api_common.h"
#include "api/api_sending.h"

#include <QtCore/QFile>
#include <QtCore/QJsonDocument>
#include <QtCore/QStandardPaths>
#include <QtCore/QRegularExpression>

namespace MCP {

DeletedAccountArchiver::DeletedAccountArchiver(QObject *parent)
	: QObject(parent)
	, _rng(QRandomGenerator::securelySeeded()) {

	_batchTimer = new QTimer(this);
	_batchTimer->setSingleShot(true);
	connect(_batchTimer, &QTimer::timeout, this, &DeletedAccountArchiver::processNextBatch);

	_activeHoursTimer = new QTimer(this);
	_activeHoursTimer->setInterval(60000); // Check every minute
	connect(_activeHoursTimer, &QTimer::timeout, this, &DeletedAccountArchiver::checkActiveHours);

	_hourlyResetTimer = new QTimer(this);
	_hourlyResetTimer->setInterval(3600000); // 1 hour
	connect(_hourlyResetTimer, &QTimer::timeout, this, &DeletedAccountArchiver::resetHourlyCounter);

	_dailyResetTimer = new QTimer(this);
	_dailyResetTimer->setInterval(86400000); // 24 hours
	connect(_dailyResetTimer, &QTimer::timeout, this, &DeletedAccountArchiver::resetDailyCounter);

	loadState();
}

DeletedAccountArchiver::~DeletedAccountArchiver() {
	saveState();
}

bool DeletedAccountArchiver::startChatForward(
		qint64 chatId,
		const DeletedArchiveConfig &config) {

	if (_status.state == DeletedArchiveStatus::State::Running) {
		Q_EMIT error("Archive already in progress. Use queue or cancel first.");
		return false;
	}

	if (!_session) {
		Q_EMIT error("Session not available");
		return false;
	}

	_config = config;
	const auto savedForwardTarget = _status.forwardTargetGroupId;
	const auto savedTotalDeleted = _status.totalDeletedChats;
	const auto savedProcessedDeleted = _status.processedDeletedChats;
	const auto savedDeletedChatName = _status.currentDeletedChatName;
	_status = DeletedArchiveStatus{};
	_status.chatId = chatId;
	_status.state = DeletedArchiveStatus::State::Running;
	_status.startTime = QDateTime::currentDateTime();
	_status.forwardTargetGroupId = savedForwardTarget;
	_status.totalDeletedChats = savedTotalDeleted;
	_status.processedDeletedChats = savedProcessedDeleted;
	_status.currentDeletedChatName = savedDeletedChatName;

	// Get chat info
	PeerId peerId(chatId);
	auto peer = _session->peer(peerId);
	if (peer) {
		_status.chatTitle = peer->name();
	}

	Q_EMIT operationLog(QString("Starting archive of \"%1\"").arg(_status.chatTitle));

	// Get estimated total (from history if available)
	auto history = _session->history(peerId);
	if (history) {
		// Count messages in local blocks as estimate
		int count = 0;
		for (const auto &block : history->blocks) {
			if (block) {
				count += block->messages.size();
			}
		}
		_status.totalMessages = count > 0 ? count : 1000; // Default estimate
	}

	_currentOffsetId = 0;
	_consecutiveBatches = 0;
	_retryCount = 0;

	// Start timers
	_hourlyResetTimer->start();
	_dailyResetTimer->start();

	if (_config.respectActiveHours) {
		_activeHoursTimer->start();
		if (!isWithinActiveHours()) {
			_status.state = DeletedArchiveStatus::State::WaitingForActiveHours;
			Q_EMIT stateChanged(_status.state);
			return true;
		}
	}

	// Schedule first batch with initial random delay
	int initialDelay = _rng.bounded(_config.minDelayMs, _config.maxDelayMs);
	_batchTimer->start(initialDelay);
	_status.nextActionTime = QDateTime::currentDateTime().addMSecs(initialDelay);

	Q_EMIT stateChanged(_status.state);
	saveState();

	return true;
}

void DeletedAccountArchiver::pause() {
	if (_status.state != DeletedArchiveStatus::State::Running) {
		return;
	}

	_batchTimer->stop();
	_status.state = DeletedArchiveStatus::State::Paused;
	Q_EMIT stateChanged(_status.state);
	saveState();
}

void DeletedAccountArchiver::resume() {
	if (_status.state != DeletedArchiveStatus::State::Paused &&
		_status.state != DeletedArchiveStatus::State::WaitingForActiveHours) {
		return;
	}

	if (_config.respectActiveHours && !isWithinActiveHours()) {
		_status.state = DeletedArchiveStatus::State::WaitingForActiveHours;
		Q_EMIT stateChanged(_status.state);
		return;
	}

	_status.state = DeletedArchiveStatus::State::Running;
	scheduleNextBatch();
	Q_EMIT stateChanged(_status.state);
	saveState();
}

void DeletedAccountArchiver::cancel() {
	_batchTimer->stop();
	_activeHoursTimer->stop();
	_hourlyResetTimer->stop();
	_dailyResetTimer->stop();

	_status.state = DeletedArchiveStatus::State::Idle;
	Q_EMIT stateChanged(_status.state);

	// Clear saved state
	QFile::remove(stateFilePath());
}

void DeletedAccountArchiver::processNextBatch() {
	if (_status.state != DeletedArchiveStatus::State::Running) {
		return;
	}

	// Check limits
	if (_status.messagesArchivedThisHour >= _config.maxMessagesPerHour) {
		// Wait until next hour
		int waitMs = 3600000 - (QTime::currentTime().msecsSinceStartOfDay() % 3600000);
		_batchTimer->start(waitMs);
		_status.nextActionTime = QDateTime::currentDateTime().addMSecs(waitMs);
		return;
	}

	if (_status.messagesArchivedToday >= _config.maxMessagesPerDay) {
		// Wait until next day
		_status.state = DeletedArchiveStatus::State::Paused;
		Q_EMIT stateChanged(_status.state);
		Q_EMIT error("Daily limit reached. Will resume tomorrow.");
		return;
	}

	// Check active hours
	if (_config.respectActiveHours && !isWithinActiveHours()) {
		_status.state = DeletedArchiveStatus::State::WaitingForActiveHours;
		Q_EMIT stateChanged(_status.state);
		return;
	}

	// Calculate batch size with randomization
	int batchSize = calculateBatchSize();

	fetchBatchFromServer(batchSize, _currentOffsetId);
}

void DeletedAccountArchiver::scheduleNextBatch() {
	int delay = calculateNextDelay();
	_status.currentDelayMs = delay;
	_status.nextActionTime = QDateTime::currentDateTime().addMSecs(delay);
	_batchTimer->start(delay);
}

int DeletedAccountArchiver::calculateNextDelay() {
	int baseDelay = _rng.bounded(_config.minDelayMs, _config.maxDelayMs);

	// Weekend/weekday activity profiles — people browse more casually
	// on weekends, with longer gaps between actions.
	const auto dayOfWeek = QDate::currentDate().dayOfWeek();
	const bool isWeekend = (dayOfWeek == 6 || dayOfWeek == 7);
	if (isWeekend) {
		// 30-50% longer delays on weekends
		baseDelay = baseDelay * (130 + _rng.bounded(0, 21)) / 100;
	}

	// Time-of-day shaping — slower during late night / early morning
	const auto hour = QTime::currentTime().hour();
	if (hour >= 0 && hour < 7) {
		// Very slow at night (2-3x delay) — most people are sleeping
		baseDelay = baseDelay * (200 + _rng.bounded(0, 101)) / 100;
	} else if (hour >= 23) {
		// Winding down, 50% slower
		baseDelay = baseDelay * 150 / 100;
	}

	// Add burst pause
	if (_consecutiveBatches >= _config.batchesBeforePause) {
		_consecutiveBatches = 0;
		baseDelay = _config.burstPauseMs + _rng.bounded(0, 10000);
	}

	// Occasional long pause (natural behavior)
	if (_status.batchesCompleted > 0 &&
		_status.batchesCompleted % _config.batchesBeforeLongPause == 0) {
		baseDelay = _config.longPauseMs + _rng.bounded(0, 60000);
	}

	// Adaptive backoff: if we're approaching hourly limit, slow down
	// proactively instead of slamming into the limit and stopping.
	if (_config.maxMessagesPerHour > 0) {
		const auto usedRatio = double(_status.messagesArchivedThisHour)
			/ double(_config.maxMessagesPerHour);
		if (usedRatio > 0.8) {
			// Over 80% of hourly budget — double delays
			baseDelay *= 2;
		} else if (usedRatio > 0.6) {
			// Over 60% — 50% slower
			baseDelay = baseDelay * 3 / 2;
		}
	}

	// Add some jitter (±20%)
	int jitter = baseDelay / 5;
	baseDelay += _rng.bounded(-jitter, jitter);

	return qMax(1000, baseDelay); // Minimum 1 second
}

int DeletedAccountArchiver::calculateBatchSize() {
	int size = _rng.bounded(_config.minBatchSize, _config.maxBatchSize + 1);

	// Vary batch size to seem more natural
	if (_rng.bounded(100) < 20) {
		// 20% chance of smaller batch
		size = _config.minBatchSize + _rng.bounded(0, 5);
	} else if (_rng.bounded(100) < 10) {
		// 10% chance of larger batch
		size = _config.maxBatchSize;
	}

	return size;
}

bool DeletedAccountArchiver::isWithinActiveHours() const {
	int currentHour = QTime::currentTime().hour();
	return currentHour >= _config.activeHourStart &&
		   currentHour < _config.activeHourEnd;
}

int DeletedAccountArchiver::calculateReadingTime(int messageLength) {
	if (messageLength == 0) return 0;

	// Average reading speed: ~200 words per minute
	// Average word length: ~5 characters
	// So ~1000 characters per minute = ~16 chars per second
	int readTimeMs = (messageLength / 16) * 1000;

	// Cap at 5 seconds, minimum 100ms
	return qBound(100, readTimeMs, 5000);
}

void DeletedAccountArchiver::handleFloodWait(int seconds) {
	_status.state = DeletedArchiveStatus::State::RateLimited;
	_status.floodWaitSeconds = seconds;
	Q_EMIT stateChanged(_status.state);
	Q_EMIT rateLimited(seconds);

	if (_config.stopOnFloodWait) {
		pause();
	} else {
		// Wait and retry
		_batchTimer->start(seconds * 1000 + 5000); // Add 5 sec buffer
		_status.nextActionTime = QDateTime::currentDateTime().addSecs(seconds + 5);
	}

	saveState();
}

void DeletedAccountArchiver::checkActiveHours() {
	if (_status.state == DeletedArchiveStatus::State::WaitingForActiveHours) {
		if (isWithinActiveHours()) {
			resume();
		}
	} else if (_status.state == DeletedArchiveStatus::State::Running) {
		if (!isWithinActiveHours()) {
			_status.state = DeletedArchiveStatus::State::WaitingForActiveHours;
			_batchTimer->stop();
			Q_EMIT stateChanged(_status.state);
		}
	}
}

void DeletedAccountArchiver::resetHourlyCounter() {
	_status.messagesArchivedThisHour = 0;
}

void DeletedAccountArchiver::resetDailyCounter() {
	_status.messagesArchivedToday = 0;

	// Resume if paused due to daily limit
	if (_status.state == DeletedArchiveStatus::State::Paused) {
		resume();
	}
}

void DeletedAccountArchiver::completeArchive() {
	_batchTimer->stop();
	_status.state = DeletedArchiveStatus::State::Completed;

	Q_EMIT operationLog(QString("Archive complete: %1 messages from \"%2\"")
		.arg(_status.archivedMessages)
		.arg(_status.chatTitle));
	Q_EMIT stateChanged(_status.state);
	Q_EMIT archiveCompleted(_status.chatId, _status.archivedMessages);

	if (!_deletedChats.isEmpty()) {
		Q_EMIT operationLog(QString("All %1 deleted account chats archived successfully")
			.arg(_deletedChats.size()));
		Q_EMIT archiveCompleted(0, _status.archivedMessages);
		return;
	}
	_status.state = DeletedArchiveStatus::State::Idle;
	Q_EMIT stateChanged(_status.state);
}

QJsonObject DeletedAccountArchiver::statusJson() const {
	QJsonObject obj;

	QString stateStr;
	switch (_status.state) {
	case DeletedArchiveStatus::State::Idle: stateStr = "idle"; break;
	case DeletedArchiveStatus::State::Running: stateStr = "running"; break;
	case DeletedArchiveStatus::State::Paused: stateStr = "paused"; break;
	case DeletedArchiveStatus::State::WaitingForActiveHours:
		stateStr = "waiting_for_active_hours"; break;
	case DeletedArchiveStatus::State::RateLimited: stateStr = "rate_limited"; break;
	case DeletedArchiveStatus::State::Completed: stateStr = "completed"; break;
	case DeletedArchiveStatus::State::Failed: stateStr = "failed"; break;
	}

	obj["state"] = stateStr;
	obj["chat_id"] = _status.chatId;
	obj["chat_title"] = _status.chatTitle;
	obj["total_messages"] = _status.totalMessages;
	obj["archived_messages"] = _status.archivedMessages;
	obj["failed_messages"] = _status.failedMessages;
	obj["batches_completed"] = _status.batchesCompleted;
	obj["messages_today"] = _status.messagesArchivedToday;
	obj["messages_this_hour"] = _status.messagesArchivedThisHour;

	if (_status.startTime.isValid()) {
		obj["start_time"] = _status.startTime.toString(Qt::ISODate);
	}
	if (_status.lastActivityTime.isValid()) {
		obj["last_activity"] = _status.lastActivityTime.toString(Qt::ISODate);
	}
	if (_status.nextActionTime.isValid()) {
		obj["next_action"] = _status.nextActionTime.toString(Qt::ISODate);
		obj["next_action_in_seconds"] =
			QDateTime::currentDateTime().secsTo(_status.nextActionTime);
	}

	obj["current_delay_ms"] = _status.currentDelayMs;
	obj["flood_wait_seconds"] = _status.floodWaitSeconds;

	if (!_status.lastError.isEmpty()) {
		obj["last_error"] = _status.lastError;
	}

	obj["forward_target_group_id"] = _status.forwardTargetGroupId;
	obj["total_deleted_chats"] = _status.totalDeletedChats;
	obj["processed_deleted_chats"] = _status.processedDeletedChats;
	if (!_status.currentDeletedChatName.isEmpty()) {
		obj["current_deleted_chat"] = _status.currentDeletedChatName;
	}
	if (!_detectedPeerName.isEmpty()) {
		obj["detected_peer_name"] = _detectedPeerName;
	}

	return obj;
}

QJsonObject DeletedAccountArchiver::configJson() const {
	QJsonObject obj;
	obj["min_delay_ms"] = _config.minDelayMs;
	obj["max_delay_ms"] = _config.maxDelayMs;
	obj["burst_pause_ms"] = _config.burstPauseMs;
	obj["long_pause_ms"] = _config.longPauseMs;
	obj["min_batch_size"] = _config.minBatchSize;
	obj["max_batch_size"] = _config.maxBatchSize;
	obj["batches_before_pause"] = _config.batchesBeforePause;
	obj["batches_before_long_pause"] = _config.batchesBeforeLongPause;
	obj["randomize_order"] = _config.randomizeOrder;
	obj["simulate_reading"] = _config.simulateReading;
	obj["respect_active_hours"] = _config.respectActiveHours;
	obj["active_hour_start"] = _config.activeHourStart;
	obj["active_hour_end"] = _config.activeHourEnd;
	obj["max_messages_per_day"] = _config.maxMessagesPerDay;
	obj["max_messages_per_hour"] = _config.maxMessagesPerHour;
	obj["stop_on_flood_wait"] = _config.stopOnFloodWait;
	obj["max_retries"] = _config.maxRetries;
	obj["forward_target_group_id"] = _config.forwardTargetGroupId;
	obj["add_date_headers"] = _config.addDateHeaders;
	obj["date_header_format"] = _config.dateHeaderFormat;
	obj["add_chat_separators"] = _config.addChatSeparators;
	obj["group_title"] = _config.groupTitle;

	return obj;
}

bool DeletedAccountArchiver::loadConfigFromJson(const QJsonObject &json) {
	if (json.contains("min_delay_ms"))
		_config.minDelayMs = json["min_delay_ms"].toInt();
	if (json.contains("max_delay_ms"))
		_config.maxDelayMs = json["max_delay_ms"].toInt();
	if (json.contains("burst_pause_ms"))
		_config.burstPauseMs = json["burst_pause_ms"].toInt();
	if (json.contains("long_pause_ms"))
		_config.longPauseMs = json["long_pause_ms"].toInt();
	if (json.contains("min_batch_size"))
		_config.minBatchSize = json["min_batch_size"].toInt();
	if (json.contains("max_batch_size"))
		_config.maxBatchSize = json["max_batch_size"].toInt();
	if (json.contains("batches_before_pause"))
		_config.batchesBeforePause = json["batches_before_pause"].toInt();
	if (json.contains("batches_before_long_pause"))
		_config.batchesBeforeLongPause = json["batches_before_long_pause"].toInt();
	if (json.contains("randomize_order"))
		_config.randomizeOrder = json["randomize_order"].toBool();
	if (json.contains("simulate_reading"))
		_config.simulateReading = json["simulate_reading"].toBool();
	if (json.contains("respect_active_hours"))
		_config.respectActiveHours = json["respect_active_hours"].toBool();
	if (json.contains("active_hour_start"))
		_config.activeHourStart = json["active_hour_start"].toInt();
	if (json.contains("active_hour_end"))
		_config.activeHourEnd = json["active_hour_end"].toInt();
	if (json.contains("max_messages_per_day"))
		_config.maxMessagesPerDay = json["max_messages_per_day"].toInt();
	if (json.contains("max_messages_per_hour"))
		_config.maxMessagesPerHour = json["max_messages_per_hour"].toInt();
	if (json.contains("stop_on_flood_wait"))
		_config.stopOnFloodWait = json["stop_on_flood_wait"].toBool();
	if (json.contains("max_retries"))
		_config.maxRetries = json["max_retries"].toInt();
	if (json.contains("forward_target_group_id"))
		_config.forwardTargetGroupId = json["forward_target_group_id"].toVariant().toLongLong();
	if (json.contains("add_date_headers"))
		_config.addDateHeaders = json["add_date_headers"].toBool();
	if (json.contains("date_header_format"))
		_config.dateHeaderFormat = json["date_header_format"].toString();
	if (json.contains("add_chat_separators"))
		_config.addChatSeparators = json["add_chat_separators"].toBool();
	if (json.contains("group_title"))
		_config.groupTitle = json["group_title"].toString();

	return true;
}

QString DeletedAccountArchiver::stateFilePath() const {
	QString dataDir = QStandardPaths::writableLocation(
		QStandardPaths::AppDataLocation);
	return dataDir + "/mcp_deleted_archive_state.json";
}

void DeletedAccountArchiver::saveState() {
	QJsonObject state;
	state["status"] = statusJson();
	state["config"] = configJson();
	state["current_offset_id"] = _currentOffsetId;
	state["consecutive_batches"] = _consecutiveBatches;

	QFile file(stateFilePath());
	if (file.open(QIODevice::WriteOnly)) {
		file.write(QJsonDocument(state).toJson());
	}
}

void DeletedAccountArchiver::loadState() {
	QFile file(stateFilePath());
	if (!file.open(QIODevice::ReadOnly)) {
		return;
	}

	QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
	if (!doc.isObject()) {
		return;
	}

	QJsonObject state = doc.object();

	if (state.contains("config")) {
		loadConfigFromJson(state["config"].toObject());
	}

	if (state.contains("current_offset_id")) {
		_currentOffsetId = state["current_offset_id"].toVariant().toLongLong();
	}
	if (state.contains("consecutive_batches")) {
		_consecutiveBatches = state["consecutive_batches"].toInt();
	}

	// Restore status
	if (state.contains("status")) {
		QJsonObject statusObj = state["status"].toObject();
		_status.chatId = statusObj["chat_id"].toVariant().toLongLong();
		_status.chatTitle = statusObj["chat_title"].toString();
		_status.totalMessages = statusObj["total_messages"].toInt();
		_status.archivedMessages = statusObj["archived_messages"].toInt();
		_status.batchesCompleted = statusObj["batches_completed"].toInt();

		QString stateStr = statusObj["state"].toString();
		if (stateStr == "running" || stateStr == "paused") {
			// Resume as paused
			_status.state = DeletedArchiveStatus::State::Paused;
		}
	}
}

void DeletedAccountArchiver::fetchBatchFromServer(int limit, qint64 offsetId) {
	if (!_mainSession || !_session) {
		_status.lastError = "Session not available for server fetch";
		Q_EMIT error(_status.lastError);
		scheduleNextBatch();
		return;
	}

	PeerId peerId(_status.chatId);

	// Use direct MTP API (messages.getHistory) to bypass
	// requestHistory's optimization that only populates history->blocks
	// for UI-visible chats. For non-UI chats (deleted accounts etc),
	// requestHistory loads to data layer but blocks stay empty.
	auto peer = _session->peer(peerId);
	if (!peer) {
		_status.lastError = "Peer not available";
		Q_EMIT error(_status.lastError);
		scheduleNextBatch();
		return;
	}

	const auto offsetIdInt = int(std::clamp(
		offsetId,
		qint64(0),
		qint64(0x3FFFFFFF)));

	Q_EMIT operationLog(QString("Fetching %1 messages from server (offset: %2)...")
		.arg(limit)
		.arg(offsetIdInt));

	_mainSession->api().request(MTPmessages_GetHistory(
		peer->input(),
		MTP_int(offsetIdInt),  // offset_id
		MTP_int(0),            // offset_date
		MTP_int(0),            // add_offset
		MTP_int(limit),        // limit
		MTP_int(0),            // max_id
		MTP_int(0),            // min_id
		MTP_long(0)            // hash
	)).done([this, limit](const MTPmessages_Messages &result) {
		const QVector<MTPMessage> *messagesList = nullptr;
		bool hasMore = false;

		result.match([&](const MTPDmessages_messages &data) {
			_mainSession->data().processUsers(data.vusers());
			_mainSession->data().processChats(data.vchats());
			messagesList = &data.vmessages().v;
			hasMore = false;
		}, [&](const MTPDmessages_messagesSlice &data) {
			_mainSession->data().processUsers(data.vusers());
			_mainSession->data().processChats(data.vchats());
			messagesList = &data.vmessages().v;
			hasMore = (data.vmessages().v.size() >= limit);
		}, [&](const MTPDmessages_channelMessages &data) {
			_mainSession->data().processUsers(data.vusers());
			_mainSession->data().processChats(data.vchats());
			messagesList = &data.vmessages().v;
			hasMore = (data.vmessages().v.size() >= limit);
		}, [&](const MTPDmessages_messagesNotModified &) {
			hasMore = false;
		});

		if (!messagesList || messagesList->isEmpty()) {
			Q_EMIT operationLog("No more messages from server");
			if (!_forwardItems.isEmpty()) {
				// All messages collected — sort oldest-first and forward
				std::sort(_forwardItems.begin(), _forwardItems.end(),
					[](HistoryItem *a, HistoryItem *b) {
						return a->date() < b->date();
					});
				_forwardIndex = 0;
				_detectedPeerName = detectPeerNameFromMessages(_status.chatId);
				Q_EMIT operationLog(QString("All %1 messages collected, forwarding in chronological order")
					.arg(_forwardItems.size()));
				forwardNextItem();
			} else {
				completeArchive();
			}
			return;
		}

		// Process MTP messages into HistoryItem objects via addNewMessage.
		// Accumulate across batches — don't forward yet.
		int archived = 0;
		qint64 oldestMsgId = INT64_MAX;

		for (const auto &message : *messagesList) {
			qint64 msgId = 0;
			bool isService = false;
			bool isEmpty = false;

			message.match([&](const MTPDmessage &data) {
				msgId = data.vid().v;
			}, [&](const MTPDmessageService &data) {
				msgId = data.vid().v;
				isService = true;
			}, [&](const MTPDmessageEmpty &data) {
				msgId = data.vid().v;
				isEmpty = true;
			});

			if (msgId < oldestMsgId) {
				oldestMsgId = msgId;
			}

			if (isService || isEmpty) {
				continue;
			}

			auto *item = _mainSession->data().addNewMessage(
				message,
				MessageFlags(),
				NewMessageType::Existing);

			if (item) {
				_forwardItems.append(item);
				archived++;
				_status.archivedMessages++;
				_status.messagesArchivedThisHour++;
				_status.messagesArchivedToday++;
				_status.totalBytesProcessed += item->originalText().text.toUtf8().size();
				if (item->media()) {
					if (const auto doc = item->media()->document()) {
						_status.totalMediaBytes += doc->size;
					} else if (item->media()->photo()) {
						_status.totalMediaBytes += 512 * 1024;
					}
				}
			}
		}

		_currentOffsetId = oldestMsgId;

		Q_EMIT operationLog(QString("Batch: %1 fetched (%2 total collected), hasMore=%3")
			.arg(archived)
			.arg(_forwardItems.size())
			.arg(hasMore));

		if (archived > 0) {
			_retryCount = 0;
			_consecutiveBatches++;
			_status.batchesCompleted++;
			_status.lastActivityTime = QDateTime::currentDateTime();
		}

		if (hasMore) {
			// More messages on server — fetch next batch
			scheduleNextBatch();
		} else {
			// All done — sort oldest-first and start forwarding
			std::sort(_forwardItems.begin(), _forwardItems.end(),
				[](HistoryItem *a, HistoryItem *b) {
					return a->date() < b->date();
				});
			_forwardIndex = 0;

			// Detect real name of deleted account peer
			_detectedPeerName = detectPeerNameFromMessages(_status.chatId);

			Q_EMIT operationLog(QString("All %1 messages collected, forwarding in chronological order")
				.arg(_forwardItems.size()));
			forwardNextItem();
		}
	}).fail([this](const MTP::Error &error) {
		if (error.type().startsWith("FLOOD_WAIT_")) {
			int waitSecs = error.type().mid(11).toInt();
			if (waitSecs < 1) waitSecs = 5;
			Q_EMIT operationLog(QString("FLOOD_WAIT: retrying in %1s").arg(waitSecs));
			handleFloodWait(waitSecs);
		} else {
			_status.lastError = "Fetch failed: " + error.type();
			Q_EMIT this->error(_status.lastError);
			_retryCount++;
			if (_retryCount >= _config.maxRetries) {
				completeArchive();
			} else {
				scheduleNextBatch();
			}
		}
	}).send();
}

QVector<DeletedAccountArchiver::DeletedAccountChat> DeletedAccountArchiver::scanDeletedAccounts() {
	QVector<DeletedAccountChat> result;
	if (!_session) return result;

	auto scanList = [&](not_null<Dialogs::MainList*> list) {
		for (const auto &row : *list->indexed()) {
			if (!row || !row->thread()) continue;
			auto peer = row->thread()->peer();
			if (!peer || !peer->isUser()) continue;
			if (!peer->asUser()->isInaccessible()) continue;

			DeletedAccountChat chat;
			chat.peerId = peer->id.value;
			chat.name = peer->name();

			if (auto history = _session->historyLoaded(peer->id)) {
				TimeId first = INT32_MAX, last = 0;
				for (const auto &block : history->blocks) {
					if (!block) continue;
					for (const auto &elem : block->messages) {
						auto item = elem->data();
						if (!item) continue;
						chat.messageCount++;
						if (item->date() < first) first = item->date();
						if (item->date() > last) last = item->date();
					}
				}
				chat.firstMessageDate = (first == INT32_MAX) ? 0 : first;
				chat.lastMessageDate = last;
			}

			result.append(chat);
		}
	};

	scanList(_session->chatsList());
	if (auto folder = _session->folderLoaded(1)) {
		scanList(folder->chatsList());
	}

	return result;
}

QString DeletedAccountArchiver::extractDeletedAccountName(qint64 peerId) {
	if (!_session) return QString();

	PeerId pid(peerId);
	auto peer = _session->peerLoaded(pid);
	if (!peer || !peer->isUser()) return QString();

	auto user = peer->asUser();

	// Try 1: Check if user has first/last name cached from before deletion
	QString first = user->firstName;
	QString last = user->lastName;
	if (!first.isEmpty() && first != "Deleted Account") {
		return last.isEmpty() ? first : (first + " " + last);
	}

	// Try 2: Check if user is a saved contact (contact name persists)
	if (user->isContact()) {
		QString name = user->name();
		if (!name.isEmpty() && name != "Deleted Account") {
			return name;
		}
	}

	// Try 3: Scan messages for a non-"Deleted Account" sender name
	if (auto history = _session->historyLoaded(pid)) {
		for (const auto &block : history->blocks) {
			if (!block) continue;
			for (const auto &elem : block->messages) {
				auto item = elem->data();
				if (!item) continue;
				if (const auto from = item->from()) {
					if (from->id == pid) {
						QString name = from->name();
						if (!name.isEmpty() && name != "Deleted Account") {
							return name;
						}
					}
				}
			}
		}
	}

	return QString();
}

QString DeletedAccountArchiver::transliterateToCyrillic(const QString &latin) {
	// Common Latin→Cyrillic transliteration (reverse of GOST/passport style)
	static const QVector<QPair<QString, QString>> rules = {
		{"shch", "щ"}, {"sch", "щ"},
		{"zh", "ж"}, {"ch", "ч"}, {"sh", "ш"},
		{"ts", "ц"}, {"ya", "я"}, {"yu", "ю"},
		{"ye", "е"}, {"yo", "ё"}, {"ya", "я"},
		{"iy", "ий"}, {"ey", "ей"}, {"oy", "ой"},
		{"kh", "х"}, {"ph", "ф"},
		{"th", "т"}, {"ie", "ие"},
		{"a", "а"}, {"b", "б"}, {"v", "в"}, {"g", "г"},
		{"d", "д"}, {"e", "е"}, {"z", "з"}, {"i", "и"},
		{"y", "й"}, {"k", "к"}, {"l", "л"}, {"m", "м"},
		{"n", "н"}, {"o", "о"}, {"p", "п"}, {"r", "р"},
		{"s", "с"}, {"t", "т"}, {"u", "у"}, {"f", "ф"},
		{"h", "х"}, {"c", "к"}, {"w", "в"}, {"x", "кс"},
		{"j", "дж"},
	};

	QString result;
	QString lower = latin.toLower();
	int i = 0;
	while (i < lower.length()) {
		bool matched = false;
		// Try longest rules first (4, 3, 2, then 1 char)
		for (int len = qMin(4, lower.length() - i); len >= 1; --len) {
			QString sub = lower.mid(i, len);
			for (const auto &rule : rules) {
				if (rule.first == sub) {
					// Capitalize first character if original was uppercase
					if (i == 0 && latin[0].isUpper()) {
						QString cyr = rule.second;
						cyr[0] = cyr[0].toUpper();
						result += cyr;
					} else {
						result += rule.second;
					}
					i += len;
					matched = true;
					break;
				}
			}
			if (matched) break;
		}
		if (!matched) {
			result += lower[i];
			i++;
		}
	}
	return result;
}

QString DeletedAccountArchiver::detectPeerNameFromMessages(qint64 peerId) {
	if (_forwardItems.isEmpty() || !_mainSession) return QString();

	QHash<QString, int> firstNameCandidates;
	QString emailUsername;

	// Common Russian words that look like names but aren't
	static const QSet<QString> skipWords = {
		"Привет", "Здравствуйте", "Здравствуй", "Добрый",
		"Доброе", "Спасибо", "Пожалуйста", "Хорошо", "Ладно",
		"Понял", "Ясно", "Слушай", "Смотри", "Скажи", "Напиши",
		"Подожди", "Давай", "Короче", "Кстати", "Погоди",
		"Hello", "Thanks", "Please", "Sorry", "Hey",
	};

	static const QRegularExpression nameCommaRx(
		"^([\\p{Lu}][\\p{Ll}]{2,})\\s*[,!]");
	static const QRegularExpression greetNameRx(
		"(?:Привет|Здравствуй|Здравствуйте|Добрый день|Доброе утро|Добрый вечер|Hi|Hello)[,!]?\\s+([\\p{Lu}][\\p{Ll}]{2,})");
	static const QRegularExpression introRx(
		"(?:[Мм]еня зовут|[Яя]\\s*[-–—]\\s*)([\\p{Lu}][\\p{Ll}]{2,})");
	static const QRegularExpression emailRx(
		"([a-zA-Z][a-zA-Z0-9._%+-]*)@[a-zA-Z0-9.-]+\\.[a-zA-Z]{2,}");
	static const QRegularExpression fullNameRx(
		"^([\\p{Lu}][\\p{Ll}]{2,})\\s+([\\p{Lu}][\\p{Ll}]{2,})[,!\\s]");

	for (auto *item : _forwardItems) {
		const QString text = item->originalText().text.trimmed();
		if (text.isEmpty()) continue;

		// Use out() flag — reliable for private chat messages
		const bool isOutgoing = item->out();

		if (isOutgoing) {
			// Strategy 1: "Name, ..." — user addresses the other person
			auto m = nameCommaRx.match(text);
			if (m.hasMatch() && !skipWords.contains(m.captured(1))) {
				firstNameCandidates[m.captured(1)] += 2;
			}

			// Strategy 2: "Привет, Name" — greeting with name
			m = greetNameRx.match(text);
			if (m.hasMatch() && !skipWords.contains(m.captured(1))) {
				firstNameCandidates[m.captured(1)] += 3;
			}

			// Strategy 3: "FirstName LastName, ..." — full name address
			m = fullNameRx.match(text);
			if (m.hasMatch() && !skipWords.contains(m.captured(1))) {
				firstNameCandidates[m.captured(1) + " " + m.captured(2)] += 4;
			}
		} else {
			// Strategy 4: Email address from the deleted account
			auto m = emailRx.match(text);
			if (m.hasMatch() && emailUsername.isEmpty()) {
				emailUsername = m.captured(1);
				// Strip digits and dots from the end
				emailUsername.remove(QRegularExpression("[0-9._-]+$"));
				if (emailUsername.length() < 3) {
					emailUsername.clear();
				}
			}

			// Strategy 5: Self-introduction "Меня зовут Name"
			m = introRx.match(text);
			if (m.hasMatch() && !skipWords.contains(m.captured(1))) {
				firstNameCandidates[m.captured(1)] += 5;
			}
		}
	}

	// Find best candidate
	QString bestName;
	int bestScore = 0;
	for (auto it = firstNameCandidates.begin(); it != firstNameCandidates.end(); ++it) {
		if (it.value() > bestScore) {
			bestScore = it.value();
			bestName = it.key();
		}
	}

	// Try to build full name: detected first name + email-derived surname
	if (!bestName.isEmpty() && !bestName.contains(' ') && !emailUsername.isEmpty()) {
		// Email username might be a surname — transliterate to Cyrillic
		QString surname = transliterateToCyrillic(emailUsername);
		if (!surname.isEmpty()) {
			surname[0] = surname[0].toUpper();
			bestName = bestName + " " + surname;
		}
	}

	// Fallback: if no name from conversation but we have email, use email-derived name
	if (bestName.isEmpty() && !emailUsername.isEmpty()) {
		bestName = transliterateToCyrillic(emailUsername);
		if (!bestName.isEmpty()) {
			bestName[0] = bestName[0].toUpper();
		}
	}

	if (!bestName.isEmpty()) {
		Q_EMIT operationLog(QString("Detected peer name: %1").arg(bestName));
	}

	return bestName;
}

void DeletedAccountArchiver::createArchiveGroup(const QString &title, Fn<void(qint64)> done) {
	if (!_mainSession) {
		Q_EMIT error("Main session not available for group creation");
		return;
	}

	Q_EMIT operationLog(QString("Creating archive group: %1").arg(title));

	_mainSession->api().request(MTPchannels_CreateChannel(
		MTP_flags(MTPchannels_CreateChannel::Flag::f_megagroup),
		MTP_string(title),
		MTP_string("Archive of deleted account conversations"),
		MTPInputGeoPoint(), // geo_point
		MTPstring(), // address
		MTP_int(0) // ttl_period
	)).done([this, done](const MTPUpdates &result) {
		_mainSession->api().applyUpdates(result);

		// Extract channel from updates (same pattern as add_contact_box.cpp)
		ChannelData *channel = nullptr;
		const QVector<MTPChat> *chats = nullptr;
		result.match([&](const MTPDupdates &data) {
			chats = &data.vchats().v;
		}, [&](const MTPDupdatesCombined &data) {
			chats = &data.vchats().v;
		}, [](const auto &) {});

		if (chats && !chats->isEmpty() && chats->front().type() == mtpc_channel) {
			channel = _mainSession->data().channel(
				chats->front().c_channel().vid());
		}

		if (channel) {
			qint64 peerId = channel->id.value;
			Q_EMIT operationLog(QString("Archive group created (peer ID: %1)").arg(peerId));
			if (done) done(peerId);
		} else {
			Q_EMIT error("Failed to extract group ID from creation response");
		}
	}).fail([this](const MTP::Error &error) {
		_status.lastError = "Group creation failed: " + error.type();
		_status.state = DeletedArchiveStatus::State::Failed;
		Q_EMIT stateChanged(_status.state);
		Q_EMIT this->error(_status.lastError);
	}).send();
}

bool DeletedAccountArchiver::startDeletedAccountArchive(const DeletedArchiveConfig &config) {
	if (_status.state == DeletedArchiveStatus::State::Running) {
		Q_EMIT error("Archive already in progress. Cancel first.");
		return false;
	}

	if (!_session || !_mainSession) {
		Q_EMIT error("Session not available");
		return false;
	}

	auto localConfig = config;

	_deletedChats = scanDeletedAccounts();

	// Filter to specific peer IDs if requested
	if (!localConfig.specificPeerIds.isEmpty()) {
		QSet<qint64> wanted(localConfig.specificPeerIds.begin(),
			localConfig.specificPeerIds.end());
		QVector<DeletedAccountChat> filtered;
		for (const auto &chat : _deletedChats) {
			if (wanted.contains(chat.peerId)) {
				filtered.append(chat);
			}
		}
		_deletedChats = filtered;
	}

	if (_deletedChats.isEmpty()) {
		Q_EMIT error("No matching deleted account chats found");
		return false;
	}

	_currentDeletedChatIndex = 0;
	_lastDateHeaderSent = QDate();
	_forwardItems.clear();
	_forwardIndex = 0;

	Q_EMIT operationLog(QString("Found %1 deleted account chats to archive")
		.arg(_deletedChats.size()));

	// Create archive group if no target specified
	if (localConfig.forwardTargetGroupId == 0) {
		Q_EMIT operationLog("Creating archive group...");
		// Default title: "Archive <name or peerId>"
		QString title = localConfig.groupTitle;
		if (title.isEmpty() && !_deletedChats.isEmpty()) {
			qint64 pid = _deletedChats.first().peerId;
			QString name = extractDeletedAccountName(pid);
			if (!name.isEmpty()) {
				title = QString("Archive %1 (%2)").arg(name).arg(pid);
			} else {
				title = QString("Archive %1").arg(pid);
			}
		} else if (title.isEmpty()) {
			title = "Archive";
		}
		createArchiveGroup(title,
			[this, localConfig](qint64 groupId) mutable {
				localConfig.forwardTargetGroupId = groupId;
				_config = localConfig;
				_status.forwardTargetGroupId = groupId;
				_status.totalDeletedChats = _deletedChats.size();
				_status.processedDeletedChats = 0;
				startNextDeletedChat();
			});
		return true;
	}

	// Target group already specified
	_config = localConfig;
	_status.forwardTargetGroupId = localConfig.forwardTargetGroupId;
	_status.totalDeletedChats = _deletedChats.size();
	_status.processedDeletedChats = 0;
	startNextDeletedChat();
	return true;
}

void DeletedAccountArchiver::startNextDeletedChat() {
	if (_currentDeletedChatIndex >= _deletedChats.size()) {
		// All chats processed
		_status.state = DeletedArchiveStatus::State::Completed;
		Q_EMIT operationLog(QString("All %1 deleted account chats archived")
			.arg(_deletedChats.size()));
		Q_EMIT stateChanged(_status.state);
		Q_EMIT archiveCompleted(0, _status.archivedMessages);
		return;
	}

	const auto &chat = _deletedChats[_currentDeletedChatIndex];
	_status.currentDeletedChatName = chat.name;
	_lastDateHeaderSent = QDate();

	Q_EMIT operationLog(QString("Starting chat %1/%2: %3 (ID: %4)")
		.arg(_currentDeletedChatIndex + 1)
		.arg(_deletedChats.size())
		.arg(chat.name)
		.arg(chat.peerId));

	// Send chat separator first
	if (_config.addChatSeparators) {
		sendChatSeparator(chat, [this, chat]() {
			// Then start forwarding this chat
			// Use the existing startChatForward which handles everything
			startChatForward(chat.peerId, _config);
		});
	} else {
		startChatForward(chat.peerId, _config);
	}
}

void DeletedAccountArchiver::sendTextToGroup(qint64 groupPeerId, const QString &text, Fn<void()> done) {
	if (!_mainSession) {
		if (done) done();
		return;
	}

	PeerId peerId(groupPeerId);
	auto history = _mainSession->data().history(peerId);
	if (!history) {
		Q_EMIT operationLog("Warning: target group history not available");
		if (done) done();
		return;
	}

	auto action = Api::SendAction(history);
	action.clearDraft = false;
	auto message = Api::MessageToSend(action);
	message.textWithTags.text = text;

	_mainSession->api().sendMessage(std::move(message));

	// Use human-like delay after sending
	int delay = calculateReadingTime(text.length());
	QTimer::singleShot(qMax(delay, 500), this, [done]() {
		if (done) done();
	});
}

void DeletedAccountArchiver::sendDateHeader(const QDate &date, Fn<void()> done) {
	if (_config.forwardTargetGroupId == 0) {
		if (done) done();
		return;
	}

	// Use YYYYMMDD format (no hyphens) for valid Telegram hashtag
	QString header = _config.dateHeaderFormat.arg(date.toString("yyyyMMdd"));
	_lastDateHeaderSent = date;

	Q_EMIT operationLog(QString("Sending date tag: %1").arg(header));
	sendTextToGroup(_config.forwardTargetGroupId, header, done);
}

void DeletedAccountArchiver::sendChatSeparator(const DeletedAccountChat &chat, Fn<void()> done) {
	if (_config.forwardTargetGroupId == 0) {
		if (done) done();
		return;
	}

	QString dateRange;
	if (chat.firstMessageDate > 0 && chat.lastMessageDate > 0) {
		QString first = QDateTime::fromSecsSinceEpoch(chat.firstMessageDate).date().toString("yyyy-MM-dd");
		QString last = QDateTime::fromSecsSinceEpoch(chat.lastMessageDate).date().toString("yyyy-MM-dd");
		dateRange = QString("%1 to %2").arg(first, last);
	}

	QString separator = QString::fromUtf8(
		"\xe2\x94\x81\xe2\x94\x81\xe2\x94\x81\xe2\x94\x81\xe2\x94\x81"
		"\xe2\x94\x81\xe2\x94\x81\xe2\x94\x81\xe2\x94\x81\xe2\x94\x81"
		"\xe2\x94\x81\xe2\x94\x81\xe2\x94\x81\xe2\x94\x81\xe2\x94\x81"
		"\xe2\x94\x81\xe2\x94\x81\xe2\x94\x81\xe2\x94\x81\xe2\x94\x81"
		"\xe2\x94\x81\xe2\x94\x81\xe2\x94\x81\xe2\x94\x81\xe2\x94\x81"
		"\xe2\x94\x81\xe2\x94\x81\xe2\x94\x81");

	QString text = separator + "\n"
		+ QString("Chat: %1 (ID: %2)").arg(chat.name).arg(chat.peerId);
	if (!dateRange.isEmpty()) {
		text += "\n" + QString("Messages: %1 | %2").arg(chat.messageCount).arg(dateRange);
	}
	text += "\n" + separator;

	Q_EMIT operationLog(QString("Sending chat separator for: %1").arg(chat.name));
	sendTextToGroup(_config.forwardTargetGroupId, text, done);
}

void DeletedAccountArchiver::forwardNextItem() {
	if (_forwardIndex >= _forwardItems.size()) {
		_forwardItems.clear();
		scheduleNextBatch();
		return;
	}

	doForwardItem();
}

void DeletedAccountArchiver::doForwardItem() {
	if (_forwardIndex >= _forwardItems.size()) {
		_forwardItems.clear();
		scheduleNextBatch();
		return;
	}

	auto item = _forwardItems[_forwardIndex];

	PeerId targetPeerId(_config.forwardTargetGroupId);
	auto targetHistory = _mainSession->data().history(targetPeerId);
	if (!targetHistory) {
		Q_EMIT operationLog("Target history not available");
		_forwardItems.clear();
		scheduleNextBatch();
		return;
	}

	// Build metadata footer: #Month_Day_Year | Sender | HH:MM
	QDateTime msgTime = QDateTime::fromSecsSinceEpoch(item->date());
	QString dateTag;
	if (_config.addDateHeaders) {
		// Build clickable hashtag: #January_5_2025
		QDate d = msgTime.date();
		QString month = d.toString("MMMM");
		dateTag = QString("#%1_%2_%3")
			.arg(month)
			.arg(d.day())
			.arg(d.year());
	}

	QString senderName;
	if (const auto from = item->from()) {
		senderName = from->name();
	}
	// Replace "Deleted Account" with detected real name for incoming messages
	if (!item->out()
		&& !_detectedPeerName.isEmpty()
		&& (senderName.isEmpty() || senderName == "Deleted Account")) {
		senderName = _detectedPeerName;
	}

	QString footer;
	if (!dateTag.isEmpty()) {
		footer = dateTag;
	}
	if (!senderName.isEmpty()) {
		footer += (footer.isEmpty() ? "" : " | ") + senderName;
	}
	footer += (footer.isEmpty() ? "" : " | ") + msgTime.toString("HH:mm");

	// Message text first, then blank line, then metadata footer
	QString originalText = item->originalText().text;
	QString fullText = originalText.isEmpty()
		? footer
		: (originalText + "\n\n" + footer);

	auto action = Api::SendAction(targetHistory);
	action.clearDraft = false;
	auto message = Api::MessageToSend(action);
	message.textWithTags.text = fullText;

	// Send with media if present, otherwise plain text
	bool sentMedia = false;
	if (item->media()) {
		if (const auto doc = item->media()->document()) {
			Api::SendExistingDocument(std::move(message), doc);
			sentMedia = true;
		} else if (const auto photo = item->media()->photo()) {
			Api::SendExistingPhoto(std::move(message), photo);
			sentMedia = true;
		}
	}

	if (!sentMedia) {
		_mainSession->api().sendMessage(std::move(message));
	}

	_forwardIndex++;
	Q_EMIT progressChanged(_status.archivedMessages, _status.totalMessages);

	// Human-like delay
	int delay = 300;
	if (_config.simulateReading) {
		delay = qMax(calculateReadingTime(originalText.length()), 300);
		delay = qMin(delay, 2000);
	}
	delay += _rng.bounded(0, delay / 3);

	QTimer::singleShot(delay, this, [this]() {
		forwardNextItem();
	});
}

} // namespace MCP
