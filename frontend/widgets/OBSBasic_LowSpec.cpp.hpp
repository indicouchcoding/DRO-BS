#include "frontend/build/frontend-widgets.pch.hpp"

/* DROBS low-spec mode and Tools > Optimize for This PC. */

namespace {

/* Browser sources that follow the canvas frame rate repaint at most this
 * often in low-spec mode; one with its own custom FPS keeps it. */
constexpr double kLowSpecBrowserFps = 30.0;

/* The Qt UI effects low-spec mode turns off, with what they were before. */
struct LowSpecEffect {
	Qt::UIEffect effect;
	bool before;
};

std::vector<LowSpecEffect> &LowSpecEffects()
{
	static std::vector<LowSpecEffect> effects;
	return effects;
}

/* obs-browser's frame-rate cap (0: none). Without an obs-browser that has
 * the procedure, or without the browser source installed, nothing handles
 * the call. */
void SetBrowserFrameRateCap(bool enable)
{
	calldata_t cd = {};
	calldata_set_float(&cd, "fps", enable ? kLowSpecBrowserFps : 0.0);
	const bool capped = proc_handler_call(obs_get_proc_handler(), "obs_browser_set_frame_rate_cap", &cd);
	calldata_free(&cd);
	if (capped && enable) {
		blog(LOG_INFO, "[DROBS] Browser sources capped at %.0f fps", kLowSpecBrowserFps);
	}
}

} // namespace

bool OBSBasic::LowSpecMode() const
{
	return config_get_bool(App()->GetUserConfig(), "DROBS", "LowSpecMode");
}

void OBSBasic::InitLowSpecMode()
{
	config_set_default_bool(App()->GetUserConfig(), "DROBS", "LowSpecMode", false);

	lowSpecAction = new QAction(QTStr("DROBS.LowSpec"), this);
	lowSpecAction->setCheckable(true);
	lowSpecAction->setToolTip(QTStr("DROBS.LowSpec.Tooltip"));
	lowSpecAction->setChecked(LowSpecMode());
	ui->viewMenu->insertAction(ui->stats, lowSpecAction);
	connect(lowSpecAction, &QAction::toggled, this, &OBSBasic::SetLowSpecMode);

	QAction *optimize = new QAction(QTStr("DROBS.Optimize"), this);
	const QList<QAction *> tools = ui->menuTools->actions();
	const qsizetype at = tools.indexOf(ui->autoConfigure);
	ui->menuTools->insertAction(at >= 0 && at + 1 < tools.size() ? tools[at + 1] : nullptr, optimize);
	connect(optimize, &QAction::triggered, this, &OBSBasic::ShowOptimizeForThisPC);

	if (LowSpecMode()) {
		ApplyLowSpecMode(true);
	}
}

void OBSBasic::ApplyLowSpecMode(bool enable)
{
	if (enable == lowSpecApplied) {
		return;
	}
	lowSpecApplied = enable;
	config_t *user = App()->GetUserConfig();

	/* The preview is the biggest saving: one less render of the canvas
	 * every frame. Turn it back on only if low-spec mode turned it off. */
	if (enable) {
		if (previewEnabled && !IsPreviewProgramMode()) {
			previewEnabled = false;
			EnablePreviewDisplay(false);
			config_set_bool(user, "DROBS", "LowSpecHidPreview", true);
		}
	} else if (config_get_bool(user, "DROBS", "LowSpecHidPreview")) {
		if (!previewEnabled) {
			previewEnabled = true;
			EnablePreviewDisplay(true);
		}
		config_remove_value(user, "DROBS", "LowSpecHidPreview");
	}

	VolumeMeter::SetLowSpec(enable);

	std::vector<LowSpecEffect> &effects = LowSpecEffects();
	if (effects.empty()) {
		for (Qt::UIEffect effect : {Qt::UI_AnimateMenu, Qt::UI_FadeMenu, Qt::UI_AnimateCombo,
					    Qt::UI_AnimateTooltip, Qt::UI_FadeTooltip, Qt::UI_AnimateToolBox}) {
			effects.push_back({effect, QApplication::isEffectEnabled(effect)});
		}
	}
	for (const LowSpecEffect &e : effects) {
		QApplication::setEffectEnabled(e.effect, enable ? false : e.before);
	}
	setAnimated(!enable);

	SetBrowserFrameRateCap(enable);

	blog(LOG_INFO, "[DROBS] Low-spec mode: %s", enable ? "on" : "off");
}

void OBSBasic::SetLowSpecMode(bool enable)
{
	config_set_bool(App()->GetUserConfig(), "DROBS", "LowSpecMode", enable);
	config_save_safe(App()->GetUserConfig(), "tmp", nullptr);
	if (lowSpecAction && lowSpecAction->isChecked() != enable) {
		QSignalBlocker block(lowSpecAction);
		lowSpecAction->setChecked(enable);
	}
	ApplyLowSpecMode(enable);
}

void OBSBasic::ShowOptimizeForThisPC()
{
	const HardwareProfile pc = DetectHardwareProfile();
	const RecommendedSettings settings = RecommendSettings(pc);
	const bool active = Active();

	QString text =
		QTStr("DROBS.Optimize.Text")
			.arg(DescribeHardware(pc).toHtmlEscaped(), DescribeRecommendation(settings).toHtmlEscaped());
	if (active) {
		text += "<p><b>" + QTStr("DROBS.Optimize.Active").toHtmlEscaped() + "</b></p>";
	}

	QMessageBox optimizeBox(this);
	optimizeBox.setWindowTitle(QTStr("DROBS.Optimize.Title"));
	optimizeBox.setTextFormat(Qt::RichText);
	optimizeBox.setText(text);
	QPushButton *apply = optimizeBox.addButton(QTStr("DROBS.Optimize.Apply"), QMessageBox::AcceptRole);
	QPushButton *cancel = optimizeBox.addButton(QMessageBox::Cancel);
	apply->setEnabled(!active);
	optimizeBox.setDefaultButton(active ? cancel : apply);
	optimizeBox.exec();

	if (optimizeBox.clickedButton() == apply && ApplyRecommendedSettings(settings)) {
		ui->statusbar->showMessage(QTStr("DROBS.Optimize.Applied"), 5000);
	}
}
