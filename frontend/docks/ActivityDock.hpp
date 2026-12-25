#pragma once

#include <QDockWidget>

class OBSBasic;
class QLabel;
class QTimer;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

/* What an Activity entry is, for its icon. Saved by number: add new ones at
 * the end. */
enum class ActivityKind { Follow, Sub, Gift, Raid, Cheer, Redemption, HypeTrain, Poll, Prediction };

/* DRO-BS Activity dock: the channel's follows, subs, gifted subs, raids,
 * cheers, redemptions, hype trains, polls and predictions, newest first,
 * with an icon, "name" and what they did, and the time. The Chat dock reads
 * them from Twitch and passes them on (ChatDock::Activity). The list is kept
 * between starts (activity.json); each entry can be removed. */
class ActivityDock : public QDockWidget {
	Q_OBJECT

public:
	static ActivityDock *Create(OBSBasic *main);
	explicit ActivityDock(QWidget *parent);
	~ActivityDock() override;

	/* One event: who, and what they did ("raided with 38 viewers"). `at` is
	 * when (seconds since 1970) for one read from Twitch's history, or 0
	 * for one that happens now. */
	void Add(ActivityKind kind, const QString &who, const QString &what, qint64 at = 0);

private:
	QTreeWidget *list = nullptr;
	QLabel *empty = nullptr;
	QToolButton *clearButton = nullptr;
	QTimer *saveTimer = nullptr;
	/* The newest follow ever shown, and as it was on start: Twitch hands
	 * the last few over again then, and those must not repeat or come back
	 * after they were removed. */
	qint64 followsSeen = 0;
	qint64 followsSeenBefore = 0;

	bool SeenFollow(const QString &who, qint64 at) const;
	void Insert(ActivityKind kind, const QString &who, const QString &what, qint64 at);
	void Remove(QTreeWidgetItem *item);
	void ClearAll();
	void ShowMenu(const QPoint &pos);
	/* After any change: what shows, and a save soon. */
	void Changed();
	void Load();
	void Save();
};
