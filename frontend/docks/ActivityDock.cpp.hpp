#include "frontend/build/frontend-chat.pch.hpp"

namespace {

/* Enough for a long stream; older events fall off the end. */
constexpr int kMaxEvents = 200;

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
	list->setColumnCount(2);
	list->setHeaderHidden(true);
	list->setRootIsDecorated(false);
	list->setSelectionMode(QAbstractItemView::NoSelection);
	list->setFocusPolicy(Qt::NoFocus);
	list->setWordWrap(true);
	list->header()->setStretchLastSection(false);
	list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	list->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	list->setVisible(false);
	layout->addWidget(list, 1);

	setWidget(content);
}

void ActivityDock::Add(const QString &who, const QString &what, qint64 at)
{
	const QDateTime when = at > 0 ? QDateTime::fromSecsSinceEpoch(at) : QDateTime::currentDateTime();
	QTreeWidgetItem *item = new QTreeWidgetItem();
	item->setText(0, QString("%1 %2").arg(who, what));
	item->setToolTip(0, item->text(0));
	/* Older than today (recent follows on start): the date too. */
	const bool today = when.toLocalTime().date() == QDate::currentDate();
	item->setText(1, when.toLocalTime().toString(today ? "HH:mm" : "MMM d HH:mm"));
	item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
	item->setForeground(1, palette().color(QPalette::PlaceholderText));
	list->insertTopLevelItem(0, item);

	while (list->topLevelItemCount() > kMaxEvents) {
		delete list->takeTopLevelItem(list->topLevelItemCount() - 1);
	}
	empty->setVisible(false);
	list->setVisible(true);
}
