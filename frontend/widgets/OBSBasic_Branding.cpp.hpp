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

/* Customize's presets: Midnight, DRO-BS (the default) and Sakura, then the
 * user's own colors. Each is a theme in data/themes, variables only. */
constexpr const char *kDrobsThemeId = "io.github.indicouchcoding.DROBS";
/* Every DRO-BS theme's id starts with this. */
constexpr const char *kDrobsThemePrefix = "io.github.indicouchcoding.DROBS";
constexpr const char *kCustomThemeId = "io.github.indicouchcoding.DROBS.Custom";
struct DrobsPreset {
	const char *id;
	const char *label;
};
constexpr DrobsPreset kDrobsPresets[] = {
	{"io.github.indicouchcoding.DROBS.Midnight", "DROBS.Customize.Midnight"},
	{kDrobsThemeId, "DROBS.Customize.DROBS"},
	{"io.github.indicouchcoding.DROBS.Sakura", "DROBS.Customize.Sakura"},
};

QColor ConfigColor(const char *name, const QColor &fallback)
{
	const char *value = config_get_string(App()->GetUserConfig(), "DROBS", name);
	const QColor color(QString::fromUtf8(value ? value : ""));
	return color.isValid() ? color : fallback;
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

	InitDrobsCustomize();
}

/* Customize, between Tools and Help: the three preset themes and custom
 * primary and accent colors. Settings > Appearance still lists every theme. */
void OBSBasic::InitDrobsCustomize()
{
	QMenu *menu = new QMenu(QTStr("DROBS.Customize"), ui->menubar);
	menu->setObjectName("drobsCustomizeMenu");
	ui->menubar->insertMenu(ui->menuBasic_MainMenu_Help->menuAction(), menu);

	auto *group = new QActionGroup(menu);
	group->setExclusive(true);
	for (const DrobsPreset &preset : kDrobsPresets) {
		QAction *action = menu->addAction(QTStr(preset.label));
		action->setCheckable(true);
		action->setData(QString::fromUtf8(preset.id));
		group->addAction(action);
		connect(action, &QAction::triggered, this,
			[this, id = QString::fromUtf8(preset.id)]() { ApplyDrobsTheme(id); });
	}
	menu->addSeparator();
	QAction *custom = menu->addAction(QTStr("DROBS.Customize.Custom"));
	custom->setCheckable(true);
	custom->setData(QString::fromUtf8(kCustomThemeId));
	group->addAction(custom);
	connect(custom, &QAction::triggered, this, &OBSBasic::EditDrobsCustomColors);

	/* Tick the theme in use, which Settings may have changed. */
	connect(menu, &QMenu::aboutToShow, this, [group]() {
		const OBSTheme *theme = App()->GetTheme();
		const QList<QAction *> actions = group->actions();
		for (QAction *action : actions) {
			action->setChecked(theme && action->data().toString() == theme->id);
		}
	});
}

void OBSBasic::ApplyDrobsTheme(const QString &id)
{
	if (!App()->SetTheme(id)) {
		blog(LOG_WARNING, "[DROBS] Theme %s not found", QT_TO_UTF8(id));
		return;
	}
	config_t *user = App()->GetUserConfig();
	config_set_string(user, "Appearance", "Theme", QT_TO_UTF8(id));
	config_save_safe(user, "tmp", nullptr);
}

/* An update keeps the user's theme and docks, so DRO-BS can look like it did
 * not change. Asked once; "No" is remembered and changes nothing. */
void OBSBasic::OfferDrobsLook()
{
	config_t *user = App()->GetUserConfig();
	if (config_get_bool(user, "DROBS", "LookOffered") || !isVisible() || isMinimized()) {
		return;
	}
	config_set_bool(user, "DROBS", "LookOffered", true);
	config_save_safe(user, "tmp", nullptr);

	const OBSTheme *theme = App()->GetTheme();
	const bool oldTheme = !theme || !theme->id.startsWith(kDrobsThemePrefix);
	/* The scene deck replaces the Scenes dock in the DRO-BS layout. */
	const bool oldDocks = ui->scenesDock->isVisible();
	if (!oldTheme && !oldDocks) {
		return;
	}
	if (OBSMessageBox::question(this, QTStr("DROBS.NewLook.Title"), QTStr("DROBS.NewLook.Text")) !=
	    QMessageBox::Yes) {
		return;
	}
	if (oldTheme) {
		ApplyDrobsTheme(kDrobsThemeId);
	}
	on_resetDocks_triggered(true);
}

/* The color wheel for the primary (selection, pressed controls), then for
 * the accent (hover, focus, links); Cancel on either keeps the old colors. */
void OBSBasic::EditDrobsCustomColors()
{
	const QColor primary = QColorDialog::getColor(ConfigColor("CustomPrimary", QColor(0x2B, 0xD4, 0xA4)), this,
						      QTStr("DROBS.Customize.PickPrimary"));
	if (!primary.isValid()) {
		return;
	}
	const QColor accent = QColorDialog::getColor(ConfigColor("CustomAccent", QColor(0x7A, 0xA2, 0xFF)), this,
						     QTStr("DROBS.Customize.PickAccent"));
	if (!accent.isValid()) {
		return;
	}
	config_t *user = App()->GetUserConfig();
	config_set_string(user, "DROBS", "CustomPrimary", QT_TO_UTF8(primary.name(QColor::HexRgb)));
	config_set_string(user, "DROBS", "CustomAccent", QT_TO_UTF8(accent.name(QColor::HexRgb)));
	ApplyDrobsTheme(QString::fromUtf8(kCustomThemeId));
}
