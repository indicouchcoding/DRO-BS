#include "frontend/build/frontend-widgets.pch.hpp"

/* DRO-BS menu bar (the "Scene Deck" design): the emblem and wordmark left of
 * File, and a health readout right of Help. The menus stay OBS's. */

namespace {

constexpr int kEmblemSize = 22;
constexpr int kWordmarkHeight = 14;
/* The readout is a glance, not a meter: every two seconds is plenty and
 * keeps it off the CPU it reports on. */
constexpr int kHealthIntervalMs = 2000;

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

/* The live stream's dropped frames, and their share of its frames. */
struct Dropped {
	int frames = 0;
	double percent = 0.0;
};

Dropped StreamDropped(const BasicOutputHandler *handler)
{
	Dropped dropped;
	if (!handler || !handler->StreamingActive()) {
		return dropped;
	}
	OBSOutputAutoRelease stream = handler->StreamingOutput();
	if (!stream) {
		return dropped;
	}
	dropped.frames = obs_output_get_frames_dropped(stream);
	const int total = obs_output_get_total_frames(stream);
	dropped.percent = total > 0 ? 100.0 * dropped.frames / total : 0.0;
	return dropped;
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

	healthLabel = new QLabel(bar);
	healthLabel->setObjectName("drobsHealth");
	healthLabel->setTextFormat(Qt::RichText);
	healthLabel->setContentsMargins(10, 0, 12, 0);
	bar->setCornerWidget(healthLabel, Qt::TopRightCorner);

	/* The design calls the Sources dock "Layers". */
	ui->sourcesDock->setWindowTitle(QTStr("DROBS.Layers"));

	QTimer *timer = new QTimer(this);
	connect(timer, &QTimer::timeout, this, &OBSBasic::UpdateDrobsHealth);
	timer->start(kHealthIntervalMs);
	UpdateDrobsHealth();
}

/* "● Healthy · CPU 18% · GPU 31% · 0 dropped · 60 fps". Dropped frames are
 * the live stream's; the dot turns yellow when frames drop, the canvas runs
 * below its frame rate, or the CPU is nearly full. */
void OBSBasic::UpdateDrobsHealth()
{
	if (!healthLabel || !isVisible() || isMinimized()) {
		return;
	}

	const double cpu = GetCPUUsage();
	const double fps = obs_get_active_fps();
	obs_video_info ovi = {};
	const double target = obs_get_video_info(&ovi) && ovi.fps_den ? double(ovi.fps_num) / ovi.fps_den : fps;

	const Dropped dropped = StreamDropped(outputHandler.get());

	const bool strained = dropped.percent >= 0.5 || (target > 0 && fps < target * 0.95) || cpu >= 90.0;
	const QString dot = strained ? "#E6C84A" : "#3DD68C";
	const QString state = QTStr(strained ? "DROBS.Health.Strained" : "DROBS.Health.Healthy");

	QStringList parts;
	parts << QString("%1 %2").arg(QTStr("DROBS.Health.Cpu"), QString::number(cpu, 'f', 0) + "%");
	if (GpuStatus::Available()) {
		const QString gpu = GpuStatus::Query().label;
		if (!gpu.isEmpty()) {
			parts << gpu.toHtmlEscaped();
		}
	}
	parts << QTStr("DROBS.Health.Dropped").arg(dropped.frames);
	parts << QString("%1 fps").arg(QString::number(fps, 'f', 0));

	healthLabel->setText(QString("<span style=\"color:%1\">&#9679;</span> %2 &middot; %3")
				     .arg(dot, state.toHtmlEscaped(), parts.join(" &middot; ")));
}
