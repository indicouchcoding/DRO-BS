#include "frontend/build/frontend-chat.pch.hpp"

/* DROBS native chat dock: see ChatDock.hpp. */

namespace {

constexpr const char *kHost = "irc.chat.twitch.tv";
constexpr quint16 kTlsPort = 6697;
constexpr quint16 kPlainPort = 6667;
/* Enough scrollback to read back, small enough for an old PC. */
constexpr size_t kMaxLines = 250;
constexpr int kMaxRetrySeconds = 15;
/* Chat quiet this long is asked whether it is still there, and has this
 * long to answer; a new connection gets kChatConnectMs to say something. */
constexpr int kChatQuietMs = 30 * 1000;
constexpr int kChatAnswerMs = 10 * 1000;
constexpr int kChatConnectMs = 20 * 1000;
/* A Helix call on a dead connection must end, not hang. */
constexpr int kHelixTimeoutMs = 15 * 1000;
/* Twitch's raid countdown. */
constexpr int kRaidSeconds = 90;
/* The timeouts in a message's menu. */
constexpr std::array<std::pair<const char *, uint32_t>, 4> kTimeouts = {{{"DROBS.Chat.Mod.Timeout.1m", 60},
									 {"DROBS.Chat.Mod.Timeout.10m", 600},
									 {"DROBS.Chat.Mod.Timeout.1h", 3600},
									 {"DROBS.Chat.Mod.Timeout.1d", 86400}}};
/* Twitch's own chat draws 1x emotes 28 px tall and badges 18 px. */
constexpr int kEmoteSize = 28;
constexpr int kBadgeSize = 18;
/* Animated emotes on screen at once; past this, the first frame shows. */
constexpr qsizetype kMaxMovies = 48;
/* No emote image or API answer is this big. */
constexpr qint64 kMaxDownloadBytes = qint64{4} * 1024 * 1024;
/* No IRC line is this long; anything longer is not IRC. */
constexpr qsizetype kMaxBufferBytes = qsizetype{64} * 1024;
/* New followers show in Activity within this; one small Helix call. */
constexpr int kFollowPollMs = 30 * 1000;
/* EventSub: where it lives, retry ceiling, and message ids kept to drop
 * the repeats Twitch may send. */
constexpr const char *kEventSubUrl = "wss://eventsub.wss.twitch.tv/ws";
constexpr int kMaxEventSubRetrySeconds = 15;
constexpr size_t kEventSubSeenIds = 64;
/* Kick: retry ceiling, and the site logos drawn before each line while
 * Kick chat is on. */
constexpr int kMaxKickRetrySeconds = 15;
constexpr const char *kKickLogo = "qrc:/res/images/drobs-dest-kick.png";
constexpr const char *kTwitchLogo = "qrc:/res/images/drobs-dest-twitch.png";
/* Pages of the user's Twitch emotes to read (Helix sends about 100 each). */
constexpr int kMaxTwitchEmotePages = 9;

QString EmoteUrl(const QString &id)
{
	return QString("https://static-cdn.jtvnw.net/emoticons/v2/%1/default/dark/1.0").arg(id);
}

/* Where chat images may come from: Twitch's CDN (emotes, badges) and the
 * three emote services'. Anything else in a message stays text. */
bool AllowedImageHost(const QString &host)
{
	return host == "static-cdn.jtvnw.net" || host == "cdn.7tv.app" || host == "cdn.betterttv.net" ||
	       host == "cdn.frankerfacez.com" || host == "files.kick.com";
}

/* Badges are drawn smaller than emotes. */
int ImageHeight(const QUrl &url)
{
	return url.path().startsWith("/badges/") ? kBadgeSize : kEmoteSize;
}

QImage Blank(int height)
{
	QImage blank(height, height, QImage::Format_ARGB32);
	blank.fill(Qt::transparent);
	return blank;
}

#ifdef DROBS_TWITCH_CLIENT_ID
constexpr const char *kTwitchClientId = DROBS_TWITCH_CLIENT_ID;
#else
constexpr const char *kTwitchClientId = "";
#endif
/* What the chat dock asks Twitch for: reading and sending chat, the
 * user's emotes for the picker, and, for the Activity dock and the stream
 * info, new followers and editing the title and category; raids, bans and
 * deleting messages. Asked for at once,
 * so a user connects only once. Badge art needs no scope, only a token. */
constexpr const char *kTwitchScopes =
	"chat:read user:write:chat user:read:emotes moderator:read:followers channel:manage:broadcast "
	"channel:read:redemptions channel:read:hype_train channel:read:polls channel:read:predictions "
	"channel:manage:raids moderator:manage:banned_users moderator:manage:chat_messages";

/* Whether a validate answer carries every permission the sign-in asks for;
 * a connection made before one was added doesn't. */
bool HasEveryTwitchScope(const char *json)
{
	const QStringList scopes = QString::fromUtf8(kTwitchScopes).split(' ', Qt::SkipEmptyParts);
	return std::all_of(scopes.begin(), scopes.end(), [json](const QString &scope) {
		return obs_chat_auth_has_scope(json, scope.toUtf8().constData());
	});
}

bool TwitchSignInAvailable()
{
	return obs_chat_auth_valid_client_id(kTwitchClientId);
}

QNetworkRequest FormRequest(const char *url)
{
	QNetworkRequest request{QUrl(url)};
	request.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
	return request;
}

/* An application/x-www-form-urlencoded body. */
QByteArray Form(std::initializer_list<std::pair<const char *, QString>> fields)
{
	QByteArray body;
	for (const auto &[key, value] : fields) {
		if (!body.isEmpty()) {
			body += '&';
		}
		body += QByteArray(key) + '=' + QUrl::toPercentEncoding(value);
	}
	return body;
}

int HttpStatus(QNetworkReply *reply)
{
	return reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
}

/* Takes an owned string from obs-chat. */
QString Take(char *s)
{
	QString out = QString::fromUtf8(s ? s : "");
	obs_chat_string_free(s);
	return out;
}

QString Str(const obs_chat_event *event, int field)
{
	return QString::fromUtf8(obs_chat_event_string(event, field));
}

QString SafeColor(const QString &color)
{
	const QColor c(color);
	if (!c.isValid()) {
		return "#9147ff";
	}
	/* Very dark names are unreadable on dark themes: lift them. */
	if (c.lightness() < 70) {
		return c.lighter(250).name();
	}
	return c.name();
}

ActivityKind ActivityKindOf(const obs_chat_event *event)
{
	switch (obs_chat_event_kind(event)) {
	case OBS_CHAT_EVENT_RAID:
		return ActivityKind::Raid;
	case OBS_CHAT_EVENT_GIFT:
	case OBS_CHAT_EVENT_GIFT_BOMB:
		return ActivityKind::Gift;
	default:
		return ActivityKind::Sub;
	}
}

QString Encoded(const QString &text)
{
	return QString::fromUtf8(QUrl::toPercentEncoding(text));
}

} // namespace

ChatView::ChatView(QWidget *parent) : QTextBrowser(parent)
{
	setOpenExternalLinks(true);
	setReadOnly(true);
	document()->setMaximumBlockCount(static_cast<int>(kMaxLines));
	document()->setDocumentMargin(6);
	/* Twitch's dark chat: its background, text color and line spacing. */
	setStyleSheet("QTextBrowser { background-color: #18181b; color: #efeff1; border: none; }");
	document()->setDefaultStyleSheet("p { margin-top: 3px; margin-bottom: 3px; line-height: 125%; }");
	network = new QNetworkAccessManager(this);
}

void ChatView::SetAnimating(bool on)
{
	animating = on;
	for (QMovie *movie : std::as_const(movies)) {
		movie->setPaused(!on);
	}
}

void ChatView::SetImage(const QUrl &url, const QImage &image)
{
	images.insert(url.toString(), image);
	document()->addResource(QTextDocument::ImageResource, url, image);
}

QVariant ChatView::loadResource(int type, const QUrl &url)
{
	const QString key = url.toString();
	if (type == QTextDocument::ImageResource) {
		auto found = images.constFind(key);
		if (found != images.constEnd()) {
			return *found;
		}
	}
	if (type != QTextDocument::ImageResource || url.scheme() != "https" || !AllowedImageHost(url.host())) {
		return QTextBrowser::loadResource(type, url);
	}

	if (!pending.contains(key)) {
		pending.insert(key);
		QNetworkReply *reply = network->get(QNetworkRequest(url));
		connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64) {
			if (received > kMaxDownloadBytes) {
				reply->abort();
			}
		});
		connect(reply, &QNetworkReply::finished, this, [this, reply, key, url]() {
			reply->deleteLater();
			pending.remove(key);
			Loaded(url, reply->error() == QNetworkReply::NoError ? reply->readAll() : QByteArray());
		});
	}
	return Blank(ImageHeight(url));
}

void ChatView::contextMenuEvent(QContextMenuEvent *event)
{
	const std::unique_ptr<QMenu> menu(createStandardContextMenu(event->pos()));
	const int line = cursorForPosition(event->pos()).block().userState();
	if (extendMenu && line >= 0) {
		extendMenu(*menu, line);
	}
	menu->exec(event->globalPos());
}

void ChatView::Loaded(const QUrl &url, const QByteArray &bytes)
{
	const QString key = url.toString();
	const int height = ImageHeight(url);

	QBuffer probe;
	probe.setData(bytes);
	probe.open(QIODevice::ReadOnly);
	QImageReader reader(&probe);
	const bool animated = reader.supportsAnimation() && reader.imageCount() != 1;

	QImage image = reader.read();
	if (image.isNull()) {
		image = Blank(height);
	} else if (image.height() != height) {
		image = image.scaledToHeight(height, Qt::SmoothTransformation);
	}
	images.insert(key, image);
	document()->addResource(QTextDocument::ImageResource, url, image);

	if (animated && movies.size() < kMaxMovies) {
		auto *buffer = new QBuffer(this);
		buffer->setData(bytes);
		buffer->open(QIODevice::ReadOnly);
		auto *movie = new QMovie(buffer, QByteArray(), this);
		buffer->setParent(movie);
		movie->setCacheMode(QMovie::CacheAll);
		movies.insert(key, movie);
		connect(movie, &QMovie::frameChanged, this, [this, movie, url, height]() {
			QImage frame = movie->currentImage();
			if (frame.isNull()) {
				return;
			}
			if (frame.height() != height) {
				frame = frame.scaledToHeight(height, Qt::SmoothTransformation);
			}
			/* Same size as the first frame: repaint, no relayout. */
			document()->addResource(QTextDocument::ImageResource, url, frame);
			viewport()->update();
		});
		movie->start();
		movie->setPaused(!animating);
	}

	/* Lay the lines out again with the image's real size. */
	document()->markContentsDirty(0, document()->characterCount());
	viewport()->update();
}

ChatDock *ChatDock::Create(OBSBasic *main)
{
	auto *dock = new ChatDock(main);
	main->AddDockWidget(dock, Qt::RightDockWidgetArea);
	/* The saved dock layout shows it again if the user had it open. */
	dock->setVisible(false);
	return dock;
}

