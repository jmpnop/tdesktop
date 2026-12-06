// MCP Server - Model Context Protocol implementation in C++
// Native MCP server embedded in Telegram Desktop
//
// This file is part of Telegram Desktop MCP integration,
// the official desktop application for the Telegram messaging service.
//
// For license and copyright information please follow this link:
// https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL

#pragma once

#include <QtCore/QObject>
#include <QtCore/QEventLoop>
#include <QtCore/QTimer>
#include <QtCore/QPointer>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonArray>
#include <QtCore/QTextStream>
#include <QtCore/QHash>
#include <QtCore/QMap>
#include <QtNetwork/QTcpServer>
#include <QtSql/QSqlDatabase>

#include <functional>
#include <memory>

#include "mcp/mcp_helpers.h"
#include "base/basic_types.h"
#include <rpl/lifetime.h>

namespace rpl {
class lifetime;
} // namespace rpl

namespace Main {
class Session;
} // namespace Main

class HistoryItem;
class History;
class PeerData;
enum class SendMediaType; // storage/localimageloader.h — used by sendPreparedFile

namespace MCP {

// Forward declarations
class ChatArchiver;
class EphemeralArchiver;
class Analytics;
class SemanticSearch;
class BatchOperations;
class MessageScheduler;
class AuditLogger;
class RBAC;
class VoiceTranscription;
class TextToSpeech;
class LocalLLM;
class VideoGenerator;
class BotManager;
class CacheManager;
class GradualArchiver;

// MCP Protocol types
enum class TransportType {
	Stdio,    // Standard input/output (default for Claude Desktop)
	HTTP,     // HTTP with SSE for notifications
	WebSocket, // WebSocket (future)
	IPC       // IPC only mode (no stdin polling) - for GUI mode
};

// MCP Tool definition
struct Tool {
	QString name;
	QString description;
	QJsonObject inputSchema;
};

// MCP Resource definition
struct Resource {
	QString uri;
	QString name;
	QString description;
	QString mimeType;
};

// MCP Prompt definition
struct Prompt {
	QString name;
	QString description;
	QJsonArray arguments;
};

class Server : public QObject {
	Q_OBJECT

	friend class Bridge;  // Allow Bridge to access private tool methods

public:
	explicit Server(QObject *parent = nullptr);
	~Server();

	// Start MCP server
	bool start(TransportType transport = TransportType::Stdio);

	// Stop MCP server
	void stop();

	// Set session for live data access (defers heavy init to next event loop)
	void setSession(Main::Session *session);

	// Clear session on logout — tears down all session-dependent components
	// and nulls the session pointer to prevent use-after-free.
	void clearSession();

	// Check if session is set
	bool hasSession() const { return _session != nullptr; }

	// Server info
	struct ServerInfo {
		QString name = "Tlgrm MCP";
		QString version = "1.0.0";
		QJsonObject capabilities;
	};

	ServerInfo serverInfo() const { return _serverInfo; }

	// Call a tool by name (for Bridge delegation)
	QJsonObject callTool(const QString &toolName, const QJsonObject &args);

private:
	// Heavy initialization called from event loop, not during session creation
	void initializeSessionComponents();

	// Auto-resume interrupted exports once the main window is ready.
	// Called from setSession(); waits for activeWindow() to become
	// non-null via a polling timer, then runs the resume logic once.
	void tryAutoResumeExport();

	// Initialize server capabilities
	void initializeCapabilities();

	// Register tools, resources, prompts
	void registerTools();
	void registerResources();
	void registerPrompts();

	// Handle incoming JSON-RPC requests
	QJsonObject handleRequest(const QJsonObject &request);

	// JSON-RPC method handlers
	QJsonObject handleInitialize(const QJsonObject &params);
	QJsonObject handleListTools(const QJsonObject &params);
	QJsonObject handleCallTool(const QJsonObject &params);
	QJsonObject handleListResources(const QJsonObject &params);
	QJsonObject handleReadResource(const QJsonObject &params);
	QJsonObject handleListPrompts(const QJsonObject &params);
	QJsonObject handleGetPrompt(const QJsonObject &params);

	// Core tool implementations (original 6)
	QJsonObject toolListChats(const QJsonObject &args);
	QJsonObject toolGetChatInfo(const QJsonObject &args);
	QJsonObject toolCreateChannel(const QJsonObject &args);
	QJsonObject toolDeleteChannel(const QJsonObject &args);
	QJsonObject toolSetChannelUsername(const QJsonObject &args);
	QJsonObject toolCheckChannelUsername(const QJsonObject &args);
	QJsonObject toolReadMessages(const QJsonObject &args);
	QJsonObject toolGetChatHistory(const QJsonObject &args);
	QJsonObject toolDownloadMedia(const QJsonObject &args);
	QJsonObject toolGetFullUser(const QJsonObject &args);
	QJsonObject toolResolvePhone(const QJsonObject &args);
	QJsonObject toolGetMessageViews(const QJsonObject &args);
	QJsonObject toolGetPeerStories(const QJsonObject &args);
	QJsonObject toolGetAllStories(const QJsonObject &args);
	QJsonObject toolSendMessage(const QJsonObject &args);
	QJsonObject toolSendDocument(const QJsonObject &args);
	QJsonObject toolSendVideo(const QJsonObject &args);
	QJsonObject toolSendLocation(const QJsonObject &args);
	QJsonObject toolSendVenue(const QJsonObject &args);
	QJsonObject toolSendContact(const QJsonObject &args);
	QJsonObject toolSendDice(const QJsonObject &args);
	QJsonObject toolSendPhoto(const QJsonObject &args);
	QJsonObject toolSendGif(const QJsonObject &args);
	QJsonObject toolSendAudio(const QJsonObject &args);
	QJsonObject toolSendPoll(const QJsonObject &args);
	QJsonObject toolVotePoll(const QJsonObject &args);
	QJsonObject toolGetPollResults(const QJsonObject &args);
	QJsonObject toolMuteChat(const QJsonObject &args);
	QJsonObject toolGetChatNotifySettings(const QJsonObject &args);
	QJsonObject toolSaveDraft(const QJsonObject &args);
	QJsonObject toolClearAllDrafts(const QJsonObject &args);
	QJsonObject toolGetContacts(const QJsonObject &args);
	QJsonObject toolAddContact(const QJsonObject &args);
	QJsonObject toolDeleteContact(const QJsonObject &args);
	QJsonObject toolImportContacts(const QJsonObject &args);
	QJsonObject toolGetDiscussionMessage(const QJsonObject &args);
	QJsonObject toolGetMessageReadParticipants(const QJsonObject &args);
	QJsonObject toolBanChatMember(const QJsonObject &args);
	QJsonObject toolUnbanChatMember(const QJsonObject &args);
	QJsonObject toolSendBotStart(const QJsonObject &args);
	QJsonObject toolGetBotCallbackAnswer(const QJsonObject &args);
	QJsonObject toolGetInlineBotResults(const QJsonObject &args);
	QJsonObject toolSendInlineBotResult(const QJsonObject &args);
	// Batch 2 gap-closing (layer 229): dialog + poll-voter + user-photo surface.
	QJsonObject toolGetPinnedDialogs(const QJsonObject &args);
	QJsonObject toolGetUserPhotos(const QJsonObject &args);
	QJsonObject toolGetPollVotes(const QJsonObject &args);
	QJsonObject toolMarkDialogUnread(const QJsonObject &args);
	QJsonObject toolToggleDialogPin(const QJsonObject &args);
	// Batch 3 gap-closing (layer 229): message-intel reads.
	QJsonObject toolGetMessageReactionsList(const QJsonObject &args);
	QJsonObject toolGetUnreadMentions(const QJsonObject &args);
	QJsonObject toolGetUnreadReactions(const QJsonObject &args);
	QJsonObject toolSendRichMessage(const QJsonObject &args);
	QJsonObject toolSearchMessages(const QJsonObject &args);
	QJsonObject toolGetUserInfo(const QJsonObject &args);

