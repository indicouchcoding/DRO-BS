#include "frontend/build/frontend-chat.pch.hpp"

/* DROBS native chat dock: see ChatDock.hpp. */

namespace {

constexpr const char *kHost = "irc.chat.twitch.tv";
constexpr quint16 kTlsPort = 6697;
constexpr quint16 kPlainPort = 6667;
/* Enough scrollback to read back, small enough for an old PC. */
constexpr size_t kMaxLines = 250;
constexpr int kMaxRetrySeconds = 60;
constexpr int kEmoteSize = 22;
/* No IRC line is this long; anything longer is not IRC. */
constexpr qsizetype kMaxBufferBytes = qsizetype{64} * 1024;

QString EmoteUrl(const QString &id)
{
	return QString("https://static-cdn.jtvnw.net/emoticons/v2/%1/default/dark/1.0").arg(id);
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
	document()->setDocumentMargin(4);
	network = new QNetworkAccessManager(this);
}

QVariant ChatView::loadResource(int type, const QUrl &url)
{
	if (type != QTextDocument::ImageResource || url.host() != "static-cdn.jtvnw.net") {
		return QTextBrowser::loadResource(type, url);
	}

	const QString key = url.toString();
	auto found = emotes.constFind(key);
	if (found != emotes.constEnd()) {
		return *found;
	}

	if (!pending.contains(key)) {
		pending.insert(key);
		QNetworkReply *reply = network->get(QNetworkRequest(url));
		connect(reply, &QNetworkReply::finished, this, [this, reply, key, url]() {
			reply->deleteLater();
			pending.remove(key);
			QImage image;
			if (reply->error() == QNetworkReply::NoError) {
				image.loadFromData(reply->readAll());
			}
			if (image.isNull()) {
				image = QImage(1, 1, QImage::Format_ARGB32);
				image.fill(Qt::transparent);
			} else if (image.height() != kEmoteSize) {
				image = image.scaledToHeight(kEmoteSize, Qt::SmoothTransformation);
			}
			emotes.insert(key, image);
			document()->addResource(QTextDocument::ImageResource, url, image);
			/* Lay the lines out again with the image's real size. */
			document()->markContentsDirty(0, document()->characterCount());
			viewport()->update();
		});
	}

	QImage blank(kEmoteSize, kEmoteSize, QImage::Format_ARGB32);
	blank.fill(Qt::transparent);
	return blank;
}

void ChatDock::Create(OBSBasic *main)
{
	auto *dock = new ChatDock(main);
	main->AddDockWidget(dock, Qt::RightDockWidgetArea);
	/* The saved dock layout shows it again if the user had it open. */
	dock->setVisible(false);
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
		obs_chat_event *event = obs_chat_parse_twitch(line.constData());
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

QString ChatDock::BadgesHtml(const obs_chat_event *event)
{
	const QStringList badges = Str(event, OBS_CHAT_FIELD_BADGES).split(',', Qt::SkipEmptyParts);
	QString html;
	auto add = [&](const char *badge, const char *glyph, const char *color, const char *tip) {
		if (badges.contains(badge)) {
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
		if (kind == OBS_CHAT_SEGMENT_EMOTE) {
			html += QString("<img src=\"%1\" height=\"%2\" style=\"vertical-align:middle\">")
					.arg(EmoteUrl(QString::fromUtf8(piece)).toHtmlEscaped())
					.arg(kEmoteSize);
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