ChatDock::ChatDock(OBSBasic *main) : QDockWidget(main)
{
	setObjectName("drobsChatDock");
	setWindowTitle(QTStr("DROBS.Chat"));

	auto *content = new QWidget(this);
	auto *layout = new QVBoxLayout(content);
	layout->setContentsMargins(4, 4, 4, 4);

	/* Only until a channel is read: then the Twitch button's menu changes
	 * or leaves it. */
	channelRow = new QWidget(content);
	auto *top = new QHBoxLayout(channelRow);
	top->setContentsMargins(0, 0, 0, 0);
	channelEdit = new QLineEdit(channelRow);
	channelEdit->setPlaceholderText(QTStr("DROBS.Chat.ChannelPlaceholder"));
	connectButton = new QPushButton(QTStr("DROBS.Chat.Connect"), channelRow);
	top->addWidget(channelEdit, 1);
	top->addWidget(connectButton);
	layout->addWidget(channelRow);

	/* Errors and the first-run intro only. */
	status = new QLabel(content);
	status->setWordWrap(true);
	layout->addWidget(status);

	streamInfo =
		new StreamInfoBar(content, [this](const QByteArray &verb, const QString &url, const QByteArray &body,
						  const StreamInfoBar::Done &done) { Helix(verb, url, body, done); });
	layout->addWidget(streamInfo);
	reconnectNotice = MakeReconnectNotice(content);
	layout->addWidget(reconnectNotice);
	raidBar = MakeRaidBar(content);
	layout->addWidget(raidBar);

	view = new ChatView(content);
	view->extendMenu = [this](QMenu &menu, int number) {
		AddModerationActions(menu, number);
	};
	layout->addWidget(view, 1);

	/* Only the sign-in code and errors: hidden otherwise. */
	twitchStatus = new QLabel(content);
	twitchStatus->setWordWrap(true);
	twitchStatus->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::LinksAccessibleByMouse);
	twitchStatus->setOpenExternalLinks(true);
	twitchStatus->hide();
	layout->addWidget(twitchStatus);

	auto *sendRow = new QHBoxLayout();
	sendRow->setSpacing(4);
	accountButton = new QToolButton(content);
	accountButton->setObjectName("drobsChatAccount");
	accountButton->setIcon(QIcon(":/res/images/drobs-dest-twitch.png"));
	accountButton->setIconSize(QSize(18, 18));
	accountButton->setAutoRaise(true);
	input = new QLineEdit(content);
	input->setMaxLength(500);
	input->setClearButtonEnabled(true);
	emoteButton = new QToolButton(content);
	emoteButton->setObjectName("drobsChatEmotes");
	emoteButton->setIcon(QIcon(":/res/images/drobs-emote.svg"));
	emoteButton->setIconSize(QSize(18, 18));
	emoteButton->setAutoRaise(true);
	emoteButton->setToolTip(QTStr("DROBS.Chat.Emotes"));
	sendRow->addWidget(accountButton);
	sendRow->addWidget(input, 1);
	sendRow->addWidget(emoteButton);
	layout->addLayout(sendRow);
	connect(input, &QLineEdit::returnPressed, this, &ChatDock::SendTyped);
	connect(emoteButton, &QToolButton::clicked, this, &ChatDock::OpenEmotePicker);

	setWidget(content);

	catalog = obs_chat_catalog_new();
	api = new QNetworkAccessManager(this);

	/* Animated emotes cost a repaint each frame: only while the dock is
	 * on screen, and never in low-spec mode. */
	connect(this, &QDockWidget::visibilityChanged, this, [this, main](bool visible) {
		view->SetAnimating(visible && !main->LowSpecMode());
		streamInfo->SetActive(visible);
	});

	seventvRetry = new QTimer(this);
	seventvRetry->setSingleShot(true);
	connect(seventvRetry, &QTimer::timeout, this, &ChatDock::OpenSevenTvStream);
	redrawTimer = new QTimer(this);
	redrawTimer->setSingleShot(true);
	connect(redrawTimer, &QTimer::timeout, this, &ChatDock::Rebuild);

	followTimer = new QTimer(this);
	followTimer->setInterval(kFollowPollMs);
	connect(followTimer, &QTimer::timeout, this, &ChatDock::PollFollows);
	InitEventTimers();

	pollTimer = new QTimer(this);
	pollTimer->setSingleShot(true);
	connect(pollTimer, &QTimer::timeout, this, &ChatDock::PollTwitchToken);
	connect(accountButton, &QToolButton::clicked, this, &ChatDock::AccountClicked);
	config_t *user = App()->GetUserConfig();
	auto saved_string = [user](const char *key) {
		const char *value = config_get_string(user, "DROBS", key);
		return QString::fromUtf8(value ? value : "");
	};
	if (TwitchSignInAvailable()) {
		accessToken = saved_string("TwitchAccessToken");
		refreshToken = saved_string("TwitchRefreshToken");
		twitchLogin = saved_string("TwitchLogin");
		twitchUserId = saved_string("TwitchUserId");
	}
	UpdateTwitchUi();
	UpdateSendUi();
	ValidateTwitch();

	retryTimer = new QTimer(this);
	retryTimer->setSingleShot(true);
	connect(retryTimer, &QTimer::timeout, this, &ChatDock::OpenSocket);

	auto toggle = [this]() {
		if (wanted) {
			Disconnect();
		} else {
			Connect(channelEdit->text());
		}
	};
	connect(connectButton, &QPushButton::clicked, this, toggle);
	connect(channelEdit, &QLineEdit::returnPressed, this, [this]() { Connect(channelEdit->text()); });

	const char *saved = config_get_string(App()->GetUserConfig(), "DROBS", "ChatChannel");
	if (saved && *saved) {
		channelEdit->setText(QString::fromUtf8(saved));
		Connect(channelEdit->text());
	} else {
		UpdateChannelUi();
		SetStatus(QTStr("DROBS.Chat.Intro"));
	}

	const char *savedKick = config_get_string(App()->GetUserConfig(), "DROBS", "KickChannel");
	if (savedKick && *savedKick) {
		ConnectKick(QString::fromUtf8(savedKick));
	}
}

/* EventSub's and Kick chat's keepalive and retry timers. */
void ChatDock::InitEventTimers()
{
	chatWatchdog = new QTimer(this);
	chatWatchdog->setSingleShot(true);
	connect(chatWatchdog, &QTimer::timeout, this, &ChatDock::ChatQuiet);
	eventsubWatchdog = new QTimer(this);
	eventsubWatchdog->setSingleShot(true);
	connect(eventsubWatchdog, &QTimer::timeout, this, [this]() {
		blog(LOG_INFO, "[EventSub] No keepalive; reconnecting");
		EventSubGone();
	});
	kickRetry = new QTimer(this);
	kickRetry->setSingleShot(true);
	connect(kickRetry, &QTimer::timeout, this, &ChatDock::OpenKick);
	kickPing = new QTimer(this);
	kickPing->setSingleShot(true);
	connect(kickPing, &QTimer::timeout, this, [this]() {
		if (kick) {
			kick->SendText(obs_chat_kick_ping());
		}
	});
	kickWatchdog = new QTimer(this);
	kickWatchdog->setSingleShot(true);
	connect(kickWatchdog, &QTimer::timeout, this, [this]() {
		blog(LOG_INFO, "[Kick] No answer; reconnecting");
		KickGone();
	});
	eventsubRetry = new QTimer(this);
	eventsubRetry->setSingleShot(true);
	connect(eventsubRetry, &QTimer::timeout, this, [this]() {
		if (!eventsubFor.isEmpty()) {
			OpenEventSub(QUrl(kEventSubUrl));
		}
	});
}

ChatDock::~ChatDock()
{
	wanted = false;
	if (socket) {
		socket->disconnect(this);
		socket->abort();
	}
	CloseSevenTvStream();
	kickWanted = false;
	if (kick) {
		kick->disconnect(this);
		kick->Close();
	}
	if (eventsub) {
		eventsub->disconnect(this);
		eventsub->Close();
	}
	api->disconnect(this);
	obs_chat_catalog_free(catalog);
	catalog = nullptr;
}

/* Downloads one emote service's list and puts it in the catalog. A channel
 * list that arrives after the user switched channels is dropped. */
void ChatDock::LoadEmotes(const QString &url, int provider, int scope)
{
	QNetworkRequest request{QUrl(url)};
	request.setHeader(QNetworkRequest::UserAgentHeader, "DRO-BS chat");
	QNetworkReply *reply = api->get(request);
	const QString forRoom = roomId;
	connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64) {
		if (received > kMaxDownloadBytes) {
			reply->abort();
		}
	});
	connect(reply, &QNetworkReply::finished, this, [this, reply, url, provider, scope, forRoom]() {
		reply->deleteLater();
		if (!catalog || (scope == OBS_CHAT_SCOPE_CHANNEL && forRoom != roomId)) {
			return;
		}
		if (reply->error() != QNetworkReply::NoError) {
			/* A channel without 7TV, BTTV or FFZ answers 404: that is normal. */
			blog(LOG_DEBUG, "[Chat] %s: %s", url.toUtf8().constData(),
			     reply->errorString().toUtf8().constData());
			return;
		}
		const size_t count = obs_chat_catalog_load(catalog, provider, scope, reply->readAll().constData());
		blog(LOG_INFO, "[Chat] %zu emotes from %s", count, url.toUtf8().constData());
	});
}

void ChatDock::UpdateTwitchUi(const QString &note)
{
	const bool available = TwitchSignInAvailable();
	accountButton->setVisible(available);
	emoteButton->setVisible(available);
	if (!available) {
		twitchStatus->hide();
		return;
	}
	if (!accessToken.isEmpty()) {
		accountButton->setToolTip(QTStr("DROBS.Chat.Twitch.SignedIn").arg(twitchLogin.toHtmlEscaped()));
	} else if (!deviceCode.isEmpty()) {
		accountButton->setToolTip(QTStr("DROBS.Chat.Twitch.Cancel"));
		/* The code stays on screen until the user approves or cancels. */
		return;
	} else {
		accountButton->setToolTip(QTStr("DROBS.Chat.Twitch.Why"));
	}
	/* Signed out shows nothing until something needs saying. */
	twitchStatus->setText(note);
	twitchStatus->setVisible(!note.isEmpty());
}

/* Signed out, it connects; while a code waits, it cancels; signed in, it
 * offers reconnecting (new permissions) and disconnecting. */
void ChatDock::AccountClicked()
{
	if (!deviceCode.isEmpty()) {
		deviceCode.clear();
		pollTimer->stop();
		UpdateTwitchUi();
		return;
	}
	QMenu menu(this);
	if (accessToken.isEmpty()) {
		menu.addAction(QTStr("DROBS.Chat.Twitch.Connect"), this, &ChatDock::StartTwitchSignIn);
	} else {
		menu.addAction(QTStr("DROBS.Chat.Twitch.SignedIn").arg(twitchLogin))->setEnabled(false);
		menu.addSeparator();
		menu.addAction(QTStr("DROBS.Chat.Twitch.Reconnect"), this, &ChatDock::ReconnectTwitch);
		menu.addAction(QTStr("DROBS.Chat.Twitch.SignOut"), this, &ChatDock::SignOutTwitch);
	}
	AddChannelActions(menu);
	menu.exec(accountButton->mapToGlobal(QPoint(0, 0)) - QPoint(0, menu.sizeHint().height()));
}

void ChatDock::OpenEmotePicker()
{
	if (!picker) {
		picker = new EmotePicker(
			this,
			[this](const QString &filter) {
				return Take(obs_chat_catalog_picker(catalog, filter.toUtf8().constData(),
								    EmotePicker::kLimit));
			},
			[this](const QUrl &url) { return view->CachedImage(url); });
		picker->picked = [this](const QString &name) {
			InsertEmote(name);
		};
	}
	/* The user's Twitch emotes, once per user and channel. */
	const QString key = twitchUserId + '/' + roomId + (canReadEmotes ? "/mine" : "/global");
	if (!accessToken.isEmpty() && twitchEmotesFor != key) {
		twitchEmotesFor = key;
		LoadTwitchEmotes();
	}
	picker->Popup(emoteButton->mapToGlobal(QPoint(emoteButton->width(), 0)));
}

void ChatDock::InsertEmote(const QString &name)
{
	const QString before = input->text().left(input->cursorPosition());
	const bool needSpace = !before.isEmpty() && !before.endsWith(' ');
	input->insert((needSpace ? " " : "") + name + ' ');
	input->setFocus();
}

void ChatDock::LoadTwitchEmotes(const QString &cursor, int page, bool retried)
{
	/* An old token can't list the user's emotes: Twitch's global ones. */
	const bool mine = canReadEmotes && !twitchUserId.isEmpty();
	QUrl url(mine ? "https://api.twitch.tv/helix/chat/emotes/user"
		      : "https://api.twitch.tv/helix/chat/emotes/global");
	QUrlQuery query;
	if (mine) {
		query.addQueryItem("user_id", twitchUserId);
		if (!roomId.isEmpty()) {
			query.addQueryItem("broadcaster_id", roomId);
		}
	}
	if (!cursor.isEmpty()) {
		query.addQueryItem("after", cursor);
	}
	url.setQuery(query);
	QNetworkRequest request{url};
	request.setRawHeader("Client-Id", kTwitchClientId);
	request.setRawHeader("Authorization", "Bearer " + accessToken.toUtf8());
	QNetworkReply *reply = api->get(request);
	const QString forKey = twitchEmotesFor;
	connect(reply, &QNetworkReply::finished, this, [this, reply, cursor, page, retried, forKey]() {
		reply->deleteLater();
		TwitchEmotesArrived(reply, forKey, cursor, page, retried);
	});
}

void ChatDock::TwitchEmotesArrived(QNetworkReply *reply, const QString &forKey, const QString &cursor, int page,
				   bool retried)
{
	if (forKey != twitchEmotesFor) {
		return;
	}
	const int httpStatus = HttpStatus(reply);
	if (httpStatus == 401 && !retried) {
		RefreshTwitchToken([this, cursor, page](bool ok) {
			if (ok) {
				LoadTwitchEmotes(cursor, page, true);
			}
		});
		return;
	}
	if (httpStatus != 200) {
		blog(LOG_INFO, "[Chat] Twitch emotes: HTTP %d", httpStatus);
		twitchEmotesFor.clear();
		return;
	}
	char *next = nullptr;
	const size_t count =
		obs_chat_catalog_load_twitch_emotes(catalog, reply->readAll().constData(), page > 0, &next);
	const QString nextCursor = Take(next);
	blog(LOG_INFO, "[Chat] %zu Twitch emotes (page %d)", count, page + 1);
	if (picker && picker->isVisible()) {
		picker->Refill();
	}
	/* A user with many subs has a few pages; stop somewhere sane. */
	if (!nextCursor.isEmpty() && page < kMaxTwitchEmotePages) {
		LoadTwitchEmotes(nextCursor, page + 1);
	}
}

