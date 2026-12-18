#pragma once

#include <QDockWidget>

class OBSBasic;
class QLabel;
class QTreeWidget;

/* DRO-BS Activity dock: the channel's subs, gifted subs, raids and cheers,
 * newest first, as "name" and what they did, with the time. The Chat dock
 * reads them from Twitch chat and passes them on (ChatDock::Activity), so
 * the list fills while the Chat dock is connected to a channel. */
class ActivityDock : public QDockWidget {
	Q_OBJECT

public:
	static ActivityDock *Create(OBSBasic *main);
	explicit ActivityDock(QWidget *parent);

	/* One event: who, and what they did ("raided with 38 viewers"). */
	void Add(const QString &who, const QString &what, qint64 at = 0);

private:
	QTreeWidget *list = nullptr;
	QLabel *empty = nullptr;
};
