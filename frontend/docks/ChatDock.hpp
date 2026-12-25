#pragma once

/* DROBS native chat: a dock that shows a Twitch channel's chat without a
 * browser source or browser dock. It reads chat anonymously over IRC (no
 * sign-in), shows names in their colors, badges, emotes, cheers, subs,
 * gifts and raids, and follows moderators' deletes and timeouts. Lines are
 * parsed by rust/obs-chat. The channel is a user setting (DROBS/ChatChannel)
 * and reconnects on start. */

#include "frontend/docks/ActivityDock.hpp"

#include <QDockWidget>
#include <QHash>
#include <QImage>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QTextBrowser>

#include <deque>
#include <functional>
#include <vector>

class EmotePicker;
class OBSBasic;
class QLabel;
class QLineEdit;
class QMenu;
class QMovie;
class QNetworkReply;
class QNetworkAccessManager;
class QPushButton;
class QSslSocket;
class QTimer;
class QToolButton;
class StreamInfoBar;
class WebSocketClient;
struct obs_chat_event;
struct obs_chat_catalog;

/* A text view that shows emotes and badges (Twitch, 7TV, BetterTTV,
 * FrankerFaceZ), downloading each image once. Animated ones play while
 * the dock is visible, unless low-spec mode is on. */
class ChatView : public QTextBrowser {
public:
	explicit ChatView(QWidget *parent);

	/* Plays (true) or freezes (false) every animated emote. */
	void SetAnimating(bool on);

	/* An image drawn here (a painted name), kept across Rebuild(). */
	void SetImage(const QUrl &url, const QImage &image);
	bool HasImage(const QUrl &url) const { return images.contains(url.toString()); }
	/* An image already downloaded (first frame), or a null image. */
	QImage CachedImage(const QUrl &url) const { return images.value(url.toString()); }

	/* Adds a line's own items to its right-click menu; the line is known by
	 * the number set as its block's state. */
	std::function<void(QMenu &menu, int line)> extendMenu;

protected:
	QVariant loadResource(int type, const QUrl &url) override;
	void contextMenuEvent(QContextMenuEvent *event) override;

private:
	QNetworkAccessManager *network = nullptr;
	QHash<QString, QImage> images;
	QHash<QString, QMovie *> movies;
	QSet<QString> pending;
	bool animating = true;

	void Loaded(const QUrl &url, const QByteArray &bytes);
};

class ChatDock : public QDockWidget {
	Q_OBJECT

public:
	explicit ChatDock(OBSBasic *main);
	~ChatDock() override;

	/* Creates the dock and adds it to the Docks menu, hidden the first
	 * time. */
	static ChatDock *Create(OBSBasic *main);

signals:
	/* A sub, gift, raid or cheer: who, and what they did, for the
	 * Activity dock ("raided with 38 viewers"). */
	/* `at`: when it happened (seconds since 1970), or 0 for now. */
	void Activity(ActivityKind kind, const QString &who, const QString &what, qint64 at = 0);

private:
	/* A chat line in parts, so a chatter's name and 7TV badge can be
	 * drawn again when their 7TV cosmetics arrive. */
	struct Line {
		int number = -1; /* finds the line under a right click */
		QString id;
		QString login;
		QString userId;
		QString before; /* highlight and Twitch badges */
		QString display;
		QString color;
		QString after; /* ": text" */
		/* "twitch" or "kick" for chat and alerts; empty for notes. */
		QString platform;
	};

	QWidget *channelRow = nullptr;
	QLineEdit *channelEdit = nullptr;
	QPushButton *connectButton = nullptr;
	QLabel *status = nullptr;
	ChatView *view = nullptr;

	QSslSocket *socket = nullptr;
	QTimer *retryTimer = nullptr;
	QByteArray buffer;
	QString channel;
	bool wanted = false;
	bool useTls = true;
	int retrySeconds = 2;
	/* A dropped internet connection says nothing: after a quiet spell the
	 * dock asks Twitch, and reconnects without an answer. */
	QTimer *chatWatchdog = nullptr;
	bool chatAsked = false;
	bool chatLost = false;

	std::deque<Line> lines;
	int nextLine = 0;