/* A new sign-in, with every permission DRO-BS uses now. */
void ChatDock::ReconnectTwitch()
{
	SignOutTwitch();
	StartTwitchSignIn();
}

QWidget *ChatDock::MakeReconnectNotice(QWidget *parent)
{
	auto *notice = new QWidget(parent);
	notice->setObjectName("drobsReconnectNotice");
	auto *row = new QHBoxLayout(notice);
	row->setContentsMargins(6, 4, 6, 4);
	auto *text = new QLabel(QTStr("DROBS.Chat.Twitch.ReconnectNotice"), notice);
	text->setWordWrap(true);
	auto *button = new QPushButton(QTStr("DROBS.Chat.Twitch.ReconnectButton"), notice);
	row->addWidget(text, 1);
	row->addWidget(button);
	connect(button, &QPushButton::clicked, this, &ChatDock::ReconnectTwitch);
	notice->hide();
	return notice;
}

void ChatDock::UpdateReconnectNotice()
{
	reconnectNotice->setVisible(!accessToken.isEmpty() && twitchChecked && !hasEveryScope);
}

void ChatDock::StartTwitchSignIn()
{
	QNetworkReply *reply = api->post(FormRequest("https://id.twitch.tv/oauth2/device"),
					 Form({{"client_id", kTwitchClientId}, {"scopes", kTwitchScopes}}));
	accountButton->setEnabled(false);
	connect(reply, &QNetworkReply::finished, this, [this, reply]() {
		reply->deleteLater();
		accountButton->setEnabled(true);
		char *code = nullptr, *userCode = nullptr, *uri = nullptr;
		uint64_t interval = 5, expires = 1800;
		const QByteArray body = reply->readAll();
		if (!obs_chat_auth_device(body.constData(), &code, &userCode, &uri, &interval, &expires)) {
			blog(LOG_WARNING, "[Chat] Twitch sign-in: HTTP %d", HttpStatus(reply));
			UpdateTwitchUi(QTStr("DROBS.Chat.Twitch.Failed"));
			return;
		}
		deviceCode = Take(code);
		const QString shownCode = Take(userCode);
		const QString page = Take(uri);
		pollSeconds = static_cast<int>(std::clamp<uint64_t>(interval, 1, 60));
		pollDeadline = QDateTime::currentSecsSinceEpoch() + static_cast<qint64>(expires);
		UpdateTwitchUi();
		twitchStatus->show();
		twitchStatus->setText(
			QTStr("DROBS.Chat.Twitch.Code")
				.arg(QString("<a href=\"%1\">twitch.tv/activate</a>").arg(page.toHtmlEscaped()),
				     QString("<b>%1</b>").arg(shownCode.toHtmlEscaped())));
		/* The page carries the code: the user only has to approve. */
		QDesktopServices::openUrl(QUrl(page));
		pollTimer->start(pollSeconds * 1000);
	});
}

void ChatDock::PollTwitchToken()
{
	if (deviceCode.isEmpty()) {
		return;
	}
	if (QDateTime::currentSecsSinceEpoch() > pollDeadline) {
		deviceCode.clear();
		UpdateTwitchUi(QTStr("DROBS.Chat.Twitch.CodeExpired"));
		return;
	}
	QNetworkReply *reply = api->post(FormRequest("https://id.twitch.tv/oauth2/token"),
					 Form({{"client_id", kTwitchClientId},
					       {"scopes", kTwitchScopes},
					       {"device_code", deviceCode},
					       {"grant_type", "urn:ietf:params:oauth:grant-type:device_code"}}));
	const QString forCode = deviceCode;
	connect(reply, &QNetworkReply::finished, this, [this, reply, forCode]() {
		reply->deleteLater();
		if (forCode != deviceCode) {
			return; /* cancelled */
		}
		char *access = nullptr, *refresh = nullptr;
		uint64_t expires = 0;
		const QByteArray body = reply->readAll();
		const int outcome = obs_chat_auth_token(static_cast<uint16_t>(HttpStatus(reply)), body.constData(),
							&access, &refresh, &expires);
		switch (outcome) {
		case OBS_CHAT_TOKEN_GRANTED:
			deviceCode.clear();
			TwitchGranted(Take(access), Take(refresh));
			return;
		case OBS_CHAT_TOKEN_SLOW_DOWN:
			pollSeconds += 5;
			break;
		case OBS_CHAT_TOKEN_RESTART:
			deviceCode.clear();
			UpdateTwitchUi(QTStr("DROBS.Chat.Twitch.CodeExpired"));
			return;
		case OBS_CHAT_TOKEN_FAILED:
			blog(LOG_INFO, "[Chat] Twitch sign-in poll: %s", Take(access).toUtf8().constData());
			break;
		default:
			break;
		}
		pollTimer->start(pollSeconds * 1000);
	});
}

void ChatDock::TwitchGranted(const QString &access, const QString &refresh)
{
	accessToken = access;
	refreshToken = refresh;
	/* A new connection may bring new scopes: subscribe again. */
	UpdateEventSub(QString());
	config_t *user = App()->GetUserConfig();
	config_set_string(user, "DROBS", "TwitchAccessToken", accessToken.toUtf8().constData());
	config_set_string(user, "DROBS", "TwitchRefreshToken", refreshToken.toUtf8().constData());

	ValidateTwitch();
	UpdateTwitchUi();
	globalBadgesLoaded = false;
	LoadBadges();
}

void ChatDock::SignOutTwitch()
{
	if (!accessToken.isEmpty()) {
		/* Let Twitch forget the token too; the answer does not matter. */
		QNetworkReply *reply = api->post(FormRequest("https://id.twitch.tv/oauth2/revoke"),
						 Form({{"client_id", kTwitchClientId}, {"token", accessToken}}));
		connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
	}
	accessToken.clear();
	refreshToken.clear();
	twitchLogin.clear();
	twitchUserId.clear();
	canSend = false;
	canReadEmotes = false;
	canEditStream = false;
	canReadFollows = false;
	twitchChecked = false;
	hasEveryScope = false;
	canRaid = false;
	canModerate = false;
	EndRaidBar();
	twitchEmotesFor.clear();
	obs_chat_catalog_load_twitch_emotes(catalog, "", false, nullptr);
	config_t *user = App()->GetUserConfig();
	for (const char *key : {"TwitchAccessToken", "TwitchRefreshToken", "TwitchLogin", "TwitchUserId"}) {
		config_remove_value(user, "DROBS", key);
	}
	obs_chat_catalog_load_badges(catalog, OBS_CHAT_SCOPE_GLOBAL, "");
	obs_chat_catalog_load_badges(catalog, OBS_CHAT_SCOPE_CHANNEL, "");
	globalBadgesLoaded = false;
	UpdateTwitchUi();
	UpdateSendUi();
}

void ChatDock::SendTyped()
{
	const QString text = input->text();
	if (text.trimmed().isEmpty()) {
		return;
	}
	if (RunCommand(text)) {
		input->clear();
	} else {
		SendChat(text);
	}
}

void ChatDock::ValidateTwitch(bool retried)
{
	if (accessToken.isEmpty()) {
		return;
	}
	QNetworkRequest request{QUrl("https://id.twitch.tv/oauth2/validate")};
	request.setRawHeader("Authorization", "OAuth " + accessToken.toUtf8());
	QNetworkReply *reply = api->get(request);
	connect(reply, &QNetworkReply::finished, this, [this, reply, retried]() {
		reply->deleteLater();
		const int status = HttpStatus(reply);
		const QByteArray body = reply->readAll();
		if (status == 401 && !retried && !refreshToken.isEmpty()) {
			RefreshTwitchToken([this](bool ok) {
				if (ok) {
					ValidateTwitch(true);
				}
			});
			return;
		}
		char *id = nullptr, *login = nullptr;
		if (obs_chat_auth_validate(body.constData(), &id, &login)) {
			twitchUserId = Take(id);
			twitchLogin = Take(login);
			canSend = obs_chat_auth_has_scope(body.constData(), "user:write:chat");
			canEditStream = obs_chat_auth_has_scope(body.constData(), "channel:manage:broadcast");
			canReadFollows = obs_chat_auth_has_scope(body.constData(), "moderator:read:followers");
			canReadEmotes = obs_chat_auth_has_scope(body.constData(), "user:read:emotes");
			canRaid = obs_chat_auth_has_scope(body.constData(), "channel:manage:raids");
			canModerate = obs_chat_auth_has_scope(body.constData(), "moderator:manage:banned_users") &&
				      obs_chat_auth_has_scope(body.constData(), "moderator:manage:chat_messages");
			hasEveryScope = HasEveryTwitchScope(body.constData());
			twitchChecked = true;
			config_t *user = App()->GetUserConfig();
			config_set_string(user, "DROBS", "TwitchLogin", twitchLogin.toUtf8().constData());
			config_set_string(user, "DROBS", "TwitchUserId", twitchUserId.toUtf8().constData());
			/* Signed in with no channel chosen: read your own (not after
			 * the user left chat on purpose). */
			if (!wanted && !twitchLogin.isEmpty() && !config_get_bool(user, "DROBS", "ChatLeft")) {
				Connect(twitchLogin);
			}
		}
		UpdateTwitchUi();
		UpdateSendUi();
	});
}

bool ChatDock::OwnChannel() const
{
	return !accessToken.isEmpty() && wanted && !roomId.isEmpty() && roomId == twitchUserId;
}

/* The stream info needs a token; it edits only the user's own channel. */
void ChatDock::UpdateStreamInfo()
{
	const bool signedIn = !accessToken.isEmpty();
	const bool own = OwnChannel();
	QString whyNoEdit;
	if (twitchChecked) {
		whyNoEdit = own ? QTStr("DROBS.StreamInfo.Edit.Reconnect") : QTStr("DROBS.StreamInfo.Edit.NotYours");
	}
	streamInfo->SetChannel(signedIn && wanted ? roomId : QString(), own && canEditStream, whyNoEdit);
	UpdateReconnectNotice();

	/* Follows: the user's own channel, with moderator:read:followers. */
	const QString followKey = own && canReadFollows ? roomId : QString();
	if (own && !canReadFollows && !followHintLogged) {
		followHintLogged = true;
		blog(LOG_INFO, "[Chat] Follows: reconnect Twitch (moderator:read:followers) to show them in Activity");
	}
	if (followKey != followsFor) {
		followsFor = followKey;
		newestFollow = -1;
		followTimer->stop();
		if (!followKey.isEmpty()) {
			PollFollows();
			followTimer->start();
		}
	}
	UpdateEventSub(own ? roomId : QString());
}

/* EventSub on the user's own channel (the token must be the broadcaster's). */
void ChatDock::UpdateEventSub(const QString &room)
{
	if (room == eventsubFor) {
		return;
	}
	eventsubFor = room;
	eventsubRetry->stop();
	eventsubWatchdog->stop();
	if (eventsub) {
		eventsub->disconnect(this);
		eventsub->Close();
		eventsub->deleteLater();
		eventsub = nullptr;
	}
	eventsubMoved = false;
	eventsubRetrySeconds = 2;
	if (!room.isEmpty()) {
		OpenEventSub(QUrl(kEventSubUrl));
	}
}

void ChatDock::OpenEventSub(const QUrl &url)
{
	if (eventsub) {
		eventsub->disconnect(this);
		eventsub->Close();
		eventsub->deleteLater();
	}
	eventsub = new WebSocketClient(this);
	connect(eventsub, &WebSocketClient::TextMessage, this, &ChatDock::EventSubMessage);
	connect(eventsub, &WebSocketClient::Closed, this, &ChatDock::EventSubGone);
	/* Twitch closes a connection with no subscriptions after 10 s; the
	 * welcome says the real keepalive. */
	eventsubWatchdog->start(20 * 1000);
	eventsub->Open(url);
}

void ChatDock::EventSubGone()
{
	eventsubWatchdog->stop();
	if (eventsub) {
		eventsub->disconnect(this);
		eventsub->Close();
		eventsub->deleteLater();
		eventsub = nullptr;
	}
	if (eventsubFor.isEmpty() || eventsubRetry->isActive()) {
		return;
	}
	eventsubMoved = false;
	blog(LOG_INFO, "[EventSub] Disconnected; retrying in %d s", eventsubRetrySeconds);
	eventsubRetry->start(eventsubRetrySeconds * 1000);
	eventsubRetrySeconds = std::min(eventsubRetrySeconds * 2, kMaxEventSubRetrySeconds);
}

