#pragma once

/* DROBS first-run setup. On the first launch on a PC with no imported OBS
 * settings (utility/FirstRunWizard.hpp decides when), DROBS shows what it
 * detected and what it suggests, instead of dropping a new user straight into
 * the long Auto-Configuration Wizard:
 *
 *   - "Use recommended settings": applies HardwareProfile.hpp's
 *     RecommendSettings (resolution, FPS, encoder, bitrate, low-spec mode),
 *     the same as Tools > Optimize for This PC.
 *   - "Run full setup wizard": the Auto-Configuration Wizard, as before.
 *   - "Not now": changes nothing; both stay in the Tools menu.
 *
 * Detection and the decisions live in HardwareProfile.hpp; this is only the
 * page, so the two can change independently. */

#include <utility/FirstRunSummary.hpp>
#include <utility/HardwareProfile.hpp>

#include <OBSApp.hpp>

#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

enum class DrobsFirstRunChoice { Recommended, FullWizard, NotNow };

inline DrobsFirstRunChoice RunDrobsFirstRun(QWidget *parent)
{
	HardwareProfile hardware = DetectHardwareProfile();
	RecommendedSettings recommended = RecommendSettings(hardware);
	std::vector<std::string> summary = FirstRunSummary(recommended.encoder, recommended.x264Preset,
							   recommended.baseCX, recommended.baseCY, recommended.outputCX,
							   recommended.outputCY, recommended.fps,
							   recommended.videoBitrate, recommended.lowSpec);

	QString pc = DescribeHardware(hardware);
	blog(LOG_INFO, "DROBS first run: %s", pc.toUtf8().constData());
	for (const std::string &line : summary) {
		blog(LOG_INFO, "DROBS first run: recommended %s", line.c_str());
	}

	QDialog dialog(parent);
	dialog.setWindowTitle(QTStr("DROBS.FirstRun.Title"));
	dialog.setWindowFlags(dialog.windowFlags() & ~Qt::WindowContextHelpButtonHint);

	auto layout = new QVBoxLayout(&dialog);
	auto heading = new QLabel(QTStr("DROBS.FirstRun.Heading"));
	QFont headingFont = heading->font();
	headingFont.setPointSizeF(headingFont.pointSizeF() * 1.4);
	headingFont.setBold(true);
	heading->setFont(headingFont);
	layout->addWidget(heading);

	auto intro = new QLabel(QTStr("DROBS.FirstRun.Intro"));
	intro->setWordWrap(true);
	layout->addWidget(intro);

	auto pcLabel =
		new QLabel(QStringLiteral("<b>%1</b><br>%2").arg(QTStr("DROBS.FirstRun.YourPC"), pc.toHtmlEscaped()));
	pcLabel->setWordWrap(true);
	pcLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
	layout->addWidget(pcLabel);

	QString lines;
	for (const std::string &line : summary) {
		lines += QStringLiteral("<br>&bull; ") + QString::fromStdString(line).toHtmlEscaped();
	}
	auto suggestLabel = new QLabel(QStringLiteral("<b>%1</b>%2").arg(QTStr("DROBS.FirstRun.Suggested"), lines));
	suggestLabel->setWordWrap(true);
	layout->addWidget(suggestLabel);

	auto later = new QLabel(QTStr("DROBS.FirstRun.Later"));
	later->setWordWrap(true);
	layout->addWidget(later);

	auto buttons = new QDialogButtonBox(&dialog);
	QPushButton *use = buttons->addButton(QTStr("DROBS.FirstRun.UseRecommended"), QDialogButtonBox::AcceptRole);
	QPushButton *wizard = buttons->addButton(QTStr("DROBS.FirstRun.FullWizard"), QDialogButtonBox::ActionRole);
	QPushButton *notNow = buttons->addButton(QTStr("DROBS.FirstRun.NotNow"), QDialogButtonBox::RejectRole);
	use->setDefault(true);
	layout->addWidget(buttons);

	DrobsFirstRunChoice choice = DrobsFirstRunChoice::NotNow;
	QObject::connect(use, &QPushButton::clicked, &dialog, [&]() {
		choice = DrobsFirstRunChoice::Recommended;
		dialog.accept();
	});
	QObject::connect(wizard, &QPushButton::clicked, &dialog, [&]() {
		choice = DrobsFirstRunChoice::FullWizard;
		dialog.accept();
	});
	QObject::connect(notNow, &QPushButton::clicked, &dialog, &QDialog::reject);

	dialog.setMinimumWidth(460);
	dialog.exec();

	if (choice == DrobsFirstRunChoice::Recommended) {
		if (ApplyRecommendedSettings(recommended)) {
			blog(LOG_INFO, "DROBS first run: applied the recommended settings");
		} else {
			blog(LOG_WARNING, "DROBS first run: an output is active; settings left unchanged");
		}
	} else {
		blog(LOG_INFO, "DROBS first run: %s",
		     choice == DrobsFirstRunChoice::FullWizard ? "full wizard" : "not now");
	}
	return choice;
}
