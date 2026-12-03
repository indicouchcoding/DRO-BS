#pragma once

/* DROBS native chat: a dock that shows a Twitch channel's chat without a
 * browser source or browser dock. It reads chat anonymously over IRC (no
 * sign-in), shows names in their colors, badges, emotes, cheers, subs,
 * gifts and raids, and follows moderators' deletes and timeouts. Lines are
 * parsed by rust/obs-chat. The channel is a user setting (DROBS/ChatChannel)
 * and reconnects on start. */

#include <QDockWidget>
#include <QHash>
#include <QImage>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QTextBrowser>

#include <deque>

class OBSBasic;
class QLabel;
class QLineEdit;
class QNetworkAccessManager;
class QPushButton;
class QSslSocket;
class QTimer;
struct obs_chat_event;

/* A text view that shows Twitch emotes, downloading each once. */
class ChatView : public QTextBrowser {
public:
	explicit ChatView(QWidget *parent);

protected:
	QVariant loadResource(int type, const QUrl &url) override;

private:
	QNetworkAccessManager *network = nullptr;
	QHash<QString, QImage> emotes;
	QSet<QString> pending;
};

class ChatDock : public QDockWidget {
public:
	explicit ChatDock(OBSBasic *main);
	~ChatDock() override;

	/* Creates the dock and adds it to the Docks menu, hidden the first
	 * time. */
	static void Create(OBSBasic *main);

private:
	struct Line {
		QString id;
		QString login;
		QString html;
	};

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

	std::deque<Line> lines;

	void Connect(const QString &typed);
	void Disconnect();
	void OpenSocket();
	void OnReadyRead();
	void OnSocketGone();
	void ScheduleRetry();
	void SetStatus(const QString &text, bool error = false);

	void Handle(const obs_chat_event *event);
	void HandleMessage(const obs_chat_event *event);
	void HandleAlert(const obs_chat_event *event);
	void HandleNotice(const obs_chat_event *event);
	void AppendNote(const QString &text);
	void RemoveLines(const QString &id, const QString &login);
	void Append(const QString &id, const QString &login, const QString &html);
	void Rebuild();

	static QString NameHtml(const obs_chat_event *event);
	static QString TextHtml(const obs_chat_event *event);
	static QString BadgesHtml(const obs_chat_event *event);
	static QString AlertHeadline(const obs_chat_event *event);
	static QString HighlightHtml(const QString &headline);
};