	/* 7TV, BetterTTV and FrankerFaceZ emotes and Twitch badge art. */
	obs_chat_catalog *catalog = nullptr;
	QNetworkAccessManager *api = nullptr;
	bool globalsLoaded = false;
	QString roomId;

	/* Twitch sign-in (badge art): device code grant, public client. The
	 * account button beside the send box connects and disconnects; the
	 * note above it shows the sign-in code and errors only. */
	QToolButton *accountButton = nullptr;
	QLabel *twitchStatus = nullptr;
	QTimer *pollTimer = nullptr;
	QString deviceCode;
	int pollSeconds = 5;
	qint64 pollDeadline = 0;
	QString accessToken;
	QString refreshToken;
	QString twitchLogin;
	QString twitchUserId;
	/* The token may send chat (user:write:chat); older tokens can't. */
	bool canSend = false;
	bool sending = false;
	QLineEdit *input = nullptr;
	/* The emote picker beside the send box; the token may list the
	 * user's own Twitch emotes (user:read:emotes). */
	QToolButton *emoteButton = nullptr;
	EmotePicker *picker = nullptr;
	bool canReadEmotes = false;
	/* Stream info at the top; editable on the user's own channel with
	 * channel:manage:broadcast. */
	StreamInfoBar *streamInfo = nullptr;
	bool canEditStream = false;
	/* Twitch answered what this connection may do, and whether that is
	 * everything DRO-BS asks for; if not, a notice offers Reconnect. */
	bool twitchChecked = false;
	bool hasEveryScope = false;
	QWidget *reconnectNotice = nullptr;
	/* Raids (channel:manage:raids) and moderation (moderator:manage:
	 * banned_users and chat_messages). Twitch counts a raid down for 90
	 * seconds, then sends the viewers; the bar shows that and cancels. */
	bool canRaid = false;
	bool canModerate = false;
	QWidget *raidBar = nullptr;
	QLabel *raidLabel = nullptr;
	QTimer *raidTimer = nullptr;
	QString raidTarget;
	qint64 raidEnds = 0;
	/* New followers into Activity (moderator:read:followers), polled. */
	bool canReadFollows = false;
	QTimer *followTimer = nullptr;
	QString followsFor;
	qint64 newestFollow = -1;
	bool followHintLogged = false;
	/* Channel events into Activity over Twitch EventSub: follows (then
	 * polling stops), channel point redemptions, hype trains, polls and
	 * predictions, on the user's own channel. */
	WebSocketClient *eventsub = nullptr;
	QTimer *eventsubWatchdog = nullptr;
	QTimer *eventsubRetry = nullptr;
	QString eventsubFor;
	/* Opened at a reconnect URL: the subscriptions carry over. */
	bool eventsubMoved = false;
	int eventsubRetrySeconds = 2;
	bool eventsubHintLogged = false;
	std::deque<QString> eventsubSeen;

	/* Kick chat beside Twitch's (multistreaming), read-only over Kick's
	 * public Pusher socket; while it is on, every line shows its site's
	 * logo. The channel is DROBS/KickChannel, its chatroom KickChatroom. */
	WebSocketClient *kick = nullptr;
	QTimer *kickRetry = nullptr;
	QTimer *kickPing = nullptr;
	QTimer *kickWatchdog = nullptr;
	QString kickChannel;
	QString kickChatroom;
	bool kickWanted = false;
	int kickRetrySeconds = 2;
	/* Set while a Kick event goes through Handle(). */
	bool handlingKick = false;
	QString twitchEmotesFor;
	bool refreshing = false;
	std::vector<std::function<void(bool)>> refreshWaiters;
	bool globalBadgesLoaded = false;

