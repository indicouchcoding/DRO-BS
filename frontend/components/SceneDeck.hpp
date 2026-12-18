#pragma once

#include <obs.hpp>

#include <QFrame>
#include <QPixmap>
#include <QPointer>

#include <vector>

class OBSBasic;
class QHBoxLayout;
class QTimer;
class QToolButton;
class ThumbnailView;

/* DRO-BS scene deck (the "Scene Deck" design): a row of scene tiles with
 * live previews above the canvas. Clicking a tile switches to that scene,
 * or previews it in Studio Mode; right-clicking one renames, duplicates,
 * reorders or removes it without switching. The previews come from the app's shared
 * ThumbnailManager, so the deck adds no render pass of its own. */
class SceneDeck : public QFrame {
	Q_OBJECT

public:
	explicit SceneDeck(OBSBasic *main);
	~SceneDeck() override;

	/* Rebuild the tiles from the current scene list. */
	void Refresh();
	/* Mark the live and previewed scenes. */
	void UpdateTiles();

private:
	struct Tile {
		OBSWeakSource scene;
		QPointer<QToolButton> button;
		QPointer<ThumbnailView> view;
		QPixmap pixmap;
	};

	OBSBasic *main;
	QHBoxLayout *row = nullptr;
	QToolButton *addButton = nullptr;
	/* Tiles (live previews) or a list (scene names only, no previews: the
	 * lighter choice); DROBS/SceneDeckList remembers it. */
	QToolButton *viewToggle = nullptr;
	bool listMode = false;
	QTimer *liveTimer = nullptr;
	std::vector<Tile> tiles;

	void SetTilePixmap(size_t index, const QPixmap &pixmap);
	/* Rename, duplicate, filters, reorder and remove for one tile. */
	void ShowTileMenu(size_t index, const QPoint &pos);
	void RefreshLive();
	void SetListMode(bool list);
	QPixmap TileImage(const QPixmap &pixmap, bool live) const;
};