	// Archive tools (10 tools - includes ephemeral capture + export status)
	QJsonObject toolArchiveChat(const QJsonObject &args);
	QJsonObject toolGetMessageHistory(const QJsonObject &args);
	QJsonObject toolGetRetentionStats(const QJsonObject &args);
	QJsonObject toolListMessageHistory(const QJsonObject &args);
	QJsonObject toolExportChat(const QJsonObject &args);
	QJsonObject toolGetExportStatus(const QJsonObject &args);
	QJsonObject toolListArchivedChats(const QJsonObject &args);
	QJsonObject toolGetArchiveStats(const QJsonObject &args);
	QJsonObject toolConfigureEphemeralCapture(const QJsonObject &args);
	QJsonObject toolGetEphemeralStats(const QJsonObject &args);
	QJsonObject toolGetEphemeralMessages(const QJsonObject &args);
	QJsonObject toolGetWelcomeMessages(const QJsonObject &args);
	QJsonObject toolDeleteWelcomeMessage(const QJsonObject &args);
	QJsonObject toolDeleteAllWelcomeMessages(const QJsonObject &args);
	QJsonObject toolSetAdminRights(const QJsonObject &args);
	QJsonObject toolGetWebPage(const QJsonObject &args);
	QJsonObject toolGetChannelFull(const QJsonObject &args);
	QJsonObject toolSearchArchive(const QJsonObject &args);
	QJsonObject toolPurgeArchive(const QJsonObject &args);

	// Analytics tools (8 tools)
	QJsonObject toolGetMessageStats(const QJsonObject &args);
	QJsonObject toolGetUserActivity(const QJsonObject &args);
	QJsonObject toolGetChatActivity(const QJsonObject &args);
	QJsonObject toolGetTimeSeries(const QJsonObject &args);
	QJsonObject toolGetTopUsers(const QJsonObject &args);
	QJsonObject toolGetTopWords(const QJsonObject &args);
	QJsonObject toolExportAnalytics(const QJsonObject &args);
	QJsonObject toolGetTrends(const QJsonObject &args);

	// Semantic search tools (5 tools)
	QJsonObject toolSemanticSearch(const QJsonObject &args);
	QJsonObject toolIndexMessages(const QJsonObject &args);
	QJsonObject toolDetectTopics(const QJsonObject &args);
	QJsonObject toolClassifyIntent(const QJsonObject &args);
	QJsonObject toolExtractEntities(const QJsonObject &args);

	// Message operations (6 tools)
	QJsonObject toolEditMessage(const QJsonObject &args);
	QJsonObject toolEditMessageCaption(const QJsonObject &args);
	QJsonObject toolSaveFactCheck(const QJsonObject &args);
	QJsonObject toolDeleteMessage(const QJsonObject &args);
	QJsonObject toolForwardMessage(const QJsonObject &args);
	QJsonObject toolPinMessage(const QJsonObject &args);
	QJsonObject toolUnpinMessage(const QJsonObject &args);
	QJsonObject toolAddReaction(const QJsonObject &args);
	QJsonObject toolRenameChatTitle(const QJsonObject &args);

	// Batch operations (5 tools)
	QJsonObject toolBatchSend(const QJsonObject &args);
	QJsonObject toolBatchDelete(const QJsonObject &args);
	QJsonObject toolBatchForward(const QJsonObject &args);
	QJsonObject toolBatchPin(const QJsonObject &args);
	QJsonObject toolBatchReaction(const QJsonObject &args);

	// Scheduler tools (4 tools)
	QJsonObject toolScheduleMessage(const QJsonObject &args);
	QJsonObject toolCancelScheduled(const QJsonObject &args);
	QJsonObject toolListScheduled(const QJsonObject &args);
	QJsonObject toolUpdateScheduled(const QJsonObject &args);

	// System tools (4 tools)
	QJsonObject toolGetCacheStats(const QJsonObject &args);
	QJsonObject toolGetServerInfo(const QJsonObject &args);
	QJsonObject toolGetAuditLog(const QJsonObject &args);
	QJsonObject toolHealthCheck(const QJsonObject &args);

	// Voice tools (2 tools)
	QJsonObject toolTranscribeVoice(const QJsonObject &args);
	QJsonObject toolGetTranscription(const QJsonObject &args);

	// Community tools (8 tools)
	//
	// A community is a channel that groups other chats under one dialogs
	// row. Every one of these takes a chat_id naming the community itself.
	struct CommunityLookup {
		ChannelData *channel = nullptr;
		QJsonObject error;
	};
	// Resolves chat_id to a community, or fills in the error to return.
	// Returned by value so a caller cannot reach the channel without having
	// passed the error, which is how the three distinct failures -- unknown
	// peer, not a channel, not a community -- stay worded consistently.
	[[nodiscard]] CommunityLookup resolveCommunity(const QJsonObject &args);
	QJsonObject toolListCommunities(const QJsonObject &args);
	QJsonObject toolGetCommunity(const QJsonObject &args);
	QJsonObject toolCreateCommunity(const QJsonObject &args);
	QJsonObject toolAddChatToCommunity(const QJsonObject &args);
	QJsonObject toolRemoveChatFromCommunity(const QJsonObject &args);
	QJsonObject toolSetCommunityCollapsed(const QJsonObject &args);
	QJsonObject toolListCommunityJoinRequests(const QJsonObject &args);
	QJsonObject toolReviewCommunityJoinRequest(const QJsonObject &args);

	// Download tools (5 tools)
	QJsonObject toolListDownloads(const QJsonObject &args);
	QJsonObject toolClearFinishedDownloads(const QJsonObject &args);
	QJsonObject toolDeleteDownloadedFiles(const QJsonObject &args);
	QJsonObject toolGetAutoDownloadSettings(const QJsonObject &args);
	QJsonObject toolSetAutoDownloadSettings(const QJsonObject &args);