void ChatDock::EventSubMessage(const QByteArray &text)
{
	char *id = nullptr, *a = nullptr, *b = nullptr, *c = nullptr;
	int64_t number = 0;
	const int kind = obs_chat_eventsub_parse(text.constData(), &id, &a, &b, &c, &number);
	const QString messageId = Take(id), first = Take(a), second = Take(b), third = Take(c);

	if (!messageId.isEmpty()) {
		if (std::find(eventsubSeen.begin(), eventsubSeen.end(), messageId) != eventsubSeen.end()) {
			return;
		}
		eventsubSeen.push_back(messageId);
		if (eventsubSeen.size() > kEventSubSeenIds) {
			eventsubSeen.pop_front();
		}
	}
	/* Any message proves the connection; keepalives fill the quiet. */
	if (eventsubWatchdog->isActive()) {
		eventsubWatchdog->start();
	}

	switch (kind) {
	case OBS_CHAT_EVENTSUB_WELCOME:
		eventsubRetrySeconds = 2;
		eventsubWatchdog->start(static_cast<int>(number + 10) * 1000);
		if (eventsubMoved) {
			eventsubMoved = false;
		} else {
			SubscribeEventSub(first);
		}
		break;
	case OBS_CHAT_EVENTSUB_RECONNECT:
		blog(LOG_INFO, "[EventSub] Moving to a new connection");
		eventsubMoved = true;
		OpenEventSub(QUrl(first));
		break;
	case OBS_CHAT_EVENTSUB_REVOKED:
		blog(LOG_WARNING, "[EventSub] %s revoked; reconnect Twitch", first.toUtf8().constData());
		break;
	case OBS_CHAT_EVENTSUB_FOLLOW:
		emit Activity(ActivityKind::Follow, first, QTStr("DROBS.Activity.Follow"));
		break;
	case OBS_CHAT_EVENTSUB_REDEMPTION: {
		const QString points = QLocale().toString(static_cast<qlonglong>(number));
		emit Activity(ActivityKind::Redemption, first,
			      third.isEmpty() ? QTStr("DROBS.Activity.Redeemed").arg(second, points)
					      : QTStr("DROBS.Activity.RedeemedWith").arg(second, points, third));
		break;
	}
	case OBS_CHAT_EVENTSUB_HYPE_TRAIN_BEGIN:
		emit Activity(ActivityKind::HypeTrain, QTStr("DROBS.Activity.HypeTrain"),
			      QTStr("DROBS.Activity.HypeTrainBegin"));
		break;
	case OBS_CHAT_EVENTSUB_HYPE_TRAIN_END:
		emit Activity(ActivityKind::HypeTrain, QTStr("DROBS.Activity.HypeTrain"),
			      QTStr("DROBS.Activity.HypeTrainEnd").arg(static_cast<qlonglong>(number)));
		break;
	case OBS_CHAT_EVENTSUB_POLL_BEGIN:
		emit Activity(ActivityKind::Poll, QTStr("DROBS.Activity.Poll"),
			      QTStr("DROBS.Activity.Started").arg(first));
		break;
	case OBS_CHAT_EVENTSUB_POLL_END:
		emit Activity(ActivityKind::Poll, QTStr("DROBS.Activity.Poll"),
			      QTStr("DROBS.Activity.Won").arg(first, second));
		break;
	case OBS_CHAT_EVENTSUB_PREDICTION_BEGIN:
		emit Activity(ActivityKind::Prediction, QTStr("DROBS.Activity.Prediction"),
			      QTStr("DROBS.Activity.Started").arg(first));
		break;
	case OBS_CHAT_EVENTSUB_PREDICTION_END:
		emit Activity(ActivityKind::Prediction, QTStr("DROBS.Activity.Prediction"),
			      second.isEmpty() ? QTStr("DROBS.Activity.Canceled").arg(first)
					       : QTStr("DROBS.Activity.Won").arg(first, second));
		break;
	default:
		break;
	}
}

/* Twitch's answer to one subscription. */
void ChatDock::EventSubAnswered(const QString &type, int httpStatus)
{
	if (httpStatus == 202 || httpStatus == 409) {
		blog(LOG_INFO, "[EventSub] Watching %s", type.toUtf8().constData());
		if (type == "channel.follow") {
			followTimer->stop();
		}
		return;
	}
	blog(LOG_INFO, "[EventSub] %s: HTTP %d", type.toUtf8().constData(), httpStatus);
	if ((httpStatus == 401 || httpStatus == 403) && !eventsubHintLogged) {
		eventsubHintLogged = true;
		blog(LOG_WARNING, "[EventSub] Reconnect Twitch to show redemptions, hype "
				  "trains, polls and predictions in Activity");
	}
}

/* Asks Helix for every event Activity shows; a missing scope (a connection
 * from before EventSub) skips that one. Follows stop polling once live. */
void ChatDock::SubscribeEventSub(const QString &session)
{
	const QString room = eventsubFor;
	const QString listing = Take(obs_chat_eventsub_subscriptions(
		room.toUtf8().constData(), twitchUserId.toUtf8().constData(), session.toUtf8().constData()));
	const QStringList requests = listing.split('\n', Qt::SkipEmptyParts);
	for (const QString &line : requests) {
		const qsizetype tab = line.indexOf('\t');
		const QString type = line.left(tab);
		Helix("POST", "https://api.twitch.tv/helix/eventsub/subscriptions", line.mid(tab + 1).toUtf8(),
		      [this, room, type](int httpStatus, const QByteArray &) {
			      if (room == eventsubFor) {
				      EventSubAnswered(type, httpStatus);
			      }
		      });
	}
}

/* New follows into Activity; the first look brings the newest few. */
void ChatDock::FollowsArrived(int httpStatus, const QByteArray &body)
{
	if (httpStatus == 401 || httpStatus == 403) {
		/* Not allowed (an older connection): stop asking. */
		blog(LOG_WARNING, "[Chat] Follows: HTTP %d, reconnect Twitch to show them in Activity", httpStatus);
		followTimer->stop();
		return;
	}
	if (httpStatus != 200) {
		blog(LOG_INFO, "[Chat] Follows: HTTP %d", httpStatus);
		return;
	}
	const bool first = newestFollow < 0;
	int64_t newest = newestFollow;
	const QString listing = Take(obs_chat_new_follows(body.constData(), &newest));
	newestFollow = newest;
	const QStringList follows = listing.split('\n', Qt::SkipEmptyParts);
	for (const QString &line : follows) {
		const qsizetype tab = line.indexOf('\t');
		emit Activity(ActivityKind::Follow, line.mid(tab + 1), QTStr("DROBS.Activity.Follow"),
			      line.left(tab).toLongLong());
	}
	if (first) {
		blog(LOG_INFO, "[Chat] Follows: watching, %lld recent", static_cast<long long>(follows.size()));
	}
}

/* The newest followers; obs-chat keeps those since the last look. */
void ChatDock::PollFollows()
{
	if (followsFor.isEmpty()) {
		return;
	}
	const QString forRoom = followsFor;
	Helix("GET", "https://api.twitch.tv/helix/channels/followers?first=20&broadcaster_id=" + forRoom, QByteArray(),
	      [this, forRoom](int httpStatus, const QByteArray &body) {
		      if (forRoom != followsFor) {
			      return;
		      }
		      FollowsArrived(httpStatus, body);
	      });
}

void ChatDock::UpdateSendUi()
{
	UpdateStreamInfo();
	/* Builds without a Twitch app can only read chat. */
	input->setVisible(TwitchSignInAvailable());
	QString hint;
	if (accessToken.isEmpty()) {
		hint = QTStr("DROBS.Chat.Send.SignIn");
	} else if (!canSend) {
		hint = QTStr("DROBS.Chat.Send.Reconnect");
	} else if (!wanted || roomId.isEmpty()) {
		hint = QTStr("DROBS.Chat.Send.NoChannel");
	} else {
		hint = QTStr("DROBS.Chat.Send.Placeholder").arg(channel);
	}
	input->setPlaceholderText(hint);
	input->setEnabled(!accessToken.isEmpty() && canSend && wanted && !roomId.isEmpty() && !sending);
}

/* Sends as the signed-in user (Helix Send Chat Message). Twitch echoes the
 * message back over the chat connection, so it shows up like any other. */
void ChatDock::SendChat(const QString &text, bool retried)
{
	char *body = obs_chat_send_body(roomId.toUtf8().constData(), twitchUserId.toUtf8().constData(),
					text.toUtf8().constData());
	if (!body) {
		return;
	}
	QNetworkRequest request{QUrl("https://api.twitch.tv/helix/chat/messages")};
	request.setRawHeader("Authorization", "Bearer " + accessToken.toUtf8());
	request.setRawHeader("Client-Id", kTwitchClientId);
	request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
	request.setTransferTimeout(kHelixTimeoutMs);
	QNetworkReply *reply = api->post(request, Take(body).toUtf8());
	sending = true;
	UpdateSendUi();
	const QString forRoom = roomId;
	connect(reply, &QNetworkReply::finished, this, [this, reply, text, retried, forRoom]() {
		reply->deleteLater();
		sending = false;
		char *reason = nullptr;
		const QByteArray answer = reply->readAll();
		const int status = HttpStatus(reply);
		const int outcome = obs_chat_send_result(static_cast<uint16_t>(status), answer.constData(), &reason);
		const bool canRetry = !retried && forRoom == roomId;
		SendFinished(outcome, Take(reason), status, text, canRetry);
	});
}

void ChatDock::SendFinished(int outcome, const QString &why, int httpStatus, const QString &text, bool canRetry)
{
	switch (outcome) {
	case OBS_CHAT_SEND_SENT:
		/* Keep anything typed while it was sending. */
		if (input->text() == text) {
			input->clear();
		}
		break;
	case OBS_CHAT_SEND_DROPPED:
		AppendNote(QTStr("DROBS.Chat.Send.Dropped").arg(why));
		break;
	case OBS_CHAT_SEND_UNAUTHORIZED:
		if (canRetry) {
			RetrySendAfterRefresh(text);
		} else {
			AppendNote(QTStr("DROBS.Chat.Twitch.Expired"));
		}
		break;
	case OBS_CHAT_SEND_MISSING_SCOPE:
		canSend = false;
		AppendNote(QTStr("DROBS.Chat.Send.Reconnect"));
		break;
	default:
		AppendNote(QTStr("DROBS.Chat.Send.Failed").arg(why.isEmpty() ? QString::number(httpStatus) : why));
		break;
	}
	UpdateSendUi();
	if (input->isEnabled()) {
		input->setFocus();
	}
}

void ChatDock::RetrySendAfterRefresh(const QString &text)
{
	RefreshTwitchToken([this, text](bool ok) {
		if (ok) {
			SendChat(text, true);
		} else {
			AppendNote(QTStr("DROBS.Chat.Twitch.Expired"));
		}
	});
}

/* A Helix request as the signed-in user; a 401 refreshes the token once. */
void ChatDock::Helix(const QByteArray &verb, const QString &url, const QByteArray &body,
		     const std::function<void(int, const QByteArray &)> &done, bool retried)
{
	if (accessToken.isEmpty()) {
		done(401, QByteArray());
		return;
	}
	QNetworkRequest request{QUrl(url)};
	request.setRawHeader("Client-Id", kTwitchClientId);
	request.setRawHeader("Authorization", "Bearer " + accessToken.toUtf8());
	if (!body.isEmpty()) {
		request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
	}
	request.setTransferTimeout(kHelixTimeoutMs);
	QNetworkReply *reply = api->sendCustomRequest(request, verb, body);
	connect(reply, &QNetworkReply::finished, this, [this, reply, verb, url, body, done, retried]() {
		reply->deleteLater();
		const int httpStatus = HttpStatus(reply);
		if (httpStatus == 401 && !retried) {
			RefreshTwitchToken([this, verb, url, body, done](bool ok) {
				if (ok) {
					Helix(verb, url, body, done, true);
				} else {
					done(401, QByteArray());
				}
			});
			return;
		}
		done(httpStatus, reply->readAll());
	});
}

