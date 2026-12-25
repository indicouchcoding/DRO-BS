#include "frontend/build/frontend-chat.pch.hpp"

/* DRO-BS Activity dock: see ActivityDock.hpp. */

namespace {

/* Enough for a long stream; older events fall off the end. */
constexpr int kMaxEvents = 200;
/* Several events at once are one write. */
constexpr int kSaveDelayMs = 1000;
/* The same follow, told by EventSub (as it happens) and by the follower
 * list (when Twitch recorded it). */
constexpr qint64 kSameFollowSeconds = 600;

constexpr int kTextColumn = 0;
constexpr int kTimeColumn = 1;
constexpr int kRemoveColumn = 2;

constexpr int kKindRole = Qt::UserRole + 1;
constexpr int kWhoRole = Qt::UserRole + 2;
constexpr int kWhatRole = Qt::UserRole + 3;
constexpr int kAtRole = Qt::UserRole + 4;

/* In ActivityKind's order: images/drobs-act-<name>.svg. */
constexpr std::array<const char *, 9> kIcons = {"follow", "sub",  "gift", "raid",   "cheer",
						"redeem", "hype", "poll", "predict"};

QIcon KindIcon(ActivityKind kind)
{
	return QIcon(QString(":/res/images/drobs-act-%1.svg").arg(kIcons.at(static_cast<size_t>(kind))));
}

QString ActivityFile()
{
	const BPtr<char> path(GetAppConfigPathPtr("obs-studio/activity.json"));
	return QString::fromUtf8(path.Get());
}

/* The time today, the date too before that. */
QString TimeText(qint64 at)
{
	const QDateTime when = QDateTime::fromSecsSinceEpoch(at);
	return when.toString(when.date() == QDate::currentDate() ? "HH:mm" : "MMM d HH:mm");
}

} // namespace

ActivityDock *ActivityDock::Create(OBSBasic *main)
{
	auto *dock = new ActivityDock(main);
	main->AddDockWidget(dock, Qt::RightDockWidgetArea);
	/* The saved dock layout shows it again if the user had it open. */
	dock->setVisible(false);
	return dock;
}

ActivityDock::ActivityDock(QWidget *parent) : QDockWidget(parent)
{
	setObjectName("drobsActivityDock");
	setWindowTitle(QTStr("DROBS.Activity"));

	QWidget *content = new QWidget(this);
	QVBoxLayout *layout = new QVBoxLayout(content);
	layout->setContentsMargins(4, 4, 4, 4);

	empty = new QLabel(QTStr("DROBS.Activity.Empty"), content);
	empty->setWordWrap(true);
	empty->setAlignment(Qt::AlignTop | Qt::AlignLeft);
	empty->setProperty("class", "text-muted");
	layout->addWidget(empty);

	list = new QTreeWidget(content);
	list->setColumnCount(3);
	list->setHeaderHidden(true);
	list->setRootIsDecorated(false);
	list->setIndentation(0);
	list->setIconSize(QSize(18, 18));
	list->setSelectionMode(QAbstractItemView::NoSelection);
	list->setFocusPolicy(Qt::NoFocus);
	list->setWordWrap(true);
	list->setContextMenuPolicy(Qt::CustomContextMenu);
	list->setStyleSheet("QTreeWidget::item { padding: 4px 2px; border-bottom: 1px solid rgba(127,127,127,45); }");
	list->header()->setStretchLastSection(false);
	list->header()->setSectionResizeMode(kTextColumn, QHeaderView::Stretch);
	list->header()->setSectionResizeMode(kTimeColumn, QHeaderView::ResizeToContents);
	list->header()->setSectionResizeMode(kRemoveColumn, QHeaderView::ResizeToContents);
	layout->addWidget(list, 1);

	clearButton = new QToolButton(content);
	clearButton->setText(QTStr("DROBS.Activity.ClearAll"));
	clearButton->setAutoRaise(true);
	layout->addWidget(clearButton, 0, Qt::AlignRight);

	saveTimer = new QTimer(this);
	saveTimer->setSingleShot(true);
	saveTimer->setInterval(kSaveDelayMs);
	connect(saveTimer, &QTimer::timeout, this, &ActivityDock::Save);
	connect(clearButton, &QToolButton::clicked, this, &ActivityDock::ClearAll);
	connect(list, &QWidget::customContextMenuRequested, this, &ActivityDock::ShowMenu);
	connect(list, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *item, int column) {
		if (column == kRemoveColumn) {
			Remove(item);
		}
	});

	setWidget(content);
	Load();
}

ActivityDock::~ActivityDock()
{
	if (saveTimer->isActive()) {
		Save();
	}
}

bool ActivityDock::SeenFollow(const QString &who, qint64 at) const
{
	if (at <= followsSeenBefore) {
		return true;
	}
	for (int i = 0; i < list->topLevelItemCount(); i++) {
		const QTreeWidgetItem *item = list->topLevelItem(i);
		if (item->data(0, kKindRole).toInt() == static_cast<int>(ActivityKind::Follow) &&
		    item->data(0, kWhoRole).toString() == who &&
		    std::abs(item->data(0, kAtRole).toLongLong() - at) < kSameFollowSeconds) {
			return true;
		}
	}
	return false;
}

