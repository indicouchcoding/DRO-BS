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

namespace {

/* The DRO-BS docks' look (the "Scene Deck" design, stage 3): glassy rounded
 * controls in translucent greys and the theme's highlight, so they follow
 * Customize. Only colors, borders and radii: nothing that costs a repaint.
 * Each sheet is the dock's own, so it wins over the theme's for its widgets. */

/* Layers: each layer a rounded row with its type icon on a chip, a faint
 * line between rows, and rounded toolbar buttons. */
constexpr const char *kDrobsLayersStyle = R"(
SourceTreeItem {
	border: 1px solid transparent;
	border-bottom: 1px solid rgba(127, 127, 127, 40);
	border-radius: 10px;
	padding: 4px 6px;
}
SourceTreeItem:hover {
	background: rgba(127, 127, 127, 30);
}
.source-icon {
	background: rgba(127, 127, 127, 45);
	border-radius: 7px;
	padding: 4px;
}
SourceTree::item:selected {
	border-radius: 10px;
}
QToolBar QToolButton {
	background: qlineargradient(x1: 0, y1: 0, x2: 0, y2: 1, stop: 0 rgba(255, 255, 255, 22), stop: 1 rgba(255, 255, 255, 6));
	border: 1px solid rgba(127, 127, 127, 80);
	border-radius: 9px;
	padding: 4px;
	margin: 2px;
}
QToolBar QToolButton:hover {
	border-color: palette(highlight);
}
)";

/* Controls: a big Start Streaming in the theme's highlight (red while live,
 * amber in a test) and rounded glass buttons for the rest. */
constexpr const char *kDrobsControlsStyle = R"(
QPushButton {
	background: qlineargradient(x1: 0, y1: 0, x2: 0, y2: 1, stop: 0 rgba(255, 255, 255, 22), stop: 1 rgba(255, 255, 255, 6));
	border: 1px solid rgba(127, 127, 127, 80);
	border-radius: 11px;
	min-height: 34px;
	max-height: 34px;
	padding: 0px 10px;
}
QPushButton:hover, QPushButton:focus {
	border-color: palette(highlight);
}
QPushButton.state-active {
	background: rgba(127, 127, 127, 55);
	border-color: palette(highlight);
}
#streamButton {
	min-height: 42px;
	max-height: 42px;
	border: 0px;
	border-radius: 12px;
	font-weight: bold;
	background: palette(highlight);
	color: palette(highlighted-text);
}
#streamButton:hover {
	border: 2px solid rgba(255, 255, 255, 90);
}
#streamButton.state-active {
	background: rgb(215, 38, 61);
	color: white;
}
#streamButton.state-test {
	background: rgb(176, 104, 0);
	color: white;
}
#testStreamButton:checked {
	background: rgba(214, 137, 16, 70);
	border-color: rgb(214, 137, 16);
}
)";

/* Destinations: each destination a rounded row, rounded buttons. */
constexpr const char *kDrobsDestinationsStyle = R"(
QTreeWidget {
	background: transparent;
	border: 0px;
}
QTreeWidget::item {
	border-radius: 9px;
	padding: 6px 4px;
	margin: 2px 0px;
	background: rgba(127, 127, 127, 22);
}
QTreeWidget::item:selected {
	background: rgba(127, 127, 127, 50);
	border: 1px solid palette(highlight);
}
QPushButton {
	background: qlineargradient(x1: 0, y1: 0, x2: 0, y2: 1, stop: 0 rgba(255, 255, 255, 22), stop: 1 rgba(255, 255, 255, 6));
	border: 1px solid rgba(127, 127, 127, 80);
	border-radius: 9px;
	padding: 4px 12px;
}
QPushButton:hover, QPushButton:focus {
	border-color: palette(highlight);
}
)";

} // namespace

/* Applied once all DRO-BS docks exist; a dock a build leaves out is skipped. */
void OBSBasic::ApplyDrobsDockStyles()
{
	ui->sourcesDock->widget()->setStyleSheet(kDrobsLayersStyle);
	controlsDock->widget()->setStyleSheet(kDrobsControlsStyle);
	if (auto *destinations = findChild<QDockWidget *>("drobsMultistreamDock")) {
		destinations->widget()->setStyleSheet(kDrobsDestinationsStyle);
	}
}