void ChatDock::RefreshTwitchToken(std::function<void(bool)> then)
{
	refreshWaiters.push_back(std::move(then));
	if (refreshing) {
		return;
	}
	auto finish = [this](bool ok) {
		refreshing = false;
		auto waiters = std::move(refreshWaiters);
		refreshWaiters.clear();
		for (auto &w : waiters) {
			w(ok);
		}
	};
	if (refreshToken.isEmpty()) {
		SignOutTwitch();
		UpdateTwitchUi(QTStr("DROBS.Chat.Twitch.Expired"));
		finish(false);
		return;
	}
	refreshing = true;
	QNetworkReply *reply =
		api->post(FormRequest("https://id.twitch.tv/oauth2/token"), Form({{"client_id", kTwitchClientId},
										  {"grant_type", "refresh_token"},
										  {"refresh_token", refreshToken}}));
	connect(reply, &QNetworkReply::finished, this, [this, reply, finish]() {
		reply->deleteLater();
		char *access = nullptr, *refresh = nullptr;
		uint64_t expires = 0;
		const QByteArray body = reply->readAll();
		const int outcome = obs_chat_auth_token(static_cast<uint16_t>(HttpStatus(reply)), body.constData(),
							&access, &refresh, &expires);
		if (outcome == OBS_CHAT_TOKEN_GRANTED) {
			accessToken = Take(access);
			const QString newRefresh = Take(refresh);
			if (!newRefresh.isEmpty()) {
				refreshToken = newRefresh;
			}
			config_t *user = App()->GetUserConfig();
			config_set_string(user, "DROBS", "TwitchAccessToken", accessToken.toUtf8().constData());
			config_set_string(user, "DROBS", "TwitchRefreshToken", refreshToken.toUtf8().constData());
			finish(true);
			return;
		}
		obs_chat_string_free(access);
		if (outcome == OBS_CHAT_TOKEN_RESTART) {
			/* A public client's refresh token lasts 30 days. */
			SignOutTwitch();
			UpdateTwitchUi(QTStr("DROBS.Chat.Twitch.Expired"));
		}
		finish(false);
	});
}

void ChatDock::LoadBadges()
{
	if (accessToken.isEmpty()) {
		return;
	}
	if (!globalBadgesLoaded) {
		globalBadgesLoaded = true;
		LoadBadgeSet("https://api.twitch.tv/helix/chat/badges/global", OBS_CHAT_SCOPE_GLOBAL, false);
	}
	if (!roomId.isEmpty()) {
		LoadBadgeSet("https://api.twitch.tv/helix/chat/badges?broadcaster_id=" + roomId, OBS_CHAT_SCOPE_CHANNEL,
			     false);
	}
}

void ChatDock::LoadBadgeSet(const QString &url, int scope, bool retried)
{
	QNetworkRequest request{QUrl(url)};
	request.setRawHeader("Client-Id", kTwitchClientId);
	request.setRawHeader("Authorization", "Bearer " + accessToken.toUtf8());
	QNetworkReply *reply = api->get(request);
	const QString forRoom = roomId;
	connect(reply, &QNetworkReply::finished, this, [this, reply, url, scope, retried, forRoom]() {
		reply->deleteLater();
		if (!catalog || (scope == OBS_CHAT_SCOPE_CHANNEL && forRoom != roomId)) {
			return;
		}
		const int status = HttpStatus(reply);
		if (status == 401 && !retried) {
			RefreshTwitchToken([this, url, scope](bool ok) {
				if (ok) {
					LoadBadgeSet(url, scope, true);
				}
			});
			return;
		}
		if (status != 200) {
			blog(LOG_INFO, "[Chat] Twitch badges: HTTP %d", status);
			return;
		}
		const size_t count = obs_chat_catalog_load_badges(catalog, scope, reply->readAll().constData());
		blog(LOG_INFO, "[Chat] %zu Twitch badge versions (%s)", count,
		     scope == OBS_CHAT_SCOPE_GLOBAL ? "global" : "channel");
	});
}

void ChatDock::LoadGlobalEmotes()
{
	if (globalsLoaded) {
		return;
	}
	globalsLoaded = true;
	LoadEmotes("https://7tv.io/v3/emote-sets/global", OBS_CHAT_PROVIDER_7TV, OBS_CHAT_SCOPE_GLOBAL);
	LoadEmotes("https://api.betterttv.net/3/cached/emotes/global", OBS_CHAT_PROVIDER_BTTV, OBS_CHAT_SCOPE_GLOBAL);
	LoadEmotes("https://api.frankerfacez.com/v1/set/global", OBS_CHAT_PROVIDER_FFZ, OBS_CHAT_SCOPE_GLOBAL);
}

void ChatDock::LoadChannelEmotes(const QString &id)
{
	roomId = id;
	UpdateSendUi();
	for (int provider : {OBS_CHAT_PROVIDER_7TV, OBS_CHAT_PROVIDER_BTTV, OBS_CHAT_PROVIDER_FFZ}) {
		obs_chat_catalog_load(catalog, provider, OBS_CHAT_SCOPE_CHANNEL, "");
	}
	obs_chat_catalog_load_badges(catalog, OBS_CHAT_SCOPE_CHANNEL, "");
	obs_chat_catalog_clear_7tv_users(catalog);
	CloseSevenTvStream();
	if (id.isEmpty()) {
		return;
	}
	LoadEmotes("https://7tv.io/v3/users/twitch/" + id, OBS_CHAT_PROVIDER_7TV, OBS_CHAT_SCOPE_CHANNEL);
	LoadEmotes("https://api.betterttv.net/3/cached/users/twitch/" + id, OBS_CHAT_PROVIDER_BTTV,
		   OBS_CHAT_SCOPE_CHANNEL);
	LoadEmotes("https://api.frankerfacez.com/v1/room/id/" + id, OBS_CHAT_PROVIDER_FFZ, OBS_CHAT_SCOPE_CHANNEL);
	LoadBadges();
	OpenSevenTvStream();
}

void ChatDock::SetStatus(const QString &text, bool error)
{
	status->setText(text);
	status->setStyleSheet(error ? "color: rgb(220, 60, 60);" : QString());
	/* "Reading #channel" says what the dock already shows. */
	status->setVisible(error || !wanted);
}

void ChatDock::UpdateChannelUi()
{
	/* A build without the Twitch button keeps the row: it is the only way
	 * to change channels there. */
	channelRow->setVisible(!wanted || !TwitchSignInAvailable());
	connectButton->setText(QTStr(wanted ? "DROBS.Chat.Disconnect" : "DROBS.Chat.Connect"));
	channelEdit->setEnabled(!wanted);
}

void ChatDock::AskForChannel()
{
	bool ok = false;
	const QString typed = QInputDialog::getText(this, QTStr("DROBS.Chat.ChangeChannel"),
						    QTStr("DROBS.Chat.ChannelPlaceholder"), QLineEdit::Normal, channel,
						    &ok);
	if (ok && !typed.trimmed().isEmpty()) {
		Connect(typed);
	}
}

/* Changing and leaving the channel read, under the account items. */
void ChatDock::AddChannelActions(QMenu &menu)
{
	menu.addSeparator();
	if (kickWanted) {
		menu.addAction(QTStr("DROBS.Chat.Kick.Change"), this, &ChatDock::AskForKick);
		menu.addAction(QTStr("DROBS.Chat.Kick.Stop").arg(kickChannel), this, &ChatDock::StopKick);
	} else {
		menu.addAction(QIcon(":/res/images/drobs-dest-kick.png"), QTStr("DROBS.Chat.Kick.Add"), this,
			       &ChatDock::AskForKick);
	}
	if (OwnChannel()) {
		menu.addSeparator();
		menu.addAction(QTStr("DROBS.Chat.Raid.Start"), this, &ChatDock::AskForRaid);
	}
	if (!wanted) {
		return;
	}
	menu.addSeparator();
	menu.addAction(QTStr("DROBS.Chat.ChangeChannel"), this, &ChatDock::AskForChannel);
	menu.addAction(QTStr("DROBS.Chat.Leave").arg(channel), this, [this]() {
		Disconnect();
		config_t *user = App()->GetUserConfig();
		config_remove_value(user, "DROBS", "ChatChannel");
		config_set_bool(user, "DROBS", "ChatLeft", true);
	});
}

void ChatDock::Connect(const QString &typed)
{
	char *normalized = obs_chat_normalize_channel(typed.toUtf8().constData());
	if (!normalized) {
		SetStatus(QTStr("DROBS.Chat.BadChannel"), true);
		return;
	}
	channel = QString::fromUtf8(normalized);
	obs_chat_string_free(normalized);

	channelEdit->setText(channel);
	config_set_string(App()->GetUserConfig(), "DROBS", "ChatChannel", channel.toUtf8().constData());
	config_set_bool(App()->GetUserConfig(), "DROBS", "ChatLeft", false);

	Disconnect();
	wanted = true;
	retrySeconds = 2;
	useTls = QSslSocket::supportsSsl();
	UpdateChannelUi();
	lines.clear();
	view->clear();
	LoadChannelEmotes(QString());
	LoadGlobalEmotes();
	OpenSocket();
}

void ChatDock::Disconnect()
{
	wanted = false;
	chatLost = false;
	retryTimer->stop();
	chatWatchdog->stop();
	EndRaidBar();
	if (socket) {
		socket->disconnect(this);
		socket->abort();
		socket->deleteLater();
		socket = nullptr;
	}
	buffer.clear();
	CloseSevenTvStream();
	UpdateSendUi();
	UpdateChannelUi();
	if (!channel.isEmpty()) {
		SetStatus(QTStr("DROBS.Chat.Disconnected"));
	}
}

void ChatDock::OpenSocket()
{
	if (!wanted) {
		return;
	}
	if (socket) {
		socket->disconnect(this);
		socket->abort();
		socket->deleteLater();
	}
	buffer.clear();

	socket = new QSslSocket(this);
	SetStatus(QTStr("DROBS.Chat.Connecting").arg(channel));
	/* Nothing to ask yet: silence now means it never connected. */
	chatAsked = true;
	chatWatchdog->start(kChatConnectMs);

	connect(socket, &QSslSocket::readyRead, this, &ChatDock::OnReadyRead);
	connect(socket, &QSslSocket::disconnected, this, &ChatDock::OnSocketGone);
	connect(socket, &QSslSocket::errorOccurred, this, [this](QAbstractSocket::SocketError error) {
		blog(LOG_INFO, "[Chat] Connection error: %s", socket->errorString().toUtf8().constData());
		/* A build whose TLS backend cannot talk to Twitch: use plain IRC. */
		if (useTls && error == QAbstractSocket::SslHandshakeFailedError) {
			useTls = false;
		} else if (!useTls) {
			/* Maybe the handshake only failed with the line. */
			useTls = QSslSocket::supportsSsl();
		}
		OnSocketGone();
	});

	auto login = [this]() {
		/* A random reader number, as Twitch's own anonymous viewers use. */
		const uint32_t number = 10000u + QRandomGenerator::global()->bounded(80000u);
		char *text = obs_chat_anonymous_login(channel.toUtf8().constData(), number);
		if (text) {
			socket->write(text);
			obs_chat_string_free(text);
		}
	};

	if (useTls) {
		connect(socket, &QSslSocket::encrypted, this, login);
		socket->connectToHostEncrypted(kHost, kTlsPort);
	} else {
		/* No TLS backend in this build: chat is public and read-only, so
		 * plain IRC still works. */
		connect(socket, &QSslSocket::connected, this, login);
		socket->connectToHost(kHost, kPlainPort);
	}
}

void ChatDock::OnSocketGone()
{
	if (!wanted) {
		return;
	}
	chatWatchdog->stop();
	chatLost = true;
	if (socket) {
		socket->disconnect(this);
		socket->abort();
		socket->deleteLater();
		socket = nullptr;
	}
	ScheduleRetry();
}

/* When the internet drops, the connection just goes silent. */
void ChatDock::ChatQuiet()
{
	if (!wanted || !socket) {
		return;
	}
	if (!chatAsked) {
		chatAsked = true;
		socket->write("PING :drobs\r\n");
		chatWatchdog->start(kChatAnswerMs);
		return;
	}
	blog(LOG_INFO, "[Chat] No answer from Twitch; reconnecting");
	OnSocketGone();
}

void ChatDock::ScheduleRetry()
{
	if (retryTimer->isActive()) {
		return;
	}
	SetStatus(QTStr("DROBS.Chat.Retrying").arg(retrySeconds), true);
	retryTimer->start(retrySeconds * 1000);
	retrySeconds = std::min(retrySeconds * 2, kMaxRetrySeconds);
}

void ChatDock::OnReadyRead()
{
	buffer += socket->readAll();
	chatAsked = false;
	chatWatchdog->start(kChatQuietMs);
	qsizetype end;
	while ((end = buffer.indexOf("\r\n")) >= 0) {
		const QByteArray line = buffer.left(end);
		buffer.remove(0, end + 2);
		if (line.isEmpty()) {
			continue;
		}
		obs_chat_event *event = obs_chat_parse_twitch_with(line.constData(), catalog);
		if (event) {
			Handle(event);
			obs_chat_event_free(event);
		}
		if (!socket) {
			/* Handle() reconnected. */
			return;
		}
	}
	/* A runaway line is not IRC. */
	if (buffer.size() > kMaxBufferBytes) {
		buffer.clear();
	}
}