void ActivityDock::Add(ActivityKind kind, const QString &who, const QString &what, qint64 at)
{
	const qint64 when = at > 0 ? at : QDateTime::currentSecsSinceEpoch();
	if (kind == ActivityKind::Follow) {
		if (at > 0 && SeenFollow(who, at)) {
			return;
		}
		followsSeen = std::max(followsSeen, when);
	}
	Insert(kind, who, what, when);
	Changed();
}

/* Newest first; one from Twitch's history goes where its time belongs. */
void ActivityDock::Insert(ActivityKind kind, const QString &who, const QString &what, qint64 at)
{
	auto *item = new QTreeWidgetItem();
	item->setData(0, kKindRole, static_cast<int>(kind));
	item->setData(0, kWhoRole, who);
	item->setData(0, kWhatRole, what);
	item->setData(0, kAtRole, at);
	item->setIcon(kTextColumn, KindIcon(kind));
	item->setText(kTextColumn, QString("%1 %2").arg(who, what));
	item->setToolTip(kTextColumn, item->text(kTextColumn));
	item->setText(kTimeColumn, TimeText(at));
	item->setTextAlignment(kTimeColumn, Qt::AlignRight | Qt::AlignVCenter);
	item->setText(kRemoveColumn, QString(QChar(0x00D7)));
	item->setToolTip(kRemoveColumn, QTStr("DROBS.Activity.Remove"));
	const QColor muted = palette().color(QPalette::PlaceholderText);
	item->setForeground(kTimeColumn, muted);
	item->setForeground(kRemoveColumn, muted);

	int row = 0;
	while (row < list->topLevelItemCount() && list->topLevelItem(row)->data(0, kAtRole).toLongLong() > at) {
		row++;
	}
	list->insertTopLevelItem(row, item);
	while (list->topLevelItemCount() > kMaxEvents) {
		delete list->takeTopLevelItem(list->topLevelItemCount() - 1);
	}
}

void ActivityDock::Changed()
{
	const bool any = list->topLevelItemCount() > 0;
	empty->setVisible(!any);
	list->setVisible(any);
	clearButton->setVisible(any);
	saveTimer->start();
}

void ActivityDock::Remove(QTreeWidgetItem *item)
{
	delete list->takeTopLevelItem(list->indexOfTopLevelItem(item));
	Changed();
}

void ActivityDock::ClearAll()
{
	if (OBSMessageBox::question(this, QTStr("DROBS.Activity.ClearAll"), QTStr("DROBS.Activity.ClearAsk")) ==
	    QMessageBox::Yes) {
		list->clear();
		Changed();
	}
}

void ActivityDock::ShowMenu(const QPoint &pos)
{
	QTreeWidgetItem *item = list->itemAt(pos);
	QMenu menu(this);
	QAction *remove = item ? menu.addAction(QTStr("DROBS.Activity.Remove")) : nullptr;
	QAction *copy = item ? menu.addAction(QTStr("Copy")) : nullptr;
	QAction *clear = menu.addAction(QTStr("DROBS.Activity.ClearAll"));
	const QString text = item ? item->text(kTextColumn) : QString();
	const QAction *chosen = menu.exec(list->viewport()->mapToGlobal(pos));
	if (!chosen) {
		return;
	}
	if (chosen == clear) {
		ClearAll();
	} else if (chosen == copy) {
		QGuiApplication::clipboard()->setText(text);
	} else if (chosen == remove && list->indexOfTopLevelItem(item) >= 0) {
		/* Still listed: old ones can fall off while the menu is open. */
		Remove(item);
	}
}

void ActivityDock::Load()
{
	QFile file(ActivityFile());
	if (file.open(QIODevice::ReadOnly)) {
		const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
		followsSeen = root["followsSeen"].toInteger();
		const QJsonArray events = root["events"].toArray();
		for (qsizetype i = 0; i < events.size(); i++) {
			const QJsonObject event = events.at(i).toObject();
			const int kind = event["kind"].toInt(-1);
			const qint64 at = event["at"].toInteger();
			if (kind >= 0 && kind < static_cast<int>(kIcons.size()) && at > 0) {
				Insert(static_cast<ActivityKind>(kind), event["who"].toString(),
				       event["what"].toString(), at);
			}
		}
	}
	followsSeenBefore = followsSeen;
	Changed();
	saveTimer->stop();
}

void ActivityDock::Save()
{
	saveTimer->stop();
	QJsonArray events;
	for (int i = 0; i < list->topLevelItemCount(); i++) {
		const QTreeWidgetItem *item = list->topLevelItem(i);
		events.append(QJsonObject{{"kind", item->data(0, kKindRole).toInt()},
					  {"who", item->data(0, kWhoRole).toString()},
					  {"what", item->data(0, kWhatRole).toString()},
					  {"at", item->data(0, kAtRole).toLongLong()}});
	}
	const QJsonObject root{{"followsSeen", followsSeen}, {"events", events}};
	QSaveFile file(ActivityFile());
	if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(root).toJson(QJsonDocument::Compact)) < 0 ||
	    !file.commit()) {
		blog(LOG_WARNING, "[Activity] Could not save the feed: %s", file.errorString().toUtf8().constData());
	}
}
