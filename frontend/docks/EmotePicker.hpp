#pragma once

/* DROBS chat: the emote picker beside the chat send box. A popup grid of
 * the signed-in user's Twitch emotes and the channel's and global 7TV,
 * BetterTTV and FrankerFaceZ emotes, with a search box. It shows still
 * images and downloads only the ones scrolled into view, so it stays light
 * on an old PC. Clicking an emote hands its name to the send box. */

#include <QFrame>
#include <QHash>
#include <QIcon>
#include <QSet>
#include <QString>

#include <functional>

class QImage;
class QLabel;
class QLineEdit;
class QListWidget;
class QNetworkAccessManager;
class QUrl;

class EmotePicker : public QFrame {
public:
	/* The picker's list for a search: obs_chat_catalog_picker's lines. */
	using Lister = std::function<QString(const QString &filter)>;
	/* An image the chat view already has, or a null image. */
	using Cached = std::function<QImage(const QUrl &url)>;

	/* The most emotes listed at once; the search box finds the rest. */
	static constexpr size_t kLimit = 400;

	EmotePicker(QWidget *parent, Lister lister, Cached cached);

	/* Called with the emote's name when one is clicked. */
	std::function<void(const QString &name)> picked;

	/* Shows the picker with its bottom-right corner at `corner`. */
	void Popup(const QPoint &corner);
	/* Lists again, keeping the search (more emotes arrived). */
	void Refill();

private:
	QLineEdit *search = nullptr;
	QListWidget *grid = nullptr;
	QLabel *empty = nullptr;
	QNetworkAccessManager *network = nullptr;
	Lister lister;
	Cached cached;
	QHash<QString, QIcon> icons;
	QSet<QString> pending;

	void FetchVisible();
	void Fetch(const QString &url);
	void Loaded(const QString &url, const QByteArray &bytes);
	void ShowIcon(const QString &url);
};