QString ChatDock::BadgesHtml(const obs_chat_event *event) const
{
	QString html;
	const QStringList versions = Str(event, OBS_CHAT_FIELD_BADGE_VERSIONS).split(',', Qt::SkipEmptyParts);
	QStringList drawn;
	for (const QString &key : versions) {
		char *title = nullptr;
		char *url = obs_chat_catalog_badge(catalog, key.toUtf8().constData(), &title);
		if (url) {
			html += QString("<img src=\"%1\" height=\"%2\" title=\"%3\" style=\"vertical-align:middle\"> ")
					.arg(QString::fromUtf8(url).toHtmlEscaped())
					.arg(kBadgeSize)
					.arg(QString::fromUtf8(title).toHtmlEscaped());
			drawn << key.section('/', 0, 0);
		}
		obs_chat_string_free(url);
		obs_chat_string_free(title);
	}

	/* Without badge art (Twitch not connected yet), a glyph for the
	 * badges that matter most. */
	const QStringList badges = Str(event, OBS_CHAT_FIELD_BADGES).split(',', Qt::SkipEmptyParts);
	auto add = [&](const char *badge, const char *glyph, const char *color, const char *tip) {
		if (badges.contains(badge) && !drawn.contains(badge)) {
			html += QString("<span style=\"color:%1\" title=\"%2\">%3</span> ")
					.arg(color, QTStr(tip), QString::fromUtf8(glyph));
		}
	};
	add("broadcaster", "▶", "#e91916", "DROBS.Chat.Badge.Broadcaster");
	add("moderator", "⚔", "#00ad03", "DROBS.Chat.Badge.Moderator");
	add("vip", "◆", "#e005b9", "DROBS.Chat.Badge.Vip");
	add("subscriber", "★", "#8205b4", "DROBS.Chat.Badge.Subscriber");
	return html;
}

QString ChatDock::TextHtml(const obs_chat_event *event)
{
	QString html;
	const size_t count = obs_chat_event_segment_count(event);
	for (size_t i = 0; i < count; i++) {
		int kind = OBS_CHAT_SEGMENT_TEXT;
		const char *piece = obs_chat_event_segment(event, i, &kind);
		if (!piece) {
			break;
		}
		const QString name = QString::fromUtf8(obs_chat_event_segment_name(event, i)).toHtmlEscaped();
		if (kind == OBS_CHAT_SEGMENT_EMOTE || kind == OBS_CHAT_SEGMENT_THIRD_PARTY) {
			const QString url = kind == OBS_CHAT_SEGMENT_EMOTE ? EmoteUrl(QString::fromUtf8(piece))
									   : QString::fromUtf8(piece);
			html += QString("<img src=\"%1\" height=\"%2\" title=\"%3\" alt=\"%3\" "
					"style=\"vertical-align:middle\">")
					.arg(url.toHtmlEscaped())
					.arg(kEmoteSize)
					.arg(name);
		} else {
			html += QString::fromUtf8(piece).toHtmlEscaped();
		}
	}
	return html;
}

/* The highlighted headline for a sub, gift, gift bomb or raid; empty for
 * anything else. */
QString ChatDock::AlertHeadline(const obs_chat_event *event)
{
	const QString display = Str(event, OBS_CHAT_FIELD_DISPLAY).toHtmlEscaped();
	const uint64_t count = obs_chat_event_number(event, OBS_CHAT_NUMBER_COUNT);

	switch (obs_chat_event_kind(event)) {
	case OBS_CHAT_EVENT_SUB: {
		const uint64_t months = obs_chat_event_number(event, OBS_CHAT_NUMBER_MONTHS);
		return months > 1 ? QTStr("DROBS.Chat.Resub").arg(display).arg(months)
				  : QTStr("DROBS.Chat.Sub").arg(display);
	}
	case OBS_CHAT_EVENT_GIFT:
		return QTStr("DROBS.Chat.Gift").arg(display, Str(event, OBS_CHAT_FIELD_RECIPIENT).toHtmlEscaped());
	case OBS_CHAT_EVENT_GIFT_BOMB:
		return QTStr("DROBS.Chat.GiftBomb").arg(display).arg(count);
	case OBS_CHAT_EVENT_RAID:
		return QTStr("DROBS.Chat.Raid").arg(display).arg(count);
	default:
		return QString();
	}
}

QString ChatDock::ActivityText(const obs_chat_event *event)
{
	const uint64_t count = obs_chat_event_number(event, OBS_CHAT_NUMBER_COUNT);
	switch (obs_chat_event_kind(event)) {
	case OBS_CHAT_EVENT_SUB: {
		const uint64_t months = obs_chat_event_number(event, OBS_CHAT_NUMBER_MONTHS);
		return months > 1 ? QTStr("DROBS.Activity.Resub").arg(months) : QTStr("DROBS.Activity.Sub");
	}
	case OBS_CHAT_EVENT_GIFT:
		return QTStr("DROBS.Activity.Gift").arg(Str(event, OBS_CHAT_FIELD_RECIPIENT));
	case OBS_CHAT_EVENT_GIFT_BOMB:
		return QTStr("DROBS.Activity.GiftBomb").arg(count);
	case OBS_CHAT_EVENT_RAID:
		return QTStr("DROBS.Activity.Raid").arg(count);
	default:
		return QString();
	}
}

QString ChatDock::HighlightHtml(const QString &headline)
{
	return QString("<span style=\"background-color:#3b2763; color:#ffffff\">&nbsp;%1&nbsp;</span>").arg(headline);
}

void ChatDock::HandleMessage(const obs_chat_event *event)
{
	Line line;
	line.id = Str(event, OBS_CHAT_FIELD_ID);
	line.login = Str(event, OBS_CHAT_FIELD_LOGIN);
	line.userId = Str(event, OBS_CHAT_FIELD_USER_ID);
	line.display = Str(event, OBS_CHAT_FIELD_DISPLAY);
	line.color = SafeColor(Str(event, OBS_CHAT_FIELD_COLOR));
	line.platform = handlingKick ? "kick" : "twitch";
	line.before = BadgesHtml(event);
	if (const uint64_t bits = obs_chat_event_number(event, OBS_CHAT_NUMBER_BITS)) {
		line.before = HighlightHtml(QTStr("DROBS.Chat.Cheer").arg(bits)) + " " + line.before;
		emit Activity(ActivityKind::Cheer, ActivityWho(line.display), QTStr("DROBS.Activity.Cheer").arg(bits));
	}
	const QString text = TextHtml(event);
	if (obs_chat_event_number(event, OBS_CHAT_NUMBER_ACTION)) {
		line.after = QString(" <i style=\"color:%1\">%2</i>").arg(line.color, text);
	} else {
		line.after = ": " + text;
	}
	Append(std::move(line));
}

void ChatDock::HandleAlert(const obs_chat_event *event)
{
	Line line;
	line.id = Str(event, OBS_CHAT_FIELD_ID);
	line.login = Str(event, OBS_CHAT_FIELD_LOGIN);
	line.platform = handlingKick ? "kick" : "twitch";
	line.before = HighlightHtml(AlertHeadline(event));
	const QString activity = ActivityText(event);
	if (!activity.isEmpty()) {
		emit Activity(ActivityKindOf(event), ActivityWho(Str(event, OBS_CHAT_FIELD_DISPLAY)), activity);
	}
	const QString text = TextHtml(event);
	if (!text.isEmpty()) {
		line.after = " " + text;
	}
	Append(std::move(line));
}

void ChatDock::HandleNotice(const obs_chat_event *event)
{
	QString text = Str(event, OBS_CHAT_FIELD_SYSTEM_TEXT);
	if (text.isEmpty()) {
		text = Str(event, OBS_CHAT_FIELD_TEXT);
	}
	if (!text.isEmpty()) {
		AppendNote(text);
	}
}

void ChatDock::AppendNote(const QString &text)
{
	Line line;
	line.after = QString("<i style=\"color:#9a9a9a\">%1</i>").arg(text.toHtmlEscaped());
	Append(std::move(line));
}

/* Removes the lines a moderator took down: one message, or everything a
 * timed-out or banned chatter wrote. */
void ChatDock::RemoveLines(const QString &id, const QString &login)
{
	const size_t before = lines.size();
	lines.erase(std::remove_if(lines.begin(), lines.end(),
				   [&](const Line &l) {
					   return (!id.isEmpty() && l.id == id) ||
						  (!login.isEmpty() && l.login == login);
				   }),
		    lines.end());
	if (lines.size() != before) {
		Rebuild();
	}
}

void ChatDock::Handle(const obs_chat_event *event)
{
	switch (obs_chat_event_kind(event)) {
	case OBS_CHAT_EVENT_PING:
		socket->write("PONG :" + QByteArray(obs_chat_event_string(event, OBS_CHAT_FIELD_TEXT)) + "\r\n");
		break;
	case OBS_CHAT_EVENT_RECONNECT:
		blog(LOG_INFO, "[Chat] Twitch asked to reconnect");
		retrySeconds = 1;
		OnSocketGone();
		break;
	case OBS_CHAT_EVENT_ROOM_STATE: {
		const QString id = Str(event, OBS_CHAT_FIELD_ROOM_ID);
		if (!id.isEmpty() && id != roomId) {
			LoadChannelEmotes(id);
		}
		break;
	}
	case OBS_CHAT_EVENT_JOINED:
		retrySeconds = 2;
		SetStatus(QTStr("DROBS.Chat.Connected").arg(channel));
		if (chatLost) {
			chatLost = false;
			AppendNote(QTStr("DROBS.Chat.Reconnected"));
			OpenSevenTvStream();
		}
		/* Started without internet: Twitch has yet to say what this
		 * connection may do. */
		if (!twitchChecked) {
			ValidateTwitch();
		}
		break;
	case OBS_CHAT_EVENT_MESSAGE:
		HandleMessage(event);
		break;
	case OBS_CHAT_EVENT_SUB:
	case OBS_CHAT_EVENT_GIFT:
	case OBS_CHAT_EVENT_GIFT_BOMB:
	case OBS_CHAT_EVENT_RAID:
		HandleAlert(event);
		break;
	case OBS_CHAT_EVENT_NOTICE:
		HandleNotice(event);
		break;
	case OBS_CHAT_EVENT_CLEAR_USER:
		RemoveLines(QString(), Str(event, OBS_CHAT_FIELD_LOGIN));
		break;
	case OBS_CHAT_EVENT_DELETE:
		RemoveLines(Str(event, OBS_CHAT_FIELD_ID), QString());
		break;
	case OBS_CHAT_EVENT_CLEAR_ALL:
		lines.clear();
		view->clear();
		AppendNote(QTStr("DROBS.Chat.Cleared"));
		break;
	default:
		break;
	}
}

void ChatDock::Append(Line line)
{
	line.number = nextLine++;
	const int number = line.number;
	const QString html = LineHtml(line);
	lines.push_back(std::move(line));
	while (lines.size() > kMaxLines) {
		lines.pop_front();
	}

	/* Keep the view at the bottom unless the user scrolled up to read. */
	QScrollBar *bar = view->verticalScrollBar();
	const bool atBottom = bar->value() >= bar->maximum() - 4;
	view->append(html);
	view->document()->lastBlock().setUserState(number);
	if (atBottom) {
		bar->setValue(bar->maximum());
	}
}

QString ChatDock::LineHtml(const Line &line)
{
	QString html;
	/* Twitch alone stays as it was; with Kick on, each line shows its site. */
	if (!line.platform.isEmpty() && (kickWanted || line.platform != "twitch")) {
		html = QString("<img src=\"%1\" height=\"14\" style=\"vertical-align:middle\"> ")
			       .arg(line.platform == "kick" ? kKickLogo : kTwitchLogo);
	}
	html += line.before;
	if (!line.display.isEmpty()) {
		html += SevenTvBadgeHtml(line.userId) + PaintedName(line.userId, line.display, line.color);
	}
	return html + line.after;
}

void ChatDock::Rebuild()
{
	QScrollBar *bar = view->verticalScrollBar();
	const bool atBottom = bar->value() >= bar->maximum() - 4;
	const int scroll = bar->value();
	QString html;
	for (const Line &l : lines) {
		html += "<p style=\"margin:0\">" + LineHtml(l) + "</p>";
	}
	view->setHtml(html);
	/* One block per line; if that ever fails, no menu beats the wrong name. */
	if (view->document()->blockCount() == static_cast<int>(lines.size())) {
		QTextBlock block = view->document()->begin();
		for (const Line &l : lines) {
			block.setUserState(l.number);
			block = block.next();
		}
	}
	bar->setValue(atBottom ? bar->maximum() : scroll);
}

QString ChatDock::SevenTvBadgeHtml(const QString &userId) const
{
	if (userId.isEmpty()) {
		return QString();
	}
	char *tooltip = nullptr;
	char *url = obs_chat_catalog_7tv_badge(catalog, userId.toUtf8().constData(), &tooltip);
	if (!url) {
		return QString();
	}
	return QString("<img src=\"%1\" height=\"%2\" title=\"%3\" style=\"vertical-align:middle\"> ")
		.arg(Take(url).toHtmlEscaped())
		.arg(kBadgeSize)
		.arg(Take(tooltip).toHtmlEscaped());
}

