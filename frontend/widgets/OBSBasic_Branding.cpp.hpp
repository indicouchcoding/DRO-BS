#include "frontend/build/frontend-widgets.pch.hpp"

/* DRO-BS menu bar (the "Scene Deck" design): the emblem and wordmark left of
 * File. The menus stay OBS's; CPU, GPU, dropped frames and fps are in the
 * status bar. */

namespace {

constexpr int kEmblemSize = 22;
constexpr int kWordmarkHeight = 14;

QPixmap BrandPixmap(const QString &path, QSize size, qreal dpr)
{
	QPixmap pixmap(path);
	if (pixmap.isNull()) {
		return pixmap;
	}
	pixmap = pixmap.scaled(size * dpr, Qt::KeepAspectRatio, Qt::SmoothTransformation);
	pixmap.setDevicePixelRatio(dpr);
	return pixmap;
}

} // namespace

void OBSBasic::InitDrobsBranding()
{
	QMenuBar *bar = ui->menubar;
	const qreal dpr = devicePixelRatioF();

	QWidget *brand = new QWidget(bar);
	brand->setObjectName("drobsBrand");
	QHBoxLayout *row = new QHBoxLayout(brand);
	row->setContentsMargins(8, 0, 10, 0);
	row->setSpacing(7);
	QLabel *emblem = new QLabel(brand);
	emblem->setPixmap(BrandPixmap(":/res/images/drobs-emblem.png", QSize(kEmblemSize, kEmblemSize), dpr));
	QLabel *wordmark = new QLabel(brand);
	const QPixmap word = BrandPixmap(":/res/images/drobs-wordmark.png", QSize(400, kWordmarkHeight), dpr);
	wordmark->setPixmap(word);
	wordmark->setAccessibleName("DRO-BS");
	row->addWidget(emblem);
	row->addWidget(wordmark);
	bar->setCornerWidget(brand, Qt::TopLeftCorner);

	/* The design calls the Sources dock "Layers". */
	ui->sourcesDock->setWindowTitle(QTStr("DROBS.Layers"));

	/* No DRO-BS website yet, and no Scene Collection menu for now: hidden,
	 * not deleted, so the code behind them keeps working. */
	ui->menuBasic_MainMenu_Help->removeAction(ui->actionWebsite);
	ui->menubar->removeAction(ui->sceneCollectionMenu->menuAction());
}