	// Rich message tools (2 tools)
	QJsonObject toolListRichMessages(const QJsonObject &args);
	QJsonObject toolSaveRichMessageHtml(const QJsonObject &args);

	// Forum topic tools (1 tool)
	QJsonObject toolListTopics(const QJsonObject &args);
	QJsonObject toolListOnchainGifts(const QJsonObject &args);
	QJsonObject toolDeclineOnchainGiftOffer(const QJsonObject &args);
	QJsonObject toolWithdrawGiftOnchain(const QJsonObject &args);
	QJsonObject toolListTranscriptionModels(const QJsonObject &args);
	QJsonObject toolInviteUsersToBot(const QJsonObject &args);
	QJsonObject toolSetChatAiStyle(const QJsonObject &args);
	QJsonObject toolGetMessageWidget(const QJsonObject &args);
	QJsonObject toolPostStory(const QJsonObject &args);
	QJsonObject toolListStoryUploads(const QJsonObject &args);
	QJsonObject toolCancelStoryUpload(const QJsonObject &args);
	QJsonObject toolListStoryDrafts(const QJsonObject &args);
	QJsonObject toolSaveStoryDraft(const QJsonObject &args);
	QJsonObject toolDeleteStoryDraft(const QJsonObject &args);
	QJsonObject toolGetNewsFeed(const QJsonObject &args);
	QJsonObject toolGetForYouFeed(const QJsonObject &args);
	QJsonObject toolMarkFeedRead(const QJsonObject &args);
	QJsonObject toolListFeedInterests(const QJsonObject &args);
	QJsonObject toolSetFeedInterests(const QJsonObject &args);
	QJsonObject toolRateFeedPost(const QJsonObject &args);
	QJsonObject toolSetChannelInNews(const QJsonObject &args);
	QJsonObject toolJoinChannel(const QJsonObject &args);
	QJsonObject toolGetStakingInfo(const QJsonObject &args);
	QJsonObject toolGetBotProfileWidget(const QJsonObject &args);
	QJsonObject toolSetBotSettings(const QJsonObject &args);
	QJsonObject toolSearchResaleGifts(const QJsonObject &args);
	QJsonObject toolReportNotSpam(const QJsonObject &args);
	QJsonObject toolTranscribeVoiceLocal(const QJsonObject &args);
	QJsonObject toolListAccounts(const QJsonObject &args);
	QJsonObject toolSwitchAccount(const QJsonObject &args);
	// "@username" of the account MCP is bound to, or "id:<user id>".
	[[nodiscard]] QString boundAccountName() const;
	std::optional<MTPFeedPosition> feedPosition(const QJsonValue &value);
	QJsonArray feedMessagesJson(const MTPVector<MTPMessage> &messages);
	QJsonObject withdrawEarningsToWallet(const QJsonObject &args);
	QJsonObject searchForumTopics(
		not_null<ChannelData*> channel,
		const QJsonObject &args,
		int limit);

	// Bot framework tools (8 tools)
	QJsonObject toolListBots(const QJsonObject &args);
	QJsonObject toolGetBotInfo(const QJsonObject &args);
	QJsonObject toolStartBot(const QJsonObject &args);
	QJsonObject toolStopBot(const QJsonObject &args);
	QJsonObject toolConfigureBot(const QJsonObject &args);
	QJsonObject toolGetBotStats(const QJsonObject &args);
	QJsonObject toolSendBotCommand(const QJsonObject &args);
	QJsonObject toolGetBotSuggestions(const QJsonObject &args);

	// Profile settings tools (5 tools)
	QJsonObject toolGetProfileSettings(const QJsonObject &args);
	QJsonObject toolUpdateProfileName(const QJsonObject &args);
	QJsonObject toolUpdateProfileBio(const QJsonObject &args);
	QJsonObject toolUpdateProfileUsername(const QJsonObject &args);
	QJsonObject toolUpdateProfilePhone(const QJsonObject &args);

	// Privacy settings tools (8 tools)
	QJsonObject toolGetPrivacySettings(const QJsonObject &args);
	QJsonObject toolUpdateLastSeenPrivacy(const QJsonObject &args);
	QJsonObject toolUpdateProfilePhotoPrivacy(const QJsonObject &args);
	QJsonObject toolUpdatePhoneNumberPrivacy(const QJsonObject &args);
	QJsonObject toolUpdateForwardsPrivacy(const QJsonObject &args);
	QJsonObject toolUpdateBirthdayPrivacy(const QJsonObject &args);
	QJsonObject toolUpdateAboutPrivacy(const QJsonObject &args);
	QJsonObject toolGetBlockedUsers(const QJsonObject &args);

	// Security settings tools (6 tools)
	QJsonObject toolGetSecuritySettings(const QJsonObject &args);
	QJsonObject toolGetActiveSessions(const QJsonObject &args);
	QJsonObject toolGetSensitiveContentSetting(const QJsonObject &args);
	QJsonObject toolSetSensitiveContentEnabled(const QJsonObject &args);
	QJsonObject toolGetConnectedWebsites(const QJsonObject &args);
	QJsonObject toolDisconnectWebsite(const QJsonObject &args);
	QJsonObject toolGet2faStatus(const QJsonObject &args);
	QJsonObject toolGetAccountSelfDestruct(const QJsonObject &args);
	QJsonObject toolSetAccountSelfDestruct(const QJsonObject &args);
	QJsonObject toolTerminateAllOtherSessions(const QJsonObject &args);
	QJsonObject toolGetGlobalPrivacy(const QJsonObject &args);
	QJsonObject toolSetGlobalPrivacy(const QJsonObject &args);
	QJsonObject toolSetPrivacy(const QJsonObject &args);
	QJsonObject toolProcessJoinRequest(const QJsonObject &args);
	QJsonObject toolDeleteInviteLink(const QJsonObject &args);
	QJsonObject toolGetRecommendedChannels(const QJsonObject &args);
	QJsonObject toolSearchPeers(const QJsonObject &args);
	QJsonObject toolGetConnectedBots(const QJsonObject &args);
	QJsonObject toolCreateInviteLink(const QJsonObject &args);
	QJsonObject toolEditInviteLink(const QJsonObject &args);
	QJsonObject toolRevokeInviteLink(const QJsonObject &args);
	QJsonObject toolListInviteLinks(const QJsonObject &args);
	QJsonObject toolListJoinRequests(const QJsonObject &args);
	QJsonObject toolCreateForumTopic(const QJsonObject &args);
	QJsonObject toolEditForumTopic(const QJsonObject &args);
	QJsonObject toolPinForumTopic(const QJsonObject &args);
	QJsonObject toolDeleteForumTopic(const QJsonObject &args);
	QJsonObject toolSetChatPhoto(const QJsonObject &args);
	QJsonObject toolGetBoostsStatus(const QJsonObject &args);
	QJsonObject toolListUsernames(const QJsonObject &args);
	QJsonObject toolToggleUsername(const QJsonObject &args);
	QJsonObject toolReorderUsernames(const QJsonObject &args);
	QJsonObject toolGetActiveCall(const QJsonObject &args);
	QJsonObject toolGetGroupCallInfo(const QJsonObject &args);
	QJsonObject toolGetGroupCallParticipants(const QJsonObject &args);
	QJsonObject toolExportGroupCallInvite(const QJsonObject &args);
	QJsonObject toolGetGroupCallRtmpUrl(const QJsonObject &args);
	QJsonObject toolReportPeer(const QJsonObject &args);
	QJsonObject toolReportMessages(const QJsonObject &args);
	QJsonObject toolFaveSticker(const QJsonObject &args);
	QJsonObject toolSaveGif(const QJsonObject &args);
	QJsonObject toolSendTodoList(const QJsonObject &args);
	QJsonObject toolGetTodoList(const QJsonObject &args);
	QJsonObject toolToggleTodoTasks(const QJsonObject &args);
	QJsonObject toolAppendTodoTasks(const QJsonObject &args);
	QJsonObject toolTerminateSession(const QJsonObject &args);
	QJsonObject toolBlockUser(const QJsonObject &args);
	QJsonObject toolUnblockUser(const QJsonObject &args);
	QJsonObject toolUpdateAutoDeletePeriod(const QJsonObject &args);