namespace {

QColor Rgba(uint32_t rgba)
{
	return QColor(static_cast<int>((rgba >> 24) & 0xff), static_cast<int>((rgba >> 16) & 0xff),
		      static_cast<int>((rgba >> 8) & 0xff), static_cast<int>(rgba & 0xff));
}

using PaintStops = std::vector<std::pair<float, QColor>>;

PaintStops PaintStopsOf(const obs_chat_paint *paint)
{
	PaintStops stops;
	const size_t count = obs_chat_paint_stop(paint, 0, nullptr, nullptr);
	for (size_t i = 0; i < count; i++) {
		float at = 0.0f;
		uint32_t rgba = 0;
		obs_chat_paint_stop(paint, i, &at, &rgba);
		stops.emplace_back(at, Rgba(rgba));
	}
	return stops;
}

void SetStops(QGradient &g, const PaintStops &stops, bool repeat)
{
	for (const auto &[at, c] : stops) {
		g.setColorAt(at, c);
	}
	g.setSpread(repeat ? QGradient::RepeatSpread : QGradient::PadSpread);
}

/* The paint's fill over a w x h name. CSS angles: 0 points up, 90 right. */
QBrush PaintBrush(const obs_chat_paint *paint, const PaintStops &stops, int w, int h)
{
	float angle = 90.0f;
	bool repeat = false;
	const int shape = obs_chat_paint_shape(paint, &angle, &repeat);
	const QPointF mid(w / 2.0, h / 2.0);
	if (shape == OBS_CHAT_PAINT_RADIAL) {
		QRadialGradient g(mid, std::max(w, h) / 2.0);
		SetStops(g, stops, repeat);
		return QBrush(g);
	}
	if (shape == OBS_CHAT_PAINT_LINEAR) {
		const double rad = qDegreesToRadians(static_cast<double>(angle));
		const QPointF dir(std::sin(rad), -std::cos(rad));
		const double len = std::abs(w * dir.x()) + std::abs(h * dir.y());
		QLinearGradient g(mid - dir * (len / 2.0), mid + dir * (len / 2.0));
		SetStops(g, stops, repeat);
		return QBrush(g);
	}
	/* An image paint: its first color. */
	return QBrush(stops.front().second);
}

/* Shadows: the name's shape in the shadow color, offset and widened by
 * the blur radius (an outline, not a real blur). */
void DrawPaintShadows(QPainter &painter, const obs_chat_paint *paint, const QPainterPath &path)
{
	const size_t count = obs_chat_paint_shadow(paint, 0, nullptr, nullptr, nullptr, nullptr);
	for (size_t i = 0; i < count; i++) {
		float x = 0.0f, y = 0.0f, radius = 0.0f;
		uint32_t rgba = 0;
		obs_chat_paint_shadow(paint, i, &x, &y, &radius, &rgba);
		const QColor shade = Rgba(rgba);
		painter.save();
		painter.translate(x, y);
		painter.setPen(QPen(shade, std::clamp(radius, 0.5f, 3.0f), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
		painter.setBrush(shade);
		painter.drawPath(path);
		painter.restore();
	}
}

QImage DrawPaintedName(const obs_chat_paint *paint, const PaintStops &stops, const QString &display, QFont font,
		       qreal dpr)
{
	font.setBold(true);
	const QFontMetrics metrics(font);
	const int pad = 2;
	const int w = metrics.horizontalAdvance(display) + pad * 2;
	const int h = metrics.height();
	QImage image(QSize(w, h) * dpr, QImage::Format_ARGB32_Premultiplied);
	image.setDevicePixelRatio(dpr);
	image.fill(Qt::transparent);

	QPainterPath path;
	path.addText(pad, metrics.ascent(), font, display);
	QPainter painter(&image);
	painter.setRenderHint(QPainter::Antialiasing);
	DrawPaintShadows(painter, paint, path);
	painter.fillPath(path, PaintBrush(paint, stops, w, h));
	painter.end();
	return image;
}

} // namespace

/* A chatter's name: in their Twitch color, or drawn with their 7TV paint
 * (a gradient across the name, with its shadows) as an image. */
QString ChatDock::PaintedName(const QString &userId, const QString &display, const QString &color)
{
	QString plain = QString("<b style=\"color:%1\">%2</b>").arg(color, display.toHtmlEscaped());
	const obs_chat_paint *paint =
		userId.isEmpty() ? nullptr : obs_chat_catalog_7tv_paint(catalog, userId.toUtf8().constData());
	if (!paint) {
		return plain;
	}
	const PaintStops stops = PaintStopsOf(paint);
	if (stops.empty()) {
		return plain;
	}

	QUrl url;
	url.setScheme("drobs-paint");
	url.setPath(Take(obs_chat_paint_id(paint)) + "/" + display);
	if (!view->HasImage(url)) {
		view->SetImage(url, DrawPaintedName(paint, stops, display, view->font(), view->devicePixelRatioF()));
	}
	return QString("<img src=\"%1\" title=\"%2\" alt=\"%2\" style=\"vertical-align:middle\">")
		.arg(url.toString(QUrl::FullyEncoded).toHtmlEscaped(), display.toHtmlEscaped());
}

/* The channel's 7TV cosmetics stream (Server-Sent Events). It stays open
 * while the dock reads the channel and reconnects after a drop. */
void ChatDock::OpenSevenTvStream()
{
	CloseSevenTvStream();
	char *url = obs_chat_7tv_subscribe_url(roomId.toUtf8().constData());
	if (!url) {
		return;
	}
	QNetworkRequest request{QUrl(Take(url))};
	request.setRawHeader("Accept", "text/event-stream");
	request.setHeader(QNetworkRequest::UserAgentHeader, "DRO-BS chat");
	seventvStream = api->get(request);
	connect(seventvStream, &QNetworkReply::readyRead, this, &ChatDock::OnSevenTvData);
	connect(seventvStream, &QNetworkReply::finished, this, [this]() {
		if (!seventvStream) {
			return;
		}
		seventvStream->deleteLater();
		seventvStream = nullptr;
		seventvBuffer.clear();
		if (wanted && !roomId.isEmpty()) {
			seventvRetry->start(30 * 1000);
		}
	});
}

void ChatDock::CloseSevenTvStream()
{
	seventvRetry->stop();
	if (seventvStream) {
		QNetworkReply *stream = seventvStream;
		seventvStream = nullptr;
		stream->disconnect(this);
		stream->abort();
		stream->deleteLater();
	}
	seventvBuffer.clear();
}

void ChatDock::OnSevenTvData()
{
	seventvBuffer += seventvStream->readAll();
	bool changed = false;
	qsizetype end;
	while ((end = seventvBuffer.indexOf('\n')) >= 0) {
		QByteArray line = seventvBuffer.left(end).trimmed();
		seventvBuffer.remove(0, end + 1);
		if (line.startsWith("data:")) {
			line = line.mid(5).trimmed();
			changed |= obs_chat_catalog_apply_7tv(catalog, line.constData());
		}
	}
	if (seventvBuffer.size() > kMaxBufferBytes) {
		seventvBuffer.clear();
	}
	/* Many arrive together when the stream opens: redraw once. */
	if (changed && !redrawTimer->isActive()) {
		redrawTimer->start(300);
	}
}

/* Activity names Kick's people "name (Kick)"; Twitch's stay plain. */
QString ChatDock::ActivityWho(const QString &display) const
{
	return handlingKick ? QTStr("DROBS.Activity.OnKick").arg(display) : display;
}

void ChatDock::AskForKick()
{
	bool ok = false;
	const QString typed = QInputDialog::getText(this, QTStr("DROBS.Chat.Kick.Add"), QTStr("DROBS.Chat.Kick.Prompt"),
						    QLineEdit::Normal, kickChannel, &ok);
	if (ok && !typed.trimmed().isEmpty()) {
		ConnectKick(typed);
	}
}

/* A Kick channel name (its chatroom looked up once and kept) or a chatroom
 * number. */
void ChatDock::ConnectKick(const QString &typed)
{
	char *value = nullptr;
	const int kind = obs_chat_kick_normalize(typed.toUtf8().constData(), &value);
	const QString normalized = Take(value);
	if (!kind) {
		AppendNote(QTStr("DROBS.Chat.Kick.Bad"));
		return;
	}
	StopKick();
	config_t *user = App()->GetUserConfig();
	const QString savedChannel = QString::fromUtf8(config_get_string(user, "DROBS", "KickChannel"));
	const QString savedRoom = QString::fromUtf8(config_get_string(user, "DROBS", "KickChatroom"));
	kickWanted = true;
	kickRetrySeconds = 2;
	kickChannel = normalized;
	config_set_string(user, "DROBS", "KickChannel", normalized.toUtf8().constData());
	Rebuild();
	if (kind == OBS_CHAT_KICK_CHATROOM) {
		kickChatroom = normalized;
	} else if (savedChannel == normalized && !savedRoom.isEmpty()) {
		kickChatroom = savedRoom;
	} else {
		kickChatroom.clear();
		LookUpKickChatroom(normalized);
		return;
	}
	config_set_string(user, "DROBS", "KickChatroom", kickChatroom.toUtf8().constData());
	OpenKick();
}

/* kick.com sits behind a bot check that may turn this away; then the user
 * can type the chatroom number instead. */
void ChatDock::LookUpKickChatroom(const QString &slug)
{
	QNetworkRequest request{QUrl("https://kick.com/api/v2/channels/" + slug)};
	request.setRawHeader("Accept", "application/json");
	request.setRawHeader("User-Agent", "Mozilla/5.0 (Windows NT 10.0; Win64; x64) DRO-BS");
	QNetworkReply *reply = api->get(request);
	connect(reply, &QNetworkReply::finished, this, [this, reply, slug]() {
		reply->deleteLater();
		if (!kickWanted || kickChannel != slug) {
			return;
		}
		const QByteArray body = reply->readAll();
		kickChatroom = Take(obs_chat_kick_chatroom_id(body.constData()));
		if (kickChatroom.isEmpty()) {
			blog(LOG_INFO, "[Kick] Channel lookup for %s: HTTP %d", slug.toUtf8().constData(),
			     HttpStatus(reply));
			AppendNote(QTStr("DROBS.Chat.Kick.LookupFailed").arg(slug));
			StopKick();
			return;
		}
		config_set_string(App()->GetUserConfig(), "DROBS", "KickChatroom", kickChatroom.toUtf8().constData());
		OpenKick();
	});
}

void ChatDock::OpenKick()
{
	if (!kickWanted || kickChatroom.isEmpty()) {
		return;
	}
	if (kick) {
		kick->disconnect(this);
		kick->Close();
		kick->deleteLater();
	}
	kick = new WebSocketClient(this);
	connect(kick, &WebSocketClient::TextMessage, this, &ChatDock::KickMessage);
	connect(kick, &WebSocketClient::Closed, this, &ChatDock::KickGone);
	kickWatchdog->start(30 * 1000);
	kick->Open(QUrl(QString::fromUtf8(obs_chat_kick_url())));
}

void ChatDock::KickMessage(const QByteArray &text)
{
	uint64_t timeout = 0;
	obs_chat_event *event = nullptr;
	const int kind = obs_chat_kick_parse(text.constData(), &timeout, &event);
	/* Quiet for a while: ping; no answer to that either: reconnect. */
	if (kind == OBS_CHAT_KICK_CONNECTED) {
		kickPing->setInterval(static_cast<int>(timeout) * 1000);
		kickWatchdog->setInterval(static_cast<int>(timeout + 30) * 1000);
	}
	kickPing->start();
	kickWatchdog->start();

	switch (kind) {
	case OBS_CHAT_KICK_CONNECTED: {
		const QString subscribe = Take(obs_chat_kick_subscribe(kickChatroom.toUtf8().constData()));
		kick->SendText(subscribe.toUtf8());
		break;
	}
	case OBS_CHAT_KICK_PING:
		kick->SendText(obs_chat_kick_pong());
		break;
	case OBS_CHAT_KICK_SUBSCRIBED:
		kickRetrySeconds = 2;
		AppendNote(QTStr("DROBS.Chat.Kick.Connected").arg(kickChannel));
		break;
	case OBS_CHAT_KICK_ERROR:
		blog(LOG_INFO, "[Kick] %s", obs_chat_event_string(event, OBS_CHAT_FIELD_TEXT));
		break;
	case OBS_CHAT_KICK_CHAT:
		HandleKick(event);
		break;
	default:
		break;
	}
	obs_chat_event_free(event);
}

/* Kick's chat events through the same paths as Twitch's. */
void ChatDock::HandleKick(const obs_chat_event *event)
{
	switch (obs_chat_event_kind(event)) {
	case OBS_CHAT_EVENT_CLEAR_ALL: {
		/* Kick's clear empties Kick's lines only. */
		const size_t before = lines.size();
		lines.erase(std::remove_if(lines.begin(), lines.end(),
					   [](const Line &l) { return l.platform == "kick"; }),
			    lines.end());
		if (lines.size() != before) {
			Rebuild();
		}
		break;
	}
	case OBS_CHAT_EVENT_MESSAGE:
	case OBS_CHAT_EVENT_SUB:
	case OBS_CHAT_EVENT_GIFT:
	case OBS_CHAT_EVENT_GIFT_BOMB:
	case OBS_CHAT_EVENT_RAID:
	case OBS_CHAT_EVENT_CLEAR_USER:
	case OBS_CHAT_EVENT_DELETE:
		handlingKick = true;
		Handle(event);
		handlingKick = false;
		break;
	default:
		break;
	}
}

void ChatDock::KickGone()
{
	kickPing->stop();
	kickWatchdog->stop();
	if (kick) {
		kick->disconnect(this);
		kick->Close();
		kick->deleteLater();
		kick = nullptr;
	}
	if (!kickWanted || kickRetry->isActive()) {
		return;
	}
	blog(LOG_INFO, "[Kick] Disconnected; retrying in %d s", kickRetrySeconds);
	kickRetry->start(kickRetrySeconds * 1000);
	kickRetrySeconds = std::min(kickRetrySeconds * 2, kMaxKickRetrySeconds);
}

void ChatDock::StopKick()
{
	const bool was = kickWanted;
	kickWanted = false;
	kickRetry->stop();
	KickGone();
	kickChannel.clear();
	config_remove_value(App()->GetUserConfig(), "DROBS", "KickChannel");
	if (was) {
		Rebuild();
	}
}

/* ---- Raids, moderation and typed commands ---- */

void ChatDock::ShowHelixError(int httpStatus, const QByteArray &body)
{
	QString why = Take(obs_chat_helix_error(body.constData()));
	if (why.isEmpty()) {
		why = httpStatus ? QString("HTTP %1").arg(httpStatus) : QTStr("DROBS.Chat.Command.NoAnswer");
	}
	AppendNote(QTStr("DROBS.Chat.Command.Failed").arg(why));
}

/* Twitch doesn't run "/raid" and the rest when an app sends them as chat:
 * each is its own request. */
bool ChatDock::RunCommand(const QString &typed)
{
	char *n = nullptr, *r = nullptr;
	uint32_t seconds = 0;
	const int kind = obs_chat_command(typed.toUtf8().constData(), &n, &r, &seconds);
	const QString name = Take(n), reason = Take(r);

	const bool moderates = kind == OBS_CHAT_COMMAND_BAN || kind == OBS_CHAT_COMMAND_UNBAN ||
			       kind == OBS_CHAT_COMMAND_CLEAR;
	if (moderates && !canModerate) {
		AppendNote(QTStr("DROBS.Chat.Mod.Reconnect"));
		return true;
	}
	switch (kind) {
	case OBS_CHAT_COMMAND_NONE:
		return false;
	case OBS_CHAT_COMMAND_RAID:
		StartRaid(name);
		break;
	case OBS_CHAT_COMMAND_CANCEL_RAID:
		CancelRaid();
		break;
	case OBS_CHAT_COMMAND_BAN:
		LookUpUser(name, [this, seconds, reason](const QString &id, const QString &display) {
			BanUser(id, display, seconds, reason);
		});
		break;
	case OBS_CHAT_COMMAND_UNBAN:
		LookUpUser(name, [this](const QString &id, const QString &display) { UnbanUser(id, display); });
		break;
	case OBS_CHAT_COMMAND_CLEAR:
		ClearChat();
		break;
	case OBS_CHAT_COMMAND_USAGE:
		AppendNote(QTStr("DROBS.Chat.Command.Usage").arg(name));
		break;
	default:
		AppendNote(QTStr("DROBS.Chat.Command.Unknown").arg(name));
		break;
	}
	return true;
}

/* `done` only for a user Twitch knows, and still on the same channel. */
void ChatDock::LookUpUser(const QString &login, const std::function<void(const QString &id, const QString &name)> &done)
{
	const QString room = roomId;
	Helix("GET", "https://api.twitch.tv/helix/users?login=" + Encoded(login), QByteArray(),
	      [this, room, login, done](int httpStatus, const QByteArray &body) {
		      if (room != roomId) {
			      return;
		      }
		      char *id = nullptr, *display = nullptr;
		      if (httpStatus != 200) {
			      ShowHelixError(httpStatus, body);
		      } else if (obs_chat_user(body.constData(), &id, &display)) {
			      const QString found = Take(id), name = Take(display);
			      done(found, name.isEmpty() ? login : name);
		      } else {
			      AppendNote(QTStr("DROBS.Chat.Command.NoUser").arg(login));
		      }
	      });
}

QWidget *ChatDock::MakeRaidBar(QWidget *parent)
{
	auto *bar = new QWidget(parent);
	bar->setObjectName("drobsRaidBar");
	bar->setAttribute(Qt::WA_StyledBackground, true);
	bar->setStyleSheet("#drobsRaidBar { background: rgba(249, 115, 22, 60); border-radius: 6px; }");
	auto *row = new QHBoxLayout(bar);
	row->setContentsMargins(8, 4, 6, 4);
	raidLabel = new QLabel(bar);
	raidLabel->setWordWrap(true);
	raidLabel->setTextFormat(Qt::PlainText);
	auto *cancel = new QPushButton(QTStr("DROBS.Chat.Raid.Cancel"), bar);
	row->addWidget(raidLabel, 1);
	row->addWidget(cancel);
	connect(cancel, &QPushButton::clicked, this, &ChatDock::CancelRaid);
	raidTimer = new QTimer(this);
	raidTimer->setInterval(1000);
	connect(raidTimer, &QTimer::timeout, this, &ChatDock::UpdateRaidBar);
	bar->hide();
	return bar;
}

void ChatDock::AskForRaid()
{
	bool ok = false;
	const QString typed = QInputDialog::getText(this, QTStr("DROBS.Chat.Raid.Start"),
						    QTStr("DROBS.Chat.Raid.Prompt"), QLineEdit::Normal, QString(), &ok);
	if (ok && !typed.trimmed().isEmpty()) {
		RunCommand("/raid " + typed.trimmed());
	}
}

void ChatDock::StartRaid(const QString &login)
{
	if (!OwnChannel()) {
		AppendNote(QTStr("DROBS.Chat.Raid.OwnOnly"));
		return;
	}
	if (!canRaid) {
		AppendNote(QTStr("DROBS.Chat.Raid.Reconnect"));
		return;
	}
	LookUpUser(login, [this](const QString &id, const QString &name) {
		const QString room = roomId;
		Helix("POST",
		      QString("https://api.twitch.tv/helix/raids?from_broadcaster_id=%1&to_broadcaster_id=%2")
			      .arg(Encoded(room), Encoded(id)),
		      QByteArray(), [this, room, name](int httpStatus, const QByteArray &body) {
			      if (httpStatus != 200) {
				      ShowHelixError(httpStatus, body);
				      return;
			      }
			      if (room != roomId) {
				      return;
			      }
			      raidTarget = name;
			      raidEnds = QDateTime::currentSecsSinceEpoch() + kRaidSeconds;
			      raidBar->show();
			      raidTimer->start();
			      UpdateRaidBar();
		      });
	});
}

void ChatDock::UpdateRaidBar()
{
	const qint64 left = raidEnds - QDateTime::currentSecsSinceEpoch();
	if (left > 0) {
		raidLabel->setText(QTStr("DROBS.Chat.Raid.Countdown").arg(raidTarget).arg(left));
		return;
	}
	AppendNote(QTStr("DROBS.Chat.Raid.Done").arg(raidTarget));
	EndRaidBar();
}

void ChatDock::EndRaidBar()
{
	raidTimer->stop();
	raidBar->hide();
}

void ChatDock::CancelRaid()
{
	if (!OwnChannel()) {
		AppendNote(QTStr("DROBS.Chat.Raid.OwnOnly"));
		return;
	}
	Helix("DELETE", "https://api.twitch.tv/helix/raids?broadcaster_id=" + Encoded(roomId), QByteArray(),
	      [this](int httpStatus, const QByteArray &body) {
		      if (httpStatus != 204) {
			      ShowHelixError(httpStatus, body);
			      return;
		      }
		      EndRaidBar();
		      AppendNote(QTStr("DROBS.Chat.Raid.Canceled"));
	      });
}

QString ChatDock::ModerationUrl(const char *path) const
{
	return QString("https://api.twitch.tv/helix/moderation/%1?broadcaster_id=%2&moderator_id=%3")
		.arg(QString::fromUtf8(path), Encoded(roomId), Encoded(twitchUserId));
}

/* `seconds` 0 bans for good. Chat then removes the person's lines. */
void ChatDock::BanUser(const QString &userId, const QString &name, uint32_t seconds, const QString &reason)
{
	const QString body = Take(obs_chat_ban_body(userId.toUtf8().constData(), seconds, reason.toUtf8().constData()));
	if (body.isEmpty()) {
		return;
	}
	Helix("POST", ModerationUrl("bans"), body.toUtf8(),
	      [this, name, seconds](int httpStatus, const QByteArray &answer) {
		      if (httpStatus != 200) {
			      ShowHelixError(httpStatus, answer);
		      } else if (seconds) {
			      AppendNote(QTStr("DROBS.Chat.Mod.TimedOut").arg(name).arg(seconds));
		      } else {
			      AppendNote(QTStr("DROBS.Chat.Mod.Banned").arg(name));
		      }
	      });
}

void ChatDock::UnbanUser(const QString &userId, const QString &name)
{
	Helix("DELETE", ModerationUrl("bans") + "&user_id=" + Encoded(userId), QByteArray(),
	      [this, name](int httpStatus, const QByteArray &body) {
		      if (httpStatus == 204) {
			      AppendNote(QTStr("DROBS.Chat.Mod.Unbanned").arg(name));
		      } else {
			      ShowHelixError(httpStatus, body);
		      }
	      });
}

void ChatDock::DeleteMessage(const QString &messageId)
{
	/* Without an id, Twitch would clear the whole chat. */
	if (messageId.isEmpty()) {
		return;
	}
	Helix("DELETE", ModerationUrl("chat") + "&message_id=" + Encoded(messageId), QByteArray(),
	      [this](int httpStatus, const QByteArray &body) {
		      if (httpStatus != 204) {
			      ShowHelixError(httpStatus, body);
		      }
	      });
}

void ChatDock::ClearChat()
{
	Helix("DELETE", ModerationUrl("chat"), QByteArray(), [this](int httpStatus, const QByteArray &body) {
		if (httpStatus != 204) {
			ShowHelixError(httpStatus, body);
		}
	});
}

/* A right-clicked Twitch message: delete it, time its writer out, ban or
 * unban them. Twitch refuses (and says so) where the user is no moderator. */
void ChatDock::AddModerationActions(QMenu &menu, int number)
{
	const auto found =
		std::find_if(lines.begin(), lines.end(), [number](const Line &l) { return l.number == number; });
	if (found == lines.end() || found->platform != "twitch" || found->userId.isEmpty() || accessToken.isEmpty()) {
		return;
	}
	const QString id = found->id, userId = found->userId, name = found->display;
	menu.addSeparator();
	menu.addAction(name)->setEnabled(false);
	if (!canModerate) {
		menu.addAction(QTStr("DROBS.Chat.Mod.ReconnectAction"), this, &ChatDock::ReconnectTwitch);
		return;
	}
	if (!id.isEmpty()) {
		menu.addAction(QTStr("DROBS.Chat.Mod.Delete"), this, [this, id]() { DeleteMessage(id); });
	}
	/* Not yourself or the broadcaster: Twitch allows neither. */
	if (userId == twitchUserId || userId == roomId) {
		return;
	}
	QMenu *timeouts = menu.addMenu(QTStr("DROBS.Chat.Mod.Timeout"));
	for (const auto &[text, seconds] : kTimeouts) {
		timeouts->addAction(QTStr(text), this,
				    [this, userId, name, time = seconds]() { BanUser(userId, name, time, QString()); });
	}
	menu.addAction(QTStr("DROBS.Chat.Mod.Ban").arg(name), this, [this, userId, name]() {
		if (OBSMessageBox::question(this, QTStr("DROBS.Chat.Mod.Ban").arg(name),
					    QTStr("DROBS.Chat.Mod.BanAsk").arg(name.toHtmlEscaped())) ==
		    QMessageBox::Yes) {
			BanUser(userId, name, 0, QString());
		}
	});
	menu.addAction(QTStr("DROBS.Chat.Mod.Unban"), this, [this, userId, name]() { UnbanUser(userId, name); });
}