	void StartTwitchSignIn();
	void PollTwitchToken();
	void TwitchGranted(const QString &access, const QString &refresh);
	void SignOutTwitch();
	void UpdateTwitchUi(const QString &note = QString());
	void AccountClicked();
	void OpenEmotePicker();
	void InsertEmote(const QString &name);
	/* The user's Twitch emotes (or, for an older token, Twitch's global
	 * ones) for the picker, a page at a time. */
	void LoadTwitchEmotes(const QString &cursor = QString(), int page = 0, bool retried = false);
	void TwitchEmotesArrived(QNetworkReply *reply, const QString &forKey, const QString &cursor, int page,
				 bool retried);
	/* Asks Twitch who the token belongs to and whether it may send. */
	void ValidateTwitch(bool retried = false);
	void UpdateSendUi();
	void UpdateStreamInfo();
	void ReconnectTwitch();
	QWidget *MakeReconnectNotice(QWidget *parent);
	void UpdateReconnectNotice();
	using HelixDone = std::function<void(int httpStatus, const QByteArray &body)>;
	bool OwnChannel() const;
	/* Runs a typed "/command"; false for plain chat. */
	bool RunCommand(const QString &typed);
	void LookUpUser(const QString &login, const std::function<void(const QString &id, const QString &name)> &done);
	QWidget *MakeRaidBar(QWidget *parent);
	void AskForRaid();
	void StartRaid(const QString &login);
	void CancelRaid();
	void UpdateRaidBar();
	void EndRaidBar();
	QString ModerationUrl(const char *path) const;
	void BanUser(const QString &userId, const QString &name, uint32_t seconds, const QString &reason);
	void UnbanUser(const QString &userId, const QString &name);
	void DeleteMessage(const QString &messageId);
	void ClearChat();
	void AddModerationActions(QMenu &menu, int number);
	void ShowHelixError(int httpStatus, const QByteArray &body);
	void PollFollows();
	void FollowsArrived(int httpStatus, const QByteArray &body);
	void UpdateEventSub(const QString &room);
	void OpenEventSub(const QUrl &url);
	void EventSubMessage(const QByteArray &text);
	void SubscribeEventSub(const QString &session);
	void EventSubAnswered(const QString &type, int httpStatus);
	void InitEventTimers();
	void EventSubGone();
	void AskForKick();
	void ConnectKick(const QString &typed);
	void LookUpKickChatroom(const QString &slug);
	void OpenKick();
	void KickMessage(const QByteArray &text);
	void HandleKick(const obs_chat_event *event);
	void KickGone();
	void StopKick();
	QString ActivityWho(const QString &display) const;
	void Helix(const QByteArray &verb, const QString &url, const QByteArray &body,
		   const std::function<void(int, const QByteArray &)> &done, bool retried = false);
	void SendTyped();
	void SendChat(const QString &text, bool retried = false);
	void SendFinished(int outcome, const QString &why, int httpStatus, const QString &text, bool canRetry);
	void RetrySendAfterRefresh(const QString &text);
	/* Refreshes the access token, then calls `then` with whether it worked. */
	void RefreshTwitchToken(std::function<void(bool)> then);
	void LoadBadges();
	void LoadBadgeSet(const QString &url, int scope, bool retried);

	void LoadGlobalEmotes();
	void LoadChannelEmotes(const QString &id);
	void LoadEmotes(const QString &url, int provider, int scope);

	void Connect(const QString &typed);
	void Disconnect();
	void OpenSocket();
	void OnReadyRead();
	void OnSocketGone();
	void ScheduleRetry();
	void ChatQuiet();
	void SetStatus(const QString &text, bool error = false);
	/* The channel row shows only while no channel is read. */
	void UpdateChannelUi();
	void AskForChannel();
	void AddChannelActions(QMenu &menu);

	void Handle(const obs_chat_event *event);
	void HandleMessage(const obs_chat_event *event);
	void HandleAlert(const obs_chat_event *event);
	void HandleNotice(const obs_chat_event *event);
	void AppendNote(const QString &text);
	void RemoveLines(const QString &id, const QString &login);
	void Append(Line line);
	QString LineHtml(const Line &line);
	QString PaintedName(const QString &userId, const QString &display, const QString &color);
	QString SevenTvBadgeHtml(const QString &userId) const;

	/* 7TV cosmetics: the channel's EventAPI stream. */
	QNetworkReply *seventvStream = nullptr;
	QByteArray seventvBuffer;
	QTimer *seventvRetry = nullptr;
	QTimer *redrawTimer = nullptr;
	void OpenSevenTvStream();
	void CloseSevenTvStream();
	void OnSevenTvData();
	void Rebuild();

	static QString TextHtml(const obs_chat_event *event);
	QString BadgesHtml(const obs_chat_event *event) const;
	static QString AlertHeadline(const obs_chat_event *event);
	/* An alert as the Activity dock words it, without the name. */
	static QString ActivityText(const obs_chat_event *event);
	static QString HighlightHtml(const QString &headline);
};
