#include "frontend/build/frontend-components.pch.hpp"

namespace {

/* Tile previews at 16:9; the label sits under them. */
constexpr int kThumbWidth = 176;
constexpr int kThumbHeight = 99;
/* The live scene's tile refreshes this often (other tiles follow the
 * ThumbnailManager's own idle pace); never in low-spec mode. */
constexpr int kLiveRefreshMs = 1500;
/* List mode: one row of scene-name pills. */
constexpr int kPillHeight = 32;

/* The deck's own look: name pills in list mode and the Tiles/List switch,
 * in translucent greys and the theme's highlight. */
constexpr const char *kSceneDeckStyle = R"(
#sceneDeckPill, #sceneDeckViewToggle {
	border: 1px solid rgba(127, 127, 127, 80);
	border-radius: 16px;
	padding: 0px 14px;
	background: rgba(127, 127, 127, 25);
}
#sceneDeckPill:hover, #sceneDeckViewToggle:hover {
	border-color: palette(highlight);
}
#sceneDeckPill:checked {
	border: 2px solid palette(highlight);
	background: rgba(127, 127, 127, 55);
}
)";

void SceneDeckEvent(enum obs_frontend_event event, void *data)
{
	auto *deck = static_cast<SceneDeck *>(data);
	switch (event) {
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
	case OBS_FRONTEND_EVENT_SCENE_LIST_CHANGED:
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
		QMetaObject::invokeMethod(deck, &SceneDeck::Refresh, Qt::QueuedConnection);
		break;
	case OBS_FRONTEND_EVENT_SCENE_CHANGED:
	case OBS_FRONTEND_EVENT_PREVIEW_SCENE_CHANGED:
	case OBS_FRONTEND_EVENT_STUDIO_MODE_ENABLED:
	case OBS_FRONTEND_EVENT_STUDIO_MODE_DISABLED:
		QMetaObject::invokeMethod(deck, &SceneDeck::UpdateTiles, Qt::QueuedConnection);
		break;
	default:
		break;
	}
}

void ShowScene(const OBSWeakSource &weak)
{
	OBSSource scene = OBSGetStrongRef(weak);
	if (!scene) {
		return;
	}
	if (obs_frontend_preview_program_mode_active()) {
		obs_frontend_set_current_preview_scene(scene);
	} else {
		obs_frontend_set_current_scene(scene);
	}
}

} // namespace

SceneDeck::SceneDeck(OBSBasic *main_) : QFrame(main_), main(main_)
{
	setObjectName("sceneDeck");

	QHBoxLayout *outer = new QHBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 6);

	QScrollArea *scroll = new QScrollArea(this);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setWidgetResizable(true);
	scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);

	QWidget *strip = new QWidget(scroll);
	row = new QHBoxLayout(strip);
	row->setContentsMargins(0, 0, 0, 0);
	row->setSpacing(10);

	addButton = new QToolButton(strip);
	addButton->setText("+");
	addButton->setToolTip(QTStr("Basic.Main.AddSceneDlg.Title"));
	addButton->setAccessibleName(QTStr("Basic.Main.AddSceneDlg.Title"));
	addButton->setFixedSize(48, kThumbHeight + 28);
	/* OBSBasic's own Add Scene dialog (a private slot, so by name). */
	connect(addButton, &QToolButton::clicked, this,
		[this]() { QMetaObject::invokeMethod(main, "on_actionAddScene_triggered"); });
	row->addWidget(addButton);
	row->addStretch();

	scroll->setWidget(strip);
	outer->addWidget(scroll);

	viewToggle = new QToolButton(this);
	viewToggle->setObjectName("sceneDeckViewToggle");
	viewToggle->setFixedHeight(kPillHeight);
	connect(viewToggle, &QToolButton::clicked, this, [this]() { SetListMode(!listMode); });
	outer->addWidget(viewToggle, 0, Qt::AlignTop);
	setStyleSheet(kSceneDeckStyle);
	listMode = config_get_bool(App()->GetUserConfig(), "DROBS", "SceneDeckList");

	liveTimer = new QTimer(this);
	connect(liveTimer, &QTimer::timeout, this, &SceneDeck::RefreshLive);
	liveTimer->start(kLiveRefreshMs);

	obs_frontend_add_event_callback(SceneDeckEvent, this);
	SetListMode(listMode);
}