	// ============================================================
	// PREMIUM EQUIVALENT FEATURES (17 tools)
	// ============================================================

	// Voice-to-Text (local Whisper) - 2 tools
	QJsonObject toolTranscribeVoiceMessage(const QJsonObject &args);
	QJsonObject toolGetTranscriptionStatus(const QJsonObject &args);

	// Translation (local) - 3 tools
	QJsonObject toolTranslateMessages(const QJsonObject &args);
	QJsonObject toolAutoTranslateChat(const QJsonObject &args);
	QJsonObject toolGetTranslationLanguages(const QJsonObject &args);

	// Message Tags - 4 tools
	QJsonObject toolTagMessage(const QJsonObject &args);
	QJsonObject toolGetTaggedMessages(const QJsonObject &args);
	QJsonObject toolListTags(const QJsonObject &args);
	QJsonObject toolDeleteTag(const QJsonObject &args);

	// Ad Filtering - 2 tools
	QJsonObject toolConfigureAdFilter(const QJsonObject &args);
	QJsonObject toolGetFilteredAds(const QJsonObject &args);

	// Chat Rules Engine - 4 tools
	QJsonObject toolCreateChatRule(const QJsonObject &args);
	QJsonObject toolListChatRules(const QJsonObject &args);
	QJsonObject toolExecuteChatRules(const QJsonObject &args);
	QJsonObject toolDeleteChatRule(const QJsonObject &args);

	// Local Task Management - 2 tools
	QJsonObject toolCreateTask(const QJsonObject &args);
	QJsonObject toolListTasks(const QJsonObject &args);

	// ============================================================
	// BUSINESS EQUIVALENT FEATURES (36 tools)
	// ============================================================

	// Quick Replies - 5 tools
	QJsonObject toolCreateQuickReply(const QJsonObject &args);
	QJsonObject toolListQuickReplies(const QJsonObject &args);
	QJsonObject toolSendQuickReply(const QJsonObject &args);
	QJsonObject toolEditQuickReply(const QJsonObject &args);
	QJsonObject toolDeleteQuickReply(const QJsonObject &args);

	// Greeting Messages - 4 tools
	QJsonObject toolConfigureGreeting(const QJsonObject &args);
	QJsonObject toolGetGreetingConfig(const QJsonObject &args);
	QJsonObject toolTestGreeting(const QJsonObject &args);
	QJsonObject toolGetGreetingStats(const QJsonObject &args);

	// Away Messages - 5 tools
	QJsonObject toolConfigureAwayMessage(const QJsonObject &args);
	QJsonObject toolGetAwayConfig(const QJsonObject &args);
	QJsonObject toolSetAwayNow(const QJsonObject &args);
	QJsonObject toolDisableAway(const QJsonObject &args);
	QJsonObject toolGetAwayStats(const QJsonObject &args);

	// Business Hours - 3 tools
	QJsonObject toolSetBusinessHours(const QJsonObject &args);
	QJsonObject toolGetBusinessHours(const QJsonObject &args);
	QJsonObject toolIsOpenNow(const QJsonObject &args);

	// Business Location - 2 tools
	QJsonObject toolSetBusinessLocation(const QJsonObject &args);
	QJsonObject toolGetBusinessLocation(const QJsonObject &args);

	// AI Chatbot - 7 tools
	QJsonObject toolConfigureAiChatbot(const QJsonObject &args);
	QJsonObject toolGetChatbotConfig(const QJsonObject &args);
	QJsonObject toolPauseChatbot(const QJsonObject &args);
	QJsonObject toolResumeChatbot(const QJsonObject &args);
	QJsonObject toolSetChatbotPrompt(const QJsonObject &args);
	QJsonObject toolGetChatbotStats(const QJsonObject &args);
	QJsonObject toolSetChatbotChats(const QJsonObject &args);
	QJsonObject toolConnectBusinessBot(const QJsonObject &args);
	QJsonObject toolDisconnectBusinessBot(const QJsonObject &args);
	QJsonObject toolTrainChatbot(const QJsonObject &args);

	// AI Voice (TTS) - 5 tools
	QJsonObject toolConfigureVoicePersona(const QJsonObject &args);
	QJsonObject toolGenerateVoiceMessage(const QJsonObject &args);
	QJsonObject toolSendVoiceReply(const QJsonObject &args);
	QJsonObject toolListVoicePresets(const QJsonObject &args);
	QJsonObject toolCloneVoice(const QJsonObject &args);

	// AI Video Circles (TTV) - 5 tools
	QJsonObject toolConfigureVideoAvatar(const QJsonObject &args);
	QJsonObject toolGenerateVideoCircle(const QJsonObject &args);
	QJsonObject toolSendVideoReply(const QJsonObject &args);
	QJsonObject toolUploadAvatarSource(const QJsonObject &args);
	QJsonObject toolListAvatarPresets(const QJsonObject &args);

	// ============================================================
	// WALLET FEATURES (32 tools)
	// ============================================================

	// Balance & Analytics - 4 tools
	QJsonObject toolGetWalletBalance(const QJsonObject &args);
	QJsonObject toolGetBalanceHistory(const QJsonObject &args);
	QJsonObject toolGetSpendingAnalytics(const QJsonObject &args);
	QJsonObject toolGetIncomeAnalytics(const QJsonObject &args);

