#pragma once

/* DROBS chat: stream info at the top of the Chat dock (the "Scene Deck"
 * design). Shows whether the channel read is live, with viewers and
 * uptime, and its title and category; on the user's own channel a pencil
 * edits the title and category. It asks Twitch once a minute, and only
 * while the dock is on screen. Parsing is rust/obs-chat's stream_info. */

#include <QDialog>
#include <QFrame>
#include <QString>

#include <functional>

class QLabel;
class QLineEdit;
class QListWidget;
class QNetworkAccessManager;
class QTimer;
class QToolButton;

class StreamInfoBar : public QFrame {
public:
	using Done = std::function<void(int httpStatus, const QByteArray &body)>;
	/* A signed-in Helix request: verb, URL, body (PATCH), then `done`. */
	using Request =
		std::function<void(const QByteArray &verb, const QString &url, const QByteArray &body, Done done)>;

	StreamInfoBar(QWidget *parent, Request request);

	/* The channel read (empty hides the bar) and whether it is the
	 * signed-in user's own with permission to edit it. When it is not,
	 * `whyNot` is the greyed pencil's tooltip (empty: no pencil). */
	void SetChannel(const QString &broadcasterId, bool editable, const QString &whyNot = QString());
	/* Refreshes only while the dock is on screen. */
	void SetActive(bool active);

private:
	Request request;
	QString broadcasterId;
	QString title;
	QString category;
	QString categoryId;
	bool editable = false;
	bool active = false;
	int generation = 0;

	QLabel *liveLabel = nullptr;
	QLabel *titleLabel = nullptr;
	QLabel *categoryLabel = nullptr;
	QToolButton *editButton = nullptr;
	QTimer *timer = nullptr;

	void Refresh();
	void ShowChannel(const QByteArray &body);
	void ShowStream(int httpStatus, const QByteArray &body);
	void Edit();
};

/* Edits the title and category (PATCH /channels). */
class StreamInfoDialog : public QDialog {
public:
	StreamInfoDialog(QWidget *parent, StreamInfoBar::Request request, const QString &broadcasterId,
			 const QString &title, const QString &category, const QString &categoryId);

	/* Called after Twitch saved the change. */
	std::function<void()> saved;

private:
	StreamInfoBar::Request request;
	QString broadcasterId;
	QString chosenCategoryId;
	/* The name that belongs to the id: other text in the box is a search,
	 * not a choice. */
	QString chosenCategory;
	QNetworkAccessManager *images = nullptr;
	QLineEdit *titleEdit = nullptr;
	QLineEdit *categoryEdit = nullptr;
	QListWidget *results = nullptr;
	QLabel *error = nullptr;
	QTimer *searchTimer = nullptr;
	int searchGeneration = 0;

	void Search();
	void ShowResults(const QByteArray &body);
	/* A category's box art as its icon in the list. */
	void LoadBoxArt(int row, const QString &url, int asked);
	void Save();
};
