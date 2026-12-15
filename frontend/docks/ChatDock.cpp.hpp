#include "frontend/build/frontend-chat.pch.hpp"

/* DROBS native chat dock: see ChatDock.hpp. */

namespace {

constexpr const char *kHost = "irc.chat.twitch.tv";
constexpr quint16 kTlsPort = 6697;
constexpr quint16 kPlainPort = 6667;
/* Enough scrollback to read back, small enough for an old PC. */
constexpr size_t kMaxLines = 250;
constexpr int kMaxRetrySeconds = 60;
/* Twitch's own chat draws 1x emotes 28 px tall and badges 18 px. */
constexpr int kEmoteSize = 28;
constexpr int kBadgeSize = 18;
/* Animated emotes on screen at once; past this, the first frame shows. */
constexpr qsizetype kMaxMovies = 48;
/* No emote image or API answer is this big. */
constexpr qint64 kMaxDownloadBytes = qint64{4} * 1024 * 1024;
/* No IRC line is this long; anything longer is not IRC. */
constexpr qsizetype kMaxBufferBytes = qsizetype{64} * 1024;

QString EmoteUrl(const QString &id)
{
	return QString("https://static-cdn.jtvnw.net/emoticons/v2/%1/default/dark/1.0").arg(id);
}

/* Where chat images may come from: Twitch's CDN (emotes, badges) and the
 * three emote services'. Anything else in a message stays text. */
bool AllowedImageHost(const QString &host)
{
	return host == "static-cdn.jtvnw.net" || host == "cdn.7tv.app" || host == "cdn.betterttv.net" ||
	       host == "cdn.frankerfacez.com";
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

QVariant ChatView::loadResource(int type, const QUrl &url)
{
	if (type != QTextDocument::ImageResource || url.scheme() != "https" || !AllowedImageHost(url.host())) {
		return QTextBrowser::loadResource(type, url);
	}

	const QString key = url.toString();
	auto found = images.constFind(key);
	if (found != images.constEnd()) {
		return *found;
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

void ChatView::Loaded(const QUrl &url, const QByteArray &data)
{
	const QString key = url.toString();
	const int height = ImageHeight(url);

	QBuffer probe;
	probe.setData(data);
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
		buffer->setData(data);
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

ChatDock::ChatDock(OBSBasic *main) : QDockWidget(main)
{
	setObjectName("drobsChatDock");
	setWindowTitle(QTStr("DROBS.Chat"));

	auto *content = new QWidget(this);
	auto *layout = new QVBoxLayout(content);
	layout->setContentsMargins(4, 4, 4, 4);

	auto *top = new QHBoxLayout();
	channelEdit = new QLineEdit(content);
	channelEdit->setPlaceholderText(QTStr("DROBS.Chat.ChannelPlaceholder"));
	connectButton = new QPushButton(QTStr("DROBS.Chat.Connect"), content);
	top->addWidget(channelEdit, 1);
	top->addWidget(connectButton);
	layout->addLayout(top);

	status = new QLabel(content);
	status->setWordWrap(true);
	layout->addWidget(status);

	view = new ChatView(content);
	layout->addWidget(view, 1);

	setWidget(content);

	catalog = obs_chat_catalog_new();
	api = new QNetworkAccessManager(this);

	/* Animated emotes cost a repaint each frame: only while the dock is
	 * on screen, and never in low-spec mode. */
	connect(this, &QDockWidget::visibilityChanged, this,
		[this, main](bool visible) { view->SetAnimating(visible && !main->LowSpecMode()); });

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
		SetStatus(QTStr("DROBS.Chat.Intro"));
	}
}

ChatDock::~ChatDock()
{
	wanted = false;
	if (socket) {
		socket->disconnect(this);
		socket->abort();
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
	for (int provider : {OBS_CHAT_PROVIDER_7TV, OBS_CHAT_PROVIDER_BTTV, OBS_CHAT_PROVIDER_FFZ}) {
		obs_chat_catalog_load(catalog, provider, OBS_CHAT_SCOPE_CHANNEL, "");
	}
	if (id.isEmpty()) {
		return;
	}
	LoadEmotes("https://7tv.io/v3/users/twitch/" + id, OBS_CHAT_PROVIDER_7TV, OBS_CHAT_SCOPE_CHANNEL);
	LoadEmotes("https://api.betterttv.net/3/cached/users/twitch/" + id, OBS_CHAT_PROVIDER_BTTV,
		   OBS_CHAT_SCOPE_CHANNEL);
	LoadEmotes("https://api.frankerfacez.com/v1/room/id/" + id, OBS_CHAT_PROVIDER_FFZ, OBS_CHAT_SCOPE_CHANNEL);
}

void ChatDock::SetStatus(const QString &text, bool error)
{
	status->setText(text);
	status->setStyleSheet(error ? "color: rgb(220, 60, 60);" : QString());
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

	Disconnect();
	wanted = true;
	retrySeconds = 2;
	useTls = QSslSocket::supportsSsl();
	connectButton->setText(QTStr("DROBS.Chat.Disconnect"));
	channelEdit->setEnabled(false);
	lines.clear();
	view->clear();
	LoadChannelEmotes(QString());
	LoadGlobalEmotes();
	OpenSocket();
}

void ChatDock::Disconnect()
{
	wanted = false;
	retryTimer->stop();
	if (socket) {
		socket->disconnect(this);
		socket->abort();
		socket->deleteLater();
		socket = nullptr;
	}
	buffer.clear();
	connectButton->setText(QTStr("DROBS.Chat.Connect"));
	channelEdit->setEnabled(true);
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

	connect(socket, &QSslSocket::readyRead, this, &ChatDock::OnReadyRead);
	connect(socket, &QSslSocket::disconnected, this, &ChatDock::OnSocketGone);
	connect(socket, &QSslSocket::errorOccurred, this, [this](QAbstractSocket::SocketError error) {
		blog(LOG_INFO, "[Chat] Connection error: %s", socket->errorString().toUtf8().constData());
		/* A build whose TLS backend cannot talk to Twitch: use plain IRC. */
		if (useTls && error == QAbstractSocket::SslHandshakeFailedError) {
			useTls = false;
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
	if (socket) {
		socket->disconnect(this);
		socket->deleteLater();
		socket = nullptr;
	}
	ScheduleRetry();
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

QString ChatDock::NameHtml(const obs_chat_event *event)
{
	return QString("<b style=\"color:%1\">%2</b>")
		.arg(SafeColor(Str(event, OBS_CHAT_FIELD_COLOR)), Str(event, OBS_CHAT_FIELD_DISPLAY).toHtmlEscaped());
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

QString ChatDock::HighlightHtml(const QString &headline)
{
	return QString("<span style=\"background-color:#3b2763; color:#ffffff\">&nbsp;%1&nbsp;</span>").arg(headline);
}

void ChatDock::HandleMessage(const obs_chat_event *event)
{
	QString html = BadgesHtml(event) + NameHtml(event);
	const QString text = TextHtml(event);
	if (obs_chat_event_number(event, OBS_CHAT_NUMBER_ACTION)) {
		html += QString(" <i style=\"color:%1\">%2</i>").arg(SafeColor(Str(event, OBS_CHAT_FIELD_COLOR)), text);
	} else {
		html += ": " + text;
	}
	if (const uint64_t bits = obs_chat_event_number(event, OBS_CHAT_NUMBER_BITS)) {
		html = HighlightHtml(QTStr("DROBS.Chat.Cheer").arg(bits)) + " " + html;
	}
	Append(Str(event, OBS_CHAT_FIELD_ID), Str(event, OBS_CHAT_FIELD_LOGIN), html);
}

void ChatDock::HandleAlert(const obs_chat_event *event)
{
	QString html = HighlightHtml(AlertHeadline(event));
	const QString text = TextHtml(event);
	if (!text.isEmpty()) {
		html += " " + text;
	}
	Append(Str(event, OBS_CHAT_FIELD_ID), Str(event, OBS_CHAT_FIELD_LOGIN), html);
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
	Append(QString(), QString(), QString("<i style=\"color:#9a9a9a\">%1</i>").arg(text.toHtmlEscaped()));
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

void ChatDock::Append(const QString &id, const QString &login, const QString &html)
{
	lines.push_back({id, login, html});
	while (lines.size() > kMaxLines) {
		lines.pop_front();
	}

	/* Keep the view at the bottom unless the user scrolled up to read. */
	QScrollBar *bar = view->verticalScrollBar();
	const bool atBottom = bar->value() >= bar->maximum() - 4;
	view->append(html);
	if (atBottom) {
		bar->setValue(bar->maximum());
	}
}

void ChatDock::Rebuild()
{
	QString html;
	for (const Line &l : lines) {
		html += "<p style=\"margin:0\">" + l.html + "</p>";
	}
	view->setHtml(html);
	view->verticalScrollBar()->setValue(view->verticalScrollBar()->maximum());
}