	// Transactions - 4 tools
	QJsonObject toolGetTransactions(const QJsonObject &args);
	QJsonObject toolGetTransactionDetails(const QJsonObject &args);
	QJsonObject toolExportTransactions(const QJsonObject &args);
	QJsonObject toolSearchTransactions(const QJsonObject &args);

	// Gifts - 4 tools
	QJsonObject toolListGifts(const QJsonObject &args);
	QJsonObject toolGetGiftDetails(const QJsonObject &args);
	QJsonObject toolGetGiftAnalytics(const QJsonObject &args);
	QJsonObject toolSendStars(const QJsonObject &args);

	// Subscriptions - 3 tools
	QJsonObject toolListSubscriptions(const QJsonObject &args);
	QJsonObject toolGetSubscriptionAlerts(const QJsonObject &args);
	QJsonObject toolCancelSubscription(const QJsonObject &args);

	// Monetization - 5 tools
	QJsonObject toolGetChannelEarnings(const QJsonObject &args);
	QJsonObject toolGetAllChannelsEarnings(const QJsonObject &args);
	QJsonObject toolGetEarningsChart(const QJsonObject &args);
	QJsonObject toolGetReactionStats(const QJsonObject &args);
	QJsonObject toolGetPaidContentEarnings(const QJsonObject &args);

	// Giveaways - 3 tools
	QJsonObject toolGetGiveawayOptions(const QJsonObject &args);
	QJsonObject toolListGiveaways(const QJsonObject &args);
	QJsonObject toolGetGiveawayStats(const QJsonObject &args);

	// Advanced - 4 tools
	QJsonObject toolGetTopupOptions(const QJsonObject &args);
	QJsonObject toolGetStarRating(const QJsonObject &args);
	QJsonObject toolGetWithdrawalStatus(const QJsonObject &args);
	QJsonObject toolCreateCryptoPayment(const QJsonObject &args);
	QJsonObject toolMarkTransactionSpam(const QJsonObject &args);

	// Budget & Reporting - 5 tools
	QJsonObject toolSetWalletBudget(const QJsonObject &args);
	QJsonObject toolGetBudgetStatus(const QJsonObject &args);
	QJsonObject toolConfigureWalletAlerts(const QJsonObject &args);
	QJsonObject toolGenerateFinancialReport(const QJsonObject &args);
	QJsonObject toolGetTaxSummary(const QJsonObject &args);

	// ============================================================
	// STARS FEATURES (45 tools)
	// ============================================================

	// Star Gifts Management - 8 tools
	QJsonObject toolListStarGifts(const QJsonObject &args);
	QJsonObject toolGetStarGiftDetails(const QJsonObject &args);
	QJsonObject toolGetUniqueGiftAnalytics(const QJsonObject &args);
	QJsonObject toolGetCollectiblesPortfolio(const QJsonObject &args);
	QJsonObject toolSendStarGift(const QJsonObject &args);
	QJsonObject toolGetGiftTransferHistory(const QJsonObject &args);
	QJsonObject toolGetUpgradeOptions(const QJsonObject &args);
	QJsonObject toolTransferGift(const QJsonObject &args);

	// Gift Collections - 3 tools
	QJsonObject toolListGiftCollections(const QJsonObject &args);
	QJsonObject toolGetCollectionDetails(const QJsonObject &args);
	QJsonObject toolGetCollectionCompletion(const QJsonObject &args);

	// Auctions - 5 tools
	QJsonObject toolListActiveAuctions(const QJsonObject &args);
	QJsonObject toolGetAuctionDetails(const QJsonObject &args);
	QJsonObject toolGetAuctionAlerts(const QJsonObject &args);
	QJsonObject toolPlaceAuctionBid(const QJsonObject &args);
	QJsonObject toolGetAuctionHistory(const QJsonObject &args);

	// Marketplace - 5 tools
	QJsonObject toolBrowseGiftMarketplace(const QJsonObject &args);
	QJsonObject toolGetMarketTrends(const QJsonObject &args);
	QJsonObject toolListGiftForSale(const QJsonObject &args);
	QJsonObject toolUpdateListing(const QJsonObject &args);
	QJsonObject toolCancelListing(const QJsonObject &args);

	// Star Reactions - 3 tools
	QJsonObject toolGetStarReactionsReceived(const QJsonObject &args);
	QJsonObject toolGetStarReactionsSent(const QJsonObject &args);
	QJsonObject toolGetTopSupporters(const QJsonObject &args);

	// Paid Content - 4 tools
	QJsonObject toolGetPaidMessagesStats(const QJsonObject &args);
	QJsonObject toolConfigurePaidMessages(const QJsonObject &args);
	QJsonObject toolGetPaidMediaStats(const QJsonObject &args);
	QJsonObject toolGetUnlockedContent(const QJsonObject &args);

	// Mini Apps - 3 tools
	QJsonObject toolGetMiniappSpending(const QJsonObject &args);
	QJsonObject toolGetMiniappHistory(const QJsonObject &args);
	QJsonObject toolSetMiniappBudget(const QJsonObject &args);

	// Star Rating - 3 tools
	QJsonObject toolGetStarRatingDetails(const QJsonObject &args);
	QJsonObject toolGetRatingHistory(const QJsonObject &args);
	QJsonObject toolSimulateRatingChange(const QJsonObject &args);

	// Profile Display - 4 tools
	QJsonObject toolGetProfileGifts(const QJsonObject &args);
	QJsonObject toolUpdateGiftDisplay(const QJsonObject &args);
	QJsonObject toolReorderProfileGifts(const QJsonObject &args);
	QJsonObject toolToggleGiftNotifications(const QJsonObject &args);

	// AI & Analytics - 7 tools
	QJsonObject toolGetGiftInvestmentAdvice(const QJsonObject &args);
	QJsonObject toolBacktestStrategy(const QJsonObject &args);
	QJsonObject toolGetPortfolioPerformance(const QJsonObject &args);
	QJsonObject toolCreatePriceAlert(const QJsonObject &args);
	QJsonObject toolCreateAuctionAlert(const QJsonObject &args);
	QJsonObject toolGetFragmentListings(const QJsonObject &args);
	QJsonObject toolExportPortfolioReport(const QJsonObject &args);

	// ============================================================
	// V6.5.1 FEATURE TOOLS (10 tools)
	// ============================================================
	QJsonObject toolRequestMessageSummary(const QJsonObject &args);
	QJsonObject toolListFolders(const QJsonObject &args);
	QJsonObject toolCreateFolder(const QJsonObject &args);
	QJsonObject toolUpdateFolder(const QJsonObject &args);
	QJsonObject toolDeleteFolder(const QJsonObject &args);
	QJsonObject toolReorderFolders(const QJsonObject &args);
	QJsonObject toolTransferGroupOwnership(const QJsonObject &args);
	QJsonObject toolCraftStarGift(const QJsonObject &args);
	QJsonObject toolGetCraftOptions(const QJsonObject &args);
	QJsonObject toolExportTopic(const QJsonObject &args);
	void processTopicMessages(
		const QVector<MTPMessage> &messages,
		const QString &format,
		QJsonObject &result);

