// This file is part of Telegram Desktop MCP Server.
// Licensed under GPLv3 with OpenSSL exception.

#pragma once

#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtCore/QDateTime>
#include <QtCore/QTimer>
#include <QtCore/QRandomGenerator>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonArray>
#include <QtCore/QDate>
#include <QtSql/QSqlDatabase>

class HistoryItem;

namespace Main {
class Session;
} // namespace Main

namespace Data {
class Session;
} // namespace Data

namespace MCP {

// Configuration for forwarding deleted-account chats into an archive group
struct DeletedArchiveConfig {
	// Timing parameters (all in milliseconds)
	int minDelayMs = 3000;        // Min delay between batches (3 sec)
	int maxDelayMs = 15000;       // Max delay between batches (15 sec)
	int burstPauseMs = 60000;     // Pause after burst (1 min)
	int longPauseMs = 300000;     // Occasional long pause (5 min)

	// Batch parameters
	int minBatchSize = 10;        // Min messages per batch
	int maxBatchSize = 50;        // Max messages per batch
	int batchesBeforePause = 5;   // Batches before burst pause
	int batchesBeforeLongPause = 20; // Batches before long pause

	// Behavior patterns
	bool randomizeOrder = true;   // Don't always go oldest-to-newest
	bool simulateReading = true;  // Add "reading time" based on message length
	bool respectActiveHours = true; // Only run during typical usage hours
	int activeHourStart = 8;      // Start hour (24h format)
	int activeHourEnd = 23;       // End hour (24h format)

	// Safety limits
	int maxMessagesPerDay = 5000; // Daily limit to stay under radar
	int maxMessagesPerHour = 500; // Hourly limit
	bool stopOnFloodWait = true;  // Stop if rate limited
	int maxRetries = 3;           // Max retries on error

	// Forward mode (deleted account archiving)
	qint64 forwardTargetGroupId = 0;       // Target group peer ID for forwarding
	bool addDateHeaders = true;            // Embed date hashtag in every message
	QString dateHeaderFormat = "#d%1";     // %1 = YYYYMMDD; needs letter prefix for clickable hashtag
	bool addChatSeparators = true;         // Insert separator between different chats
	QString groupTitle; // Empty = auto "Archive <peerId>"
	QVector<qint64> specificPeerIds;                // If non-empty, only archive these peer IDs
};

// Status of a deleted-account archive job
struct DeletedArchiveStatus {
	enum class State {
		Idle,
		Running,
		Paused,
		WaitingForActiveHours,
		RateLimited,
		Completed,
		Failed
	};

	State state = State::Idle;
	qint64 chatId = 0;
	QString chatTitle;

	int totalMessages = 0;        // Estimated total
	int archivedMessages = 0;     // Successfully archived
	int failedMessages = 0;
	int batchesCompleted = 0;

	int messagesArchivedToday = 0;
	int messagesArchivedThisHour = 0;

	// Size tracking
	qint64 totalBytesProcessed = 0;  // Text content size
	qint64 totalMediaBytes = 0;       // Media files size

	QDateTime startTime;
	QDateTime lastActivityTime;
	QDateTime estimatedCompletion;
	QDateTime nextActionTime;

	int currentDelayMs = 0;
	int floodWaitSeconds = 0;

	QString lastError;

	// Deleted account archiving status
	int totalDeletedChats = 0;
	int processedDeletedChats = 0;
	QString currentDeletedChatName;
	qint64 forwardTargetGroupId = 0;
};

// Forwards the history of chats with deleted accounts into an archive group,
// paced in batches with natural delays.
class DeletedAccountArchiver : public QObject {
	Q_OBJECT

public:
	struct DeletedAccountChat {
		qint64 peerId = 0;
		QString name;
		int messageCount = 0;
		TimeId firstMessageDate = 0;
		TimeId lastMessageDate = 0;
	};

	explicit DeletedAccountArchiver(QObject *parent = nullptr);
	~DeletedAccountArchiver();

	void setDataSession(Data::Session *session) { _session = session; }
	void setMainSession(Main::Session *mainSession) { _mainSession = mainSession; }

	// Control methods
	void pause();
	void resume();
	void cancel();

	// Deleted account archiving
	QVector<DeletedAccountChat> scanDeletedAccounts();
	void createArchiveGroup(const QString &title, Fn<void(qint64 groupPeerId)> done);
	bool startDeletedAccountArchive(const DeletedArchiveConfig &config = DeletedArchiveConfig{});

	// Status
	DeletedArchiveStatus status() const { return _status; }
	QJsonObject statusJson() const;
	bool isRunning() const { return _status.state == DeletedArchiveStatus::State::Running; }

	// Configuration
	void setConfig(const DeletedArchiveConfig &config) { _config = config; }
	DeletedArchiveConfig config() const { return _config; }

Q_SIGNALS:
	void progressChanged(int archived, int total);
	void stateChanged(DeletedArchiveStatus::State state);
	void batchCompleted(int batchSize, int totalArchived);
	void archiveCompleted(qint64 chatId, int totalMessages);
	void error(const QString &message);
	void rateLimited(int waitSeconds);
	void operationLog(const QString &message); // Real-time operation log for UI
	void sizeUpdated(qint64 textBytes, qint64 mediaBytes); // Size tracking

private Q_SLOTS:
	void processNextBatch();
	void checkActiveHours();
	void resetHourlyCounter();
	void resetDailyCounter();

private:
	bool startChatForward(
		qint64 chatId,
		const DeletedArchiveConfig &config);
	QJsonObject configJson() const;
	bool loadConfigFromJson(const QJsonObject &json);

	// Timing helpers
	int calculateNextDelay();
	int calculateBatchSize();
	bool isWithinActiveHours() const;
	int calculateReadingTime(int messageLength);

	// Archive helpers
	void fetchBatchFromServer(int limit, qint64 offsetId);
	void handleFloodWait(int seconds);
	void scheduleNextBatch();
	void completeArchive();

	// Name extraction
	QString extractDeletedAccountName(qint64 peerId);
	QString detectPeerNameFromMessages(qint64 peerId);
	QString transliterateToCyrillic(const QString &latin);

	// Forward mode helpers
	void forwardNextItem();
	void doForwardItem();
	void sendTextToGroup(qint64 groupPeerId, const QString &text, Fn<void()> done);
	void sendDateHeader(const QDate &date, Fn<void()> done);
	void sendChatSeparator(const DeletedAccountChat &chat, Fn<void()> done);
	void startNextDeletedChat();

	// State persistence
	void saveState();
	void loadState();
	QString stateFilePath() const;

	Data::Session *_session = nullptr;
	Main::Session *_mainSession = nullptr;

	DeletedArchiveConfig _config;
	DeletedArchiveStatus _status;

	QTimer *_batchTimer = nullptr;
	QTimer *_activeHoursTimer = nullptr;
	QTimer *_hourlyResetTimer = nullptr;
	QTimer *_dailyResetTimer = nullptr;

	qint64 _currentOffsetId = 0;
	int _consecutiveBatches = 0;
	int _retryCount = 0;

	QRandomGenerator _rng;

	// Deleted account archiving state
	QVector<DeletedAccountChat> _deletedChats;
	int _currentDeletedChatIndex = 0;
	QDate _lastDateHeaderSent;
	QVector<HistoryItem*> _forwardItems; // Items collected for forwarding
	int _forwardIndex = 0;
	QString _detectedPeerName; // Name detected from message analysis
};

} // namespace MCP