SceneDeck::~SceneDeck()
{
	obs_frontend_remove_event_callback(SceneDeckEvent, this);
}

void SceneDeck::Refresh()
{
	for (Tile &tile : tiles) {
		if (tile.button) {
			tile.button->deleteLater();
		}
	}
	tiles.clear();

	obs_frontend_source_list scenes = {};
	obs_frontend_get_scenes(&scenes);
	for (size_t i = 0; i < scenes.sources.num; i++) {
		obs_source_t *source = scenes.sources.array[i];
		const QString name = QT_UTF8(obs_source_get_name(source));

		QToolButton *button = new QToolButton(row->parentWidget());
		button->setText(name);
		button->setToolTip(name);
		button->setCheckable(true);

		Tile tile;
		tile.scene = OBSGetWeakRef(source);
		tile.button = button;
		if (!listMode) {
			button->setObjectName("sceneDeckTile");
			button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
			button->setIconSize(QSize(kThumbWidth, kThumbHeight));
			tile.view = App()->thumbnails()->createView(button, source);
			tile.pixmap = tile.view->getPixmap();
			connect(tile.view, &ThumbnailView::updated, this,
				[this, i](const QPixmap &pixmap) { SetTilePixmap(i, pixmap); });
		} else {
			/* Names only: no thumbnail view, so nothing renders previews. */
			button->setObjectName("sceneDeckPill");
			button->setToolButtonStyle(Qt::ToolButtonTextOnly);
			button->setFixedHeight(kPillHeight);
		}
		connect(button, &QToolButton::clicked, this, [this, weak = tile.scene]() {
			ShowScene(weak);
			UpdateTiles();
		});
		button->setContextMenuPolicy(Qt::CustomContextMenu);
		connect(button, &QToolButton::customContextMenuRequested, this,
			[this, i](const QPoint &pos) { ShowTileMenu(i, pos); });

		row->insertWidget(static_cast<int>(i), button);
		tiles.push_back(std::move(tile));
	}
	obs_frontend_source_list_free(&scenes);

	UpdateTiles();
}

void SceneDeck::UpdateTiles()
{
	OBSSourceAutoRelease program = obs_frontend_get_current_scene();
	OBSSourceAutoRelease preview =
		obs_frontend_preview_program_mode_active() ? obs_frontend_get_current_preview_scene() : nullptr;

	for (Tile &tile : tiles) {
		if (!tile.button) {
			continue;
		}
		OBSSource scene = OBSGetStrongRef(tile.scene);
		const bool live = scene && scene.Get() == program.Get();
		const bool previewed = scene && preview && scene.Get() == preview.Get();
		const QSignalBlocker block(tile.button);
		tile.button->setChecked(live || previewed);
		if (listMode) {
			/* The live scene's pill says so with a dot. */
			const QString name = scene ? QT_UTF8(obs_source_get_name(scene)) : QString();
			tile.button->setText(live ? QStringLiteral("\u25CF ") + name : name);
			continue;
		}
		tile.button->setIcon(TileImage(tile.pixmap, live));
	}
}

void SceneDeck::SetTilePixmap(size_t index, const QPixmap &pixmap)
{
	if (index >= tiles.size()) {
		return;
	}
	tiles[index].pixmap = pixmap;
	UpdateTiles();
}

/* The live scene changes on screen, so its tile asks for a fresh frame; the
 * rest follow the ThumbnailManager's idle pace. Not in low-spec mode, nor
 * while the deck is hidden. */
void SceneDeck::RefreshLive()
{
	if (!isVisible() || main->LowSpecMode()) {
		return;
	}
	OBSSourceAutoRelease program = obs_frontend_get_current_scene();
	for (Tile &tile : tiles) {
		OBSSource scene = OBSGetStrongRef(tile.scene);
		if (scene && scene.Get() == program.Get() && tile.view) {
			tile.view->requestUpdate();
			break;
		}
	}
}

/* The tile's preview at the tile's size, with an orange LIVE badge on the
 * scene that is on air. */