	// ============================================================
	// ADDITIONAL TOOL IMPLEMENTATIONS (missing from original)
	// ============================================================

	// Premium feature tools
	QJsonObject toolGetVoiceTranscription(const QJsonObject &args);
	QJsonObject toolTranslateMessage(const QJsonObject &args);
	QJsonObject toolGetTranslationHistory(const QJsonObject &args);
	QJsonObject toolAddMessageTag(const QJsonObject &args);
	QJsonObject toolGetMessageTags(const QJsonObject &args);
	QJsonObject toolRemoveMessageTag(const QJsonObject &args);
	QJsonObject toolSearchByTag(const QJsonObject &args);
	QJsonObject toolGetTagSuggestions(const QJsonObject &args);
	QJsonObject toolGetAdFilterStats(const QJsonObject &args);
	QJsonObject toolSetChatRules(const QJsonObject &args);
	QJsonObject toolGetChatRules(const QJsonObject &args);
	QJsonObject toolTestChatRules(const QJsonObject &args);
	QJsonObject toolCreateTaskFromMessage(const QJsonObject &args);
	QJsonObject toolUpdateTask(const QJsonObject &args);

	// Business feature tools
	QJsonObject toolUpdateQuickReply(const QJsonObject &args);
	QJsonObject toolUseQuickReply(const QJsonObject &args);
	QJsonObject toolSetGreetingMessage(const QJsonObject &args);
	QJsonObject toolGetGreetingMessage(const QJsonObject &args);
	QJsonObject toolDisableGreeting(const QJsonObject &args);
	QJsonObject toolSetAwayMessage(const QJsonObject &args);
	QJsonObject toolGetAwayMessage(const QJsonObject &args);
	QJsonObject toolGetNextAvailableSlot(const QJsonObject &args);
	QJsonObject toolCheckBusinessStatus(const QJsonObject &args);
	QJsonObject toolConfigureChatbot(const QJsonObject &args);
	QJsonObject toolGetChatbotAnalytics(const QJsonObject &args);
	QJsonObject toolTestChatbot(const QJsonObject &args);
	QJsonObject toolCreateAutoReplyRule(const QJsonObject &args);
	QJsonObject toolListAutoReplyRules(const QJsonObject &args);
	QJsonObject toolUpdateAutoReplyRule(const QJsonObject &args);
	QJsonObject toolDeleteAutoReplyRule(const QJsonObject &args);
	QJsonObject toolTestAutoReplyRule(const QJsonObject &args);
	QJsonObject toolGetAutoReplyStats(const QJsonObject &args);

	// Voice/Video tools
	QJsonObject toolListVoicePersonas(const QJsonObject &args);
	QJsonObject toolTextToSpeech(const QJsonObject &args);
	QJsonObject toolTextToVideo(const QJsonObject &args);

	// Wallet feature tools
	QJsonObject toolCategorizeTransaction(const QJsonObject &args);
	QJsonObject toolSendGift(const QJsonObject &args);
	QJsonObject toolBuyGift(const QJsonObject &args);
	QJsonObject toolGetGiftHistory(const QJsonObject &args);
	QJsonObject toolGetGiftSuggestions(const QJsonObject &args);
	QJsonObject toolGetSubscriptionStats(const QJsonObject &args);
	QJsonObject toolGetSubscriberAnalytics(const QJsonObject &args);
	QJsonObject toolGetMonetizationAnalytics(const QJsonObject &args);
	QJsonObject toolSetMonetizationRules(const QJsonObject &args);
	QJsonObject toolGetEarnings(const QJsonObject &args);
	QJsonObject toolWithdrawEarnings(const QJsonObject &args);
	QJsonObject toolSetSpendingBudget(const QJsonObject &args);
	QJsonObject toolSetBudgetAlert(const QJsonObject &args);
	QJsonObject toolGetStarsHistory(const QJsonObject &args);
	QJsonObject toolConvertStars(const QJsonObject &args);
	QJsonObject toolGetStarsRate(const QJsonObject &args);

	// Stars feature tools
	QJsonObject toolCreateGiftCollection(const QJsonObject &args);
	QJsonObject toolDeleteGiftCollection(const QJsonObject &args);
	QJsonObject toolAddToCollection(const QJsonObject &args);
	QJsonObject toolRemoveFromCollection(const QJsonObject &args);
	// Both directions of collection membership are one server call with a
	// different vector filled in; both resale operations are one call with a
	// price of zero meaning "not for sale".
	QJsonObject updateCollectionMembership(
		int collectionId,
		int msgId,
		bool add);
	QJsonObject toolListAuctions(const QJsonObject &args);
	QJsonObject toolPlaceBid(const QJsonObject &args);
	QJsonObject toolGetAuctionStatus(const QJsonObject &args);
	QJsonObject toolListMarketplace(const QJsonObject &args);
	QJsonObject toolDelistGift(const QJsonObject &args);
	QJsonObject toolListAvailableGifts(const QJsonObject &args);
	QJsonObject toolGetGiftPriceHistory(const QJsonObject &args);
	QJsonObject toolGetPricePredictions(const QJsonObject &args);
	QJsonObject toolSendStarReaction(const QJsonObject &args);
	QJsonObject toolGetStarReactions(const QJsonObject &args);
	QJsonObject toolGetReactionAnalytics(const QJsonObject &args);
	QJsonObject toolSetReactionPrice(const QJsonObject &args);
	QJsonObject toolGetTopReacted(const QJsonObject &args);
	QJsonObject toolCreatePaidPost(const QJsonObject &args);
	QJsonObject toolSetContentPrice(const QJsonObject &args);
	QJsonObject toolGetPaidContentStats(const QJsonObject &args);
	QJsonObject toolListPurchasedContent(const QJsonObject &args);
	QJsonObject toolUnlockContent(const QJsonObject &args);
	QJsonObject toolRefundContent(const QJsonObject &args);
	QJsonObject toolGetPortfolio(const QJsonObject &args);
	QJsonObject toolGetPortfolioHistory(const QJsonObject &args);
	QJsonObject toolGetPortfolioValue(const QJsonObject &args);
	QJsonObject toolSetPriceAlert(const QJsonObject &args);
	QJsonObject toolListAchievements(const QJsonObject &args);
	QJsonObject toolGetAchievementProgress(const QJsonObject &args);
	QJsonObject toolClaimAchievementReward(const QJsonObject &args);
	QJsonObject toolGetLeaderboard(const QJsonObject &args);
	QJsonObject toolShareAchievement(const QJsonObject &args);
	QJsonObject toolGetAchievementSuggestions(const QJsonObject &args);
	QJsonObject toolCreateExclusiveContent(const QJsonObject &args);
	QJsonObject toolSetSubscriberTiers(const QJsonObject &args);
	QJsonObject toolSendSubscriberMessage(const QJsonObject &args);
	QJsonObject toolGetCreatorDashboard(const QJsonObject &args);
	QJsonObject toolGetStarsLeaderboard(const QJsonObject &args);

