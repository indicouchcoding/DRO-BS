#include "frontend/build/frontend-widgets.pch.hpp"

/* DRO-BS dock layout (the "Scene Deck" design), applied by Reset Docks and
 * on a new install's first start, after the upstream default:
 *
 *   left        | centre                 | right
 *   Destinations| scene deck             | Activity | Chat
 *   Controls    | canvas                 |          |
 *   Layers      |                        |          |
 *   Transitions | mixer                  |          |
 *
 * The scene deck shows the scenes, so their dock waits in the Docks menu.
 * Without the Multistream, Activity or Chat dock (a build without them) the
 * upstream default stays. */
void OBSBasic::ApplyDrobsDockLayout()
{
	QDockWidget *destinations = findChild<QDockWidget *>("drobsMultistreamDock");
	QDockWidget *activity = findChild<QDockWidget *>("drobsActivityDock");
	QDockWidget *chat = findChild<QDockWidget *>("drobsChatDock");
	if (!destinations || !activity || !chat) {
		return;
	}

	ui->scenesDock->setVisible(false);

	addDockWidget(Qt::LeftDockWidgetArea, destinations);
	splitDockWidget(destinations, controlsDock, Qt::Vertical);
	splitDockWidget(controlsDock, ui->sourcesDock, Qt::Vertical);
	splitDockWidget(ui->sourcesDock, ui->transitionsDock, Qt::Vertical);
	addDockWidget(Qt::RightDockWidgetArea, activity);
	splitDockWidget(activity, chat, Qt::Horizontal);
	addDockWidget(Qt::BottomDockWidgetArea, ui->mixerDock);

	const QList<QDockWidget *> shown{
		destinations, controlsDock, ui->sourcesDock, ui->transitionsDock, ui->mixerDock, activity, chat};
	for (QDockWidget *dock : shown) {
		dock->setFloating(false);
		dock->setVisible(true);
	}

	/* The design's proportions at 1920 x 1080 (left 280, Activity 280,
	 * Chat 400; the mixer a fifth of the height), kept within sizes that
	 * still read on a small window. */
	const int cx = width();
	const int cy = height();
	const int left = std::clamp(cx * 15 / 100, 220, 320);
	const int middle = std::clamp(cx * 15 / 100, 200, 300);
	const int right = std::clamp(cx * 21 / 100, 280, 420);
	resizeDocks({destinations, activity, chat}, {left, middle, right}, Qt::Horizontal);
	resizeDocks({destinations, controlsDock, ui->sourcesDock, ui->transitionsDock},
		    {cy * 26 / 100, cy * 22 / 100, cy * 38 / 100, cy * 14 / 100}, Qt::Vertical);
	resizeDocks({ui->mixerDock}, {cy * 20 / 100}, Qt::Vertical);
	layout()->activate();

	/* The reset layout is this one now: the model takes it, so a window
	 * change does not bring the upstream default back
	 * (obs-rust/obs-studio#5230). */
	dockLayout->Start(nullptr, saveState());
}