QPixmap SceneDeck::TileImage(const QPixmap &pixmap, bool live) const
{
	const qreal dpr = devicePixelRatioF();
	const QSize size = QSize(kThumbWidth, kThumbHeight) * dpr;
	QPixmap image(size);
	image.fill(QColor(0x15, 0x17, 0x1C));
	QPainter painter(&image);
	painter.setRenderHint(QPainter::SmoothPixmapTransform);
	if (!pixmap.isNull()) {
		const QPixmap scaled = pixmap.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
		painter.drawPixmap((size.width() - scaled.width()) / 2, (size.height() - scaled.height()) / 2, scaled);
	}
	if (live) {
		painter.setRenderHint(QPainter::Antialiasing);
		const QRectF badge(6 * dpr, 6 * dpr, 38 * dpr, 16 * dpr);
		painter.setPen(Qt::NoPen);
		painter.setBrush(QColor(0xFF, 0x6B, 0x1A));
		painter.drawRoundedRect(badge, 4 * dpr, 4 * dpr);
		QFont font = painter.font();
		font.setBold(true);
		font.setPixelSize(static_cast<int>(10 * dpr));
		painter.setFont(font);
		painter.setPen(QColor(0x0D, 0x0E, 0x11));
		painter.drawText(badge, Qt::AlignCenter, QTStr("DROBS.SceneDeck.Live"));
	}
	painter.end();
	image.setDevicePixelRatio(dpr);
	return image;
}

/* What the Scenes dock's menu had, for the tile's own scene: the deck
 * replaces that dock in the DRO-BS layout. Nothing here switches scenes. */
void SceneDeck::ShowTileMenu(size_t index, const QPoint &pos)
{
	if (index >= tiles.size() || !tiles[index].button) {
		return;
	}
	OBSSource scene = OBSGetStrongRef(tiles[index].scene);
	if (!scene) {
		return;
	}
	const bool first = index == 0;
	const bool last = index + 1 == tiles.size();

	QMenu menu(this);
	auto add = [&](const QString &text, OBSBasic::DeckSceneAction action, bool enabled = true) {
		QAction *item = menu.addAction(text, this,
					       [this, scene, action]() { main->RunDeckSceneAction(scene, action); });
		item->setEnabled(enabled);
	};
	add(QTStr("Rename"), OBSBasic::DeckSceneAction::Rename);
	add(QTStr("Duplicate"), OBSBasic::DeckSceneAction::Duplicate);
	add(QTStr("Filters"), OBSBasic::DeckSceneAction::Filters);
	menu.addSeparator();
	add(QTStr("DROBS.SceneDeck.MoveLeft"), OBSBasic::DeckSceneAction::MoveLeft, !first);
	add(QTStr("DROBS.SceneDeck.MoveRight"), OBSBasic::DeckSceneAction::MoveRight, !last);
	add(QTStr("DROBS.SceneDeck.MoveFirst"), OBSBasic::DeckSceneAction::MoveFirst, !first);
	add(QTStr("DROBS.SceneDeck.MoveLast"), OBSBasic::DeckSceneAction::MoveLast, !last);
	menu.addSeparator();
	add(QTStr("Remove"), OBSBasic::DeckSceneAction::Remove);
	menu.exec(tiles[index].button->mapToGlobal(pos));
}

/* Tiles with previews, or one row of name pills; the deck's height follows. */
void SceneDeck::SetListMode(bool list)
{
	listMode = list;
	config_set_bool(App()->GetUserConfig(), "DROBS", "SceneDeckList", list);
	viewToggle->setText(QTStr(list ? "DROBS.SceneDeck.ShowTiles" : "DROBS.SceneDeck.ShowList"));
	viewToggle->setToolTip(QTStr(list ? "DROBS.SceneDeck.ShowTiles.Tip" : "DROBS.SceneDeck.ShowList.Tip"));
	addButton->setFixedSize(list ? QSize(kPillHeight, kPillHeight) : QSize(48, kThumbHeight + 28));
	setFixedHeight(list ? kPillHeight + 14 : kThumbHeight + 52);
	Refresh();
}