	// Subscription tools
	QJsonObject toolSubscribeToChannel(const QJsonObject &args);
	QJsonObject toolUnsubscribeFromChannel(const QJsonObject &args);
	QJsonObject toolCreateGiveaway(const QJsonObject &args);

	// Miniapp tools
	QJsonObject toolListMiniappPermissions(const QJsonObject &args);
	QJsonObject toolApproveMiniappSpend(const QJsonObject &args);
	QJsonObject toolRevokeMiniappPermission(const QJsonObject &args);

	// Testing tools
	QJsonObject toolTestAway(const QJsonObject &args);

	// ============================================================
	// GRADUAL EXPORT TOOLS (7 tools)
	// ============================================================
	QJsonObject toolStartGradualExport(const QJsonObject &args);
	QJsonObject toolGetGradualExportStatus(const QJsonObject &args);
	QJsonObject toolPauseGradualExport(const QJsonObject &args);
	QJsonObject toolResumeGradualExport(const QJsonObject &args);
	QJsonObject toolCancelGradualExport(const QJsonObject &args);
	QJsonObject toolGetGradualExportConfig(const QJsonObject &args);
	QJsonObject toolSetGradualExportConfig(const QJsonObject &args);
	QJsonObject toolQueueGradualExport(const QJsonObject &args);
	QJsonObject toolGetGradualExportQueue(const QJsonObject &args);

	// Deleted account archiving tools
	QJsonObject toolListDeletedAccounts(const QJsonObject &args);
	QJsonObject toolArchiveDeletedAccounts(const QJsonObject &args);
	QJsonObject toolGetDeletedArchiveStatus(const QJsonObject &args);
	QJsonObject toolPauseDeletedArchive(const QJsonObject &args);
	QJsonObject toolResumeDeletedArchive(const QJsonObject &args);
	QJsonObject toolCancelDeletedArchive(const QJsonObject &args);
	QJsonObject toolListDeletedChannels(const QJsonObject &args);

	// ============================================================
	// LOCAL DATABASE MANAGEMENT
	// ============================================================
	void initializeLocalDatabase();
	bool ensureDatabaseSchema();

	// Stdio transport
	void startStdioTransport();
	void handleStdioInput();

	// HTTP transport
	void startHttpTransport(int port = 8000);

	// Error response helper
	QJsonObject errorResponse(
		const QJsonValue &id,
		int code,
		const QString &message
	);

	// Success response helper
	QJsonObject successResponse(
		const QJsonValue &id,
		const QJsonObject &result
	);

	// ============================================================
	// HELPER METHODS
	// ============================================================

	// Input validation helper - checks required fields exist and returns error message
	bool validateRequired(
		const QJsonObject &args,
		const QStringList &requiredFields,
		QString &errorMessage
	);

	// Create standardized error response for tools
	QJsonObject toolError(const QString &message, const QJsonObject &context = QJsonObject());

	// Resolves a caller-supplied chat_id into a peer, or nullptr.
	//
	// Always use this rather than Session::peer(). That one creates the peer
	// if it is missing and ends in Unexpected("Peer id type.") for an id that
	// names no peer kind, so it aborts the whole client -- calling
	// get_chat_info with no chat_id at all used to take the process down,
	// because 0 is not a valid peer id. It also returns not_null, which makes
	// the `if (!peer)` checks written after it dead code.
	//
	// Returns nullptr for: no session, a zero or malformed id, or a peer this
	// client has not loaded. Callers should report that as "chat not found"
	// rather than distinguishing the cases, which are not distinguishable to
	// the caller anyway.
	// Replies as the account to an allowlisted chat's incoming message through oMLX.
	void maybeAutoReply(not_null<HistoryItem*> item);
	// Points the oMLX client at the URL and model stored in chatbot_config.
	void loadChatbotBackend();
	// Stars transactions with bots (all bots when `bot` is empty), read up to maxPages pages.
	[[nodiscard]] QJsonObject scanMiniappTransactions(UserId bot, int maxPages);
	// Changes a privacy key's base option and keeps its exceptions.
	[[nodiscard]] QJsonObject updatePrivacyOption(
		const QString &name,
		const QString &rule);
	[[nodiscard]] PeerData *resolvePeer(qint64 chatId) const;
	[[nodiscard]] PeerData *resolvePeer(PeerId id) const;

	// Shared core for the input-media send tools (location/venue/contact/dice):
	// issues one messages.sendMedia with an optional reply, applies the returned
	// Updates, and returns the tool JSON. Each caller reads its own args and
	// passes the shared send-options here as typed values. `kind` labels result.
	QJsonObject sendInputMedia(
		qint64 chatId,
		const MTPInputMedia &media,
		qint64 replyToId,
		bool silent,
		const QString &kind);

	// Shared core for the file-upload send tools (photo/gif/audio): prepares the
	// local file, applies the caption + reply options, and hands it to
	// ApiWrap::sendFiles with the given SendMediaType (Photo = natural media,
	// File = forced document). Callers read their own args and pass typed values.
	QJsonObject sendPreparedFile(
		qint64 chatId,
		const QString &path,
		const TextWithTags &caption,
		qint64 replyToId,
		bool silent,
		TimeId scheduleDate,
		SendMediaType type,
		const QString &kind);

	// Same contract for histories. Session::history() is findOrCreate() and
	// routes through the same aborting peer lookup, and likewise returns
	// not_null -- so `if (!history)` after it never fires either.
	[[nodiscard]] History *resolveHistory(qint64 chatId) const;

	// Bridges MTProto's asynchronous replies to the synchronous contract a
	// tool call has to satisfy.
	//
	// Without this the only way to touch the API from a tool was to fire a
	// request, hand its reply to a logging lambda, and return success before
	// anything arrived -- which is how several tools came to report results
	// they never received. `send` is handed a done and a fail callback and
	// should issue exactly one request; whichever fires first ends the wait.
	//
	// Spins a nested event loop, so it can only be called from the main
	// thread and is guarded against re-entrancy by _processingToolCall. A
	// request that never completes ends at `timeoutMs` with an error rather
	// than hanging the server: an answer that never came is a failure, not a
	// success with empty fields.
	template <typename Send>
	QJsonObject awaitMtp(Send &&send, int timeoutMs = 15000) {
		auto result = QJsonObject();
		auto finished = false;
		auto loop = QEventLoop();
		const auto done = [&](QJsonObject value) {
			if (finished) return;
			result = std::move(value);
			finished = true;
			loop.quit();
		};
		const auto fail = [&](const QString &error) {
			if (finished) return;
			result = toolError(error);
			finished = true;
			loop.quit();
		};
		send(done, fail);
		if (finished) {
			return result;
		}
		auto timer = QTimer();
		timer.setSingleShot(true);
		QObject::connect(&timer, &QTimer::timeout, &loop, [&] {
			if (!finished) {
				// Deliberately not phrased as "did not happen". The request
				// was sent; only the answer is late. delete_channel timed out
				// here while Telegram carried the deletion out anyway, so a
				// caller told the operation failed would have been wrong.
				result = toolError(QString(
					"Telegram did not answer within %1 ms; the request may "
					"still be in flight, so re-check before retrying"
					).arg(timeoutMs));
				finished = true;
				loop.quit();
			}
		});
		timer.start(timeoutMs);

		// Nested event loops are the hazard this class of call introduces:
		// while exec() runs, the application keeps dispatching, and anything
		// it dispatches can destroy the objects this frame is standing on.
		//
		// ExcludeUserInputEvents shuts the widest door. Without it a click on
		// the close button, or a quit shortcut, is delivered *inside* the
		// wait: the Server and its session are torn down while one of the
		// Server's own member functions is suspended here, and returning into
		// it is undefined. Excluding input does not delay the reply we are
		// waiting for, which arrives on the network queue rather than as user
		// input.
		//
		// What input exclusion cannot stop is a logout or a connection drop,
		// both of which arrive as network events and can clear the session
		// under us. So the object is watched as well, and members are only
		// touched again once it is known to still exist.
		const auto alive = QPointer<Server>(this);
		const auto session = _session;
		loop.exec(QEventLoop::ExcludeUserInputEvents);
		if (!alive) {
			// The Server was destroyed during the wait. Its fields, including
			// anything `result` was built from, are gone; return a value that
			// touches nothing rather than reading freed memory.
			return QJsonObject{
				{ "success", false },
				{ "error", QStringLiteral(
					"Server shut down while waiting for Telegram") },
			};
		}
		if (!_session) {
			return QJsonObject{
				{ "success", false },
				{ "error", QStringLiteral(
					"Session ended while waiting for Telegram") },
			};
		}
		if (_session != session) {
			return QJsonObject{
				{ "success", false },
				{ "error", QStringLiteral(
					"The active account changed while waiting for "
					"Telegram; the answer belongs to the previous one") },
			};
		}
		return result;
	}

	// Extract message data to JSON - reduces code duplication
	QJsonObject extractMessageJson(HistoryItem *item);

	// Auto-detect resume point from previous gradual export output
	int32 autoDetectResumeId(not_null<PeerData*> peer,
		QString *exportDirOut = nullptr,
		int32 *skipCountOut = nullptr);

	// Async resume detection by scanning channel documents via API
	void startResumeDetection(
		PeerData *peer,
		const QSet<QString> &filenames,
		const QSet<QString> &normalizedNames,
		const QMultiMap<qint64, QString> &sizeMap,
		const QString &existingExportDir,
		const QJsonObject &exportArgs);
	void fetchNextDocumentBatch();
	void processDocumentBatch(const MTPmessages_Messages &result);

	// Filename sanitizer (used by autoDetectResumeId)
	static QString sanitizeForFilename(const QString &name);

	// Tool dispatcher type alias
	using ToolHandler = std::function<QJsonObject(const QJsonObject&)>;

	// Initialize tool dispatcher lookup table
	void initializeToolHandlers();

private:
	ServerInfo _serverInfo;
	TransportType _transport = TransportType::Stdio;

	// Registered MCP components
	QVector<Tool> _tools;
	QVector<Resource> _resources;
	QVector<Prompt> _prompts;

	// Transports (owned)
	std::unique_ptr<QTextStream> _stdin;
	std::unique_ptr<QTextStream> _stdout;
	std::unique_ptr<QTcpServer> _httpServer;

	// Feature components (owned)
	QSqlDatabase _db;
	std::unique_ptr<ChatArchiver> _archiver;
	std::unique_ptr<EphemeralArchiver> _ephemeralArchiver;
	std::unique_ptr<Analytics> _analytics;
	std::unique_ptr<SemanticSearch> _semanticSearch;
	std::unique_ptr<BatchOperations> _batchOps;
	std::unique_ptr<MessageScheduler> _scheduler;
	std::unique_ptr<AuditLogger> _auditLogger;
	std::unique_ptr<RBAC> _rbac;
	std::unique_ptr<VoiceTranscription> _voiceTranscription;
	std::unique_ptr<TextToSpeech> _textToSpeech;
	std::unique_ptr<LocalLLM> _localLLM;
	base::flat_set<PeerId> _chatbotInFlight;
	std::unique_ptr<VideoGenerator> _videoGenerator;
	std::unique_ptr<BotManager> _botManager;
	std::unique_ptr<CacheManager> _cache;
	std::unique_ptr<GradualArchiver> _gradualArchiver;

	// State
	bool _initialized = false;
	bool _sessionComponentsInitialized = false;
	bool _processingToolCall = false;
	QString _databasePath;
	Main::Session *_session = nullptr;
	// Subscriptions to _session; destroyed whenever MCP leaves it.
	rpl::lifetime _sessionLifetime;
	QDateTime _startTime = QDateTime::currentDateTime();

	// Tool dispatcher lookup table
	QHash<QString, ToolHandler> _toolHandlers;

	// name -> its schema's "required" list, built once from _tools so
	// callTool() can enforce it without re-parsing a QJsonObject per call.
	QHash<QString, QStringList> _toolRequiredFields;

	// RPL lifetime for session event subscriptions

	// Normalize filename for fuzzy matching: lowercase, strip non-alnum
	static QString normalizeFilename(const QString &name);

	// Async resume detection state (scans channel messages to match filenames)
	struct ResumeDetectScan {
		PeerData *peer = nullptr;
		QSet<QString> exportedFilenames;       // raw disk filenames
		QSet<QString> normalizedDiskNames;     // normalized for fuzzy match
		QMultiMap<qint64, QString> diskSizeToName;  // file size → name(s)
		int32 lowestMatchedId = INT32_MAX;
		int32 highestMatchedId = 0;
		int matchCount = 0;
		int32 offsetId = 0;
		int batchesScanned = 0;
		int batchOfFirstMatch = -1;  // batch# when first match found
		int totalDocsScanned = 0;
		QString exportDirPath;  // existing dir to resume into
		int totalChannelMessages = 0;
		int totalMessagesSeen = 0;
		int messagesBeforeFirstMatch = 0;  // all msgs in batches before first match
		int messagesAboveInMatchBatches = 0;  // msgs above resume in match+ batches
		QJsonObject originalArgs;
	};
	std::unique_ptr<ResumeDetectScan> _resumeScan;
};

} // namespace MCP
