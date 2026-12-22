#include "frontend/build/frontend-multistream.pch.hpp"

/* DROBS multi-streaming dock: see MultistreamDock.hpp. */

namespace {

constexpr const char *kFileName = "drobs-multistream.json";
constexpr int kRetryCount = 20;
constexpr int kRetrySeconds = 10;

/* The platform's logo (the "Scene Deck" design); none for the others. */
QIcon PlatformIcon(int platform)
{
	switch (platform) {
	case OBS_MULTISTREAM_TWITCH:
		return QIcon(":/res/images/drobs-dest-twitch.png");
	case OBS_MULTISTREAM_YOUTUBE:
		return QIcon(":/res/images/drobs-dest-youtube.png");
	case OBS_MULTISTREAM_KICK:
		return QIcon(":/res/images/drobs-dest-kick.png");
	default:
		return QIcon();
	}
}

/* Where each platform shows the stream key. */
const char *KeyLink(int platform)
{
	switch (platform) {
	case OBS_MULTISTREAM_TWITCH:
		return "https://dashboard.twitch.tv/settings/stream";
	case OBS_MULTISTREAM_YOUTUBE:
		return "https://studio.youtube.com/";
	case OBS_MULTISTREAM_KICK:
		return "https://kick.com/dashboard/settings/stream";
	case OBS_MULTISTREAM_FACEBOOK:
		return "https://www.facebook.com/live/producer";
	default:
		return nullptr;
	}
}

QString ProblemText(int problem)
{
	switch (problem) {
	case OBS_MULTISTREAM_PROBLEM_EMPTY_SERVER:
		return QTStr("DROBS.Multistream.Problem.EmptyServer");
	case OBS_MULTISTREAM_PROBLEM_BAD_SCHEME:
		return QTStr("DROBS.Multistream.Problem.BadScheme");
	case OBS_MULTISTREAM_PROBLEM_NO_HOST:
		return QTStr("DROBS.Multistream.Problem.NoHost");
	case OBS_MULTISTREAM_PROBLEM_SERVER_HAS_SPACE:
		return QTStr("DROBS.Multistream.Problem.ServerHasSpace");
	case OBS_MULTISTREAM_PROBLEM_EMPTY_KEY:
		return QTStr("DROBS.Multistream.Problem.EmptyKey");
	case OBS_MULTISTREAM_PROBLEM_KEY_HAS_SPACE:
		return QTStr("DROBS.Multistream.Problem.KeyHasSpace");
	default:
		return QString();
	}
}

/* The line under the key: where to find it, and Kick's own Stream URL. */
QString KeyHint(int platform)
{
	QString text;
	if (const char *link = KeyLink(platform)) {
		text = QTStr("DROBS.Multistream.KeyHint")
			       .arg(QString("<a href=\"%1\">%2</a>")
					    .arg(QString::fromUtf8(link),
						 QString::fromUtf8(obs_multistream_platform_name(platform))));
	}
	if (platform == OBS_MULTISTREAM_KICK) {
		text += " " + QTStr("DROBS.Multistream.KickHint");
	}
	return text;
}

QString DisplayName(const MultistreamDock::Destination &d)
{
	return d.name.isEmpty() ? QString::fromUtf8(obs_multistream_platform_name(d.platform)) : d.name;
}

std::string ProfileFile(OBSBasic *main)
{
	return (main->GetCurrentProfile().path / kFileName).u8string();
}

/* The main stream's server and key, for the duplicate check. */
void MainDestination(OBSBasic *main, std::string &server, std::string &key)
{
	obs_service_t *service = main->GetService();
	if (!service) {
		return;
	}
	OBSDataAutoRelease settings = obs_service_get_settings(service);
	server = obs_data_get_string(settings, "server");
	key = obs_data_get_string(settings, "key");
}

/* The main stream's video and audio bitrate: from its encoders while
 * live, else from the profile's output settings. */
void MainBitrate(OBSBasic *main, uint32_t &video, uint32_t &audio)
{
	video = 0;
	audio = 0;

	OBSOutputAutoRelease output = obs_frontend_get_streaming_output();
	if (output && obs_output_active(output)) {
		obs_encoder_t *venc = obs_output_get_video_encoder(output);
		obs_encoder_t *aenc = obs_output_get_audio_encoder(output, 0);
		if (venc) {
			OBSDataAutoRelease s = obs_encoder_get_settings(venc);
			video = static_cast<uint32_t>(obs_data_get_int(s, "bitrate"));
		}
		if (aenc) {
			OBSDataAutoRelease s = obs_encoder_get_settings(aenc);
			audio = static_cast<uint32_t>(obs_data_get_int(s, "bitrate"));
		}
		if (video) {
			return;
		}
	}

	config_t *config = main->Config();
	const char *mode = config_get_string(config, "Output", "Mode");
	if (mode && astrcmpi(mode, "Advanced") == 0) {
		std::string path = (main->GetCurrentProfile().path / "streamEncoder.json").u8string();
		OBSDataAutoRelease s = obs_data_create_from_json_file_safe(path.c_str(), "bak");
		video = static_cast<uint32_t>(obs_data_get_int(s, "bitrate"));
		int64_t track = config_get_int(config, "AdvOut", "TrackIndex");
		std::string name = "Track" + std::to_string(track < 1 ? 1 : track) + "Bitrate";
		audio = static_cast<uint32_t>(config_get_uint(config, "AdvOut", name.c_str()));
	} else {
		video = static_cast<uint32_t>(config_get_uint(config, "SimpleOutput", "VBitrate"));
		audio = static_cast<uint32_t>(config_get_uint(config, "SimpleOutput", "ABitrate"));
	}
}

QString MbpsText(uint32_t kbps)
{
	return QString::number(kbps / 1000.0, 'f', 1);
}

} // namespace

void MultistreamDock::Create(OBSBasic *main)
{
	auto *dock = new MultistreamDock(main);
	main->AddDockWidget(dock, Qt::RightDockWidgetArea);
	/* The saved dock layout shows it again if the user had it open. */
	dock->setVisible(false);
}

MultistreamDock::MultistreamDock(OBSBasic *main_) : QDockWidget(main_), main(main_)
{
	setObjectName("drobsMultistreamDock");
	setWindowTitle(QTStr("DROBS.Multistream"));

	auto *content = new QWidget(this);
	auto *layout = new QVBoxLayout(content);
	layout->setContentsMargins(4, 4, 4, 4);

	list = new QTreeWidget(content);
	list->setColumnCount(2);
	list->setHeaderLabels({QTStr("DROBS.Multistream.Destination"), QTStr("DROBS.Multistream.Status")});
	list->setRootIsDecorated(false);
	list->setIconSize(QSize(16, 16));
	list->setUniformRowHeights(true);
	list->setSelectionMode(QAbstractItemView::SingleSelection);
	list->header()->setStretchLastSection(true);
	list->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
	layout->addWidget(list, 1);

	auto *buttons = new QHBoxLayout();
	auto *addButton = new QPushButton(QTStr("Add"), content);
	editButton = new QPushButton(QTStr("DROBS.Multistream.EditButton"), content);
	removeButton = new QPushButton(QTStr("Remove"), content);
	buttons->addWidget(addButton);
	buttons->addWidget(editButton);
	buttons->addWidget(removeButton);
	buttons->addStretch(1);
	layout->addLayout(buttons);

	footer = new QLabel(content);
	footer->setWordWrap(true);
	footer->setTextFormat(Qt::PlainText);
	layout->addWidget(footer);

	setWidget(content);

	statsTimer = new QTimer(this);
	statsTimer->setInterval(1000);
	connect(statsTimer, &QTimer::timeout, this, &MultistreamDock::UpdateStats);

	connect(addButton, &QPushButton::clicked, this, &MultistreamDock::AddDestination);
	connect(editButton, &QPushButton::clicked, this, [this]() { EditDestination(Selected()); });
	connect(removeButton, &QPushButton::clicked, this, &MultistreamDock::RemoveDestination);
	connect(list, &QTreeWidget::itemDoubleClicked, this,
		[this](QTreeWidgetItem *, int) { EditDestination(Selected()); });
	connect(list, &QTreeWidget::itemSelectionChanged, this, [this]() {
		const bool selected = Selected() != nullptr;
		editButton->setEnabled(selected);
		removeButton->setEnabled(selected);
	});
	connect(list, &QTreeWidget::itemChanged, this, &MultistreamDock::OnItemChanged);

	obs_frontend_add_event_callback(FrontendEvent, this);

	Load();

	OBSOutputAutoRelease output = obs_frontend_get_streaming_output();
	mainLive = output && obs_output_active(output) && !main->TestStreamRunning();
	if (mainLive) {
		StartAll();
	}
}

void MultistreamDock::OnItemChanged(QTreeWidgetItem *item, int column)
{
	if (filling || column != 0) {
		return;
	}
	Destination *d = Find(item->data(0, Qt::UserRole).toULongLong());
	if (!d) {
		return;
	}
	const bool enabled = item->checkState(0) == Qt::Checked;
	if (enabled == d->enabled) {
		return;
	}
	d->enabled = enabled;
	Save();
	if (!mainLive) {
		d->state = enabled ? Destination::State::Waiting : Destination::State::Off;
	} else if (enabled) {
		Start(*d);
	} else {
		Stop(*d, false);
	}
	UpdateRow(*d);
	UpdateFooter();
}

MultistreamDock::~MultistreamDock()
{
	obs_frontend_remove_event_callback(FrontendEvent, this);
	StopAll(true);
}

void MultistreamDock::FrontendEvent(enum obs_frontend_event event, void *param)
{
	auto *dock = static_cast<MultistreamDock *>(param);

	switch (event) {
	case OBS_FRONTEND_EVENT_STREAMING_STARTED:
		/* A test is only for Twitch's bandwidth test: going live on the
		 * other platforms would be a real stream. */
		if (dock->main->TestStreamRunning()) {
			blog(LOG_INFO, "[Multistream] Test stream: the destinations stay off");
			break;
		}
		dock->mainLive = true;
		dock->StartAll();
		break;
	case OBS_FRONTEND_EVENT_STREAMING_STOPPING:
	case OBS_FRONTEND_EVENT_STREAMING_STOPPED:
		dock->mainLive = false;
		dock->StopAll(false);
		break;
	case OBS_FRONTEND_EVENT_PROFILE_CHANGED:
		dock->StopAll(true);
		dock->Load();
		break;
	case OBS_FRONTEND_EVENT_EXIT:
	case OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN:
		dock->mainLive = false;
		dock->StopAll(true);
		break;
	default:
		break;
	}
}

/* Output signals come from libobs' threads: hand each to the UI thread by
 * the destination's id. Stop() disconnects them before a destination goes
 * away, so `param` is alive here. */
void MultistreamDock::OutputStarted(void *param, calldata_t *)
{
	auto *d = static_cast<Destination *>(param);
	QPointer<MultistreamDock> dock = d->dock;
	const uint64_t id = d->id;
	QMetaObject::invokeMethod(
		dock,
		[dock, id]() {
			if (dock) {
				dock->OnStarted(id);
			}
		},
		Qt::QueuedConnection);
}

void MultistreamDock::OutputStopped(void *param, calldata_t *cd)
{
	auto *d = static_cast<Destination *>(param);
	QPointer<MultistreamDock> dock = d->dock;
	const uint64_t id = d->id;
	const int code = static_cast<int>(calldata_int(cd, "code"));
	auto *output = static_cast<obs_output_t *>(calldata_ptr(cd, "output"));
	const char *error = output ? obs_output_get_last_error(output) : nullptr;
	const QString text = error ? QString::fromUtf8(error) : QString();
	QMetaObject::invokeMethod(
		dock,
		[dock, id, code, text]() {
			if (dock) {
				dock->OnStopped(id, code, text);
			}
		},
		Qt::QueuedConnection);
}

void MultistreamDock::OutputReconnecting(void *param, calldata_t *cd)
{
	auto *d = static_cast<Destination *>(param);
	QPointer<MultistreamDock> dock = d->dock;
	const uint64_t id = d->id;
	const int seconds = static_cast<int>(calldata_int(cd, "timeout_sec"));
	QMetaObject::invokeMethod(
		dock,
		[dock, id, seconds]() {
			if (dock) {
				dock->OnReconnecting(id, seconds);
			}
		},
		Qt::QueuedConnection);
}

void MultistreamDock::OutputReconnected(void *param, calldata_t *)
{
	auto *d = static_cast<Destination *>(param);
	QPointer<MultistreamDock> dock = d->dock;
	const uint64_t id = d->id;
	QMetaObject::invokeMethod(
		dock,
		[dock, id]() {
			if (dock) {
				dock->OnReconnected(id);
			}
		},
		Qt::QueuedConnection);
}

MultistreamDock::Destination *MultistreamDock::Find(uint64_t id)
{
	for (auto &d : destinations) {
		if (d->id == id) {
			return d.get();
		}
	}
	return nullptr;
}

MultistreamDock::Destination *MultistreamDock::Selected()
{
	const QList<QTreeWidgetItem *> items = list->selectedItems();
	if (items.isEmpty()) {
		return nullptr;
	}
	return Find(items.first()->data(0, Qt::UserRole).toULongLong());
}

void MultistreamDock::Load()
{
	destinations.clear();

	const std::string path = ProfileFile(main);
	OBSDataAutoRelease root = obs_data_create_from_json_file_safe(path.c_str(), "bak");
	OBSDataArrayAutoRelease array = obs_data_get_array(root, "destinations");
	const size_t count = obs_data_array_count(array);
	for (size_t i = 0; i < count; i++) {
		OBSDataAutoRelease item = obs_data_array_item(array, i);
		auto d = std::make_unique<Destination>();
		d->id = nextId++;
		d->dock = this;
		d->name = QString::fromUtf8(obs_data_get_string(item, "name"));
		d->server = QString::fromUtf8(obs_data_get_string(item, "server"));
		d->key = QString::fromUtf8(obs_data_get_string(item, "key"));
		d->platform = static_cast<int>(obs_data_get_int(item, "platform"));
		d->enabled = obs_data_get_bool(item, "enabled");
		d->state = d->enabled ? Destination::State::Waiting : Destination::State::Off;
		destinations.push_back(std::move(d));
	}

	Fill();
}

void MultistreamDock::Save()
{
	OBSDataAutoRelease root = obs_data_create();
	OBSDataArrayAutoRelease array = obs_data_array_create();
	for (const auto &d : destinations) {
		OBSDataAutoRelease item = obs_data_create();
		obs_data_set_string(item, "name", d->name.toUtf8().constData());
		obs_data_set_string(item, "server", d->server.toUtf8().constData());
		obs_data_set_string(item, "key", d->key.toUtf8().constData());
		obs_data_set_int(item, "platform", d->platform);
		obs_data_set_bool(item, "enabled", d->enabled);
		obs_data_array_push_back(array, item);
	}
	obs_data_set_array(root, "destinations", array);

	const std::string path = ProfileFile(main);
	if (!obs_data_save_json_safe(root, path.c_str(), "tmp", "bak")) {
		blog(LOG_WARNING, "[Multistream] Could not save %s", path.c_str());
	}
}

void MultistreamDock::Fill()
{
	filling = true;
	list->clear();
	for (auto &d : destinations) {
		auto *item = new QTreeWidgetItem(list);
		item->setData(0, Qt::UserRole, QVariant::fromValue<qulonglong>(d->id));
		item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
		UpdateRow(*d);
	}
	filling = false;

	editButton->setEnabled(false);
	removeButton->setEnabled(false);
	UpdateFooter();
}

void MultistreamDock::UpdateRow(Destination &d)
{
	QTreeWidgetItem *item = nullptr;
	for (int i = 0; i < list->topLevelItemCount(); i++) {
		QTreeWidgetItem *it = list->topLevelItem(i);
		if (it->data(0, Qt::UserRole).toULongLong() == d.id) {
			item = it;
			break;
		}
	}
	if (!item) {
		return;
	}

	const bool wasFilling = filling;
	filling = true;

	QString platform = QString::fromUtf8(obs_multistream_platform_name(d.platform));
	item->setText(0, d.name.isEmpty() ? platform : d.name);
	item->setToolTip(0, platform + " · " + d.server);
	item->setIcon(0, PlatformIcon(d.platform));
	item->setCheckState(0, d.enabled ? Qt::Checked : Qt::Unchecked);

	QString status;
	QColor color;
	switch (d.state) {
	case Destination::State::Off:
		status = QTStr("DROBS.Multistream.State.Off");
		break;
	case Destination::State::Waiting:
		status = QTStr("DROBS.Multistream.State.Waiting");
		break;
	case Destination::State::Connecting:
		status = QTStr("DROBS.Multistream.State.Connecting");
		color = QColor(230, 170, 40);
		break;
	case Destination::State::Live:
		status = QTStr("DROBS.Multistream.State.Live");
		if (d.kbps > 0) {
			status += " · " + MbpsText(static_cast<uint32_t>(d.kbps)) + " Mbps";
		}
		color = QColor(60, 180, 90);
		break;
	case Destination::State::Reconnecting:
		status = QTStr("DROBS.Multistream.State.Reconnecting");
		color = QColor(230, 170, 40);
		break;
	case Destination::State::Failed:
		status = QTStr("DROBS.Multistream.State.Failed");
		color = QColor(220, 60, 60);
		break;
	}
	item->setText(1, status);
	item->setToolTip(1, d.detail);
	item->setForeground(1, color.isValid() ? QBrush(color) : QBrush());

	filling = wasFilling;
}

void MultistreamDock::UpdateFooter()
{
	uint32_t enabled = 0;
	for (const auto &d : destinations) {
		if (d->enabled) {
			enabled++;
		}
	}

	if (destinations.empty()) {
		footer->setText(QTStr("DROBS.Multistream.Empty"));
		return;
	}

	uint32_t video = 0;
	uint32_t audio = 0;
	MainBitrate(main, video, audio);

	QString text = QTStr("DROBS.Multistream.NoExtraLoad");
	if (video > 0) {
		/* The main stream plus every enabled destination. */
		const uint32_t upload = obs_multistream_upload_kbps(video, audio, enabled + 1);
		text += "\n" + QTStr("DROBS.Multistream.Upload").arg(MbpsText(upload), QString::number(enabled + 1));
	}
	footer->setText(text);
}

void MultistreamDock::UpdateStats()
{
	bool any = false;
	for (auto &d : destinations) {
		if (!d->output || d->state != Destination::State::Live) {
			continue;
		}
		any = true;
		const uint64_t bytes = obs_output_get_total_bytes(d->output);
		d->kbps = d->lastBytes && bytes >= d->lastBytes ? static_cast<int>((bytes - d->lastBytes) * 8 / 1000)
								: 0;
		d->lastBytes = bytes;
		const int dropped = obs_output_get_frames_dropped(d->output);
		const int total = obs_output_get_total_frames(d->output);
		d->detail = QTStr("DROBS.Multistream.Dropped").arg(QString::number(dropped), QString::number(total));
		UpdateRow(*d);
	}
	if (!any) {
		statsTimer->stop();
	}
}

void MultistreamDock::AddDestination()
{
	auto d = std::make_unique<Destination>();
	d->platform = OBS_MULTISTREAM_TWITCH;
	d->server = QString::fromUtf8(obs_multistream_platform_server(d->platform));
	if (!ShowEditor(*d, true)) {
		return;
	}
	d->id = nextId++;
	d->dock = this;
	d->enabled = true;
	d->state = Destination::State::Waiting;
	Destination &added = *d;
	destinations.push_back(std::move(d));
	Save();
	Fill();
	if (mainLive) {
		Start(added);
	}
}

void MultistreamDock::EditDestination(Destination *d)
{
	if (!d) {
		return;
	}
	Destination copy;
	copy.id = d->id;
	copy.name = d->name;
	copy.platform = d->platform;
	copy.server = d->server;
	copy.key = d->key;
	if (!ShowEditor(copy, false)) {
		return;
	}

	const bool changed = copy.server != d->server || copy.key != d->key;
	d->name = copy.name;
	d->platform = copy.platform;
	d->server = copy.server;
	d->key = copy.key;
	Save();
	UpdateRow(*d);

	/* A new server or key takes effect by reconnecting. */
	if (changed && d->output) {
		Stop(*d, true);
		if (mainLive && d->enabled) {
			Start(*d);
		}
	}
}

void MultistreamDock::RemoveDestination()
{
	Destination *d = Selected();
	if (!d) {
		return;
	}
	const QString name = DisplayName(*d);
	if (QMessageBox::question(this, QTStr("DROBS.Multistream.Remove.Title"),
				  QTStr("DROBS.Multistream.Remove.Text").arg(name)) != QMessageBox::Yes) {
		return;
	}

	Stop(*d, true);
	const uint64_t id = d->id;
	destinations.erase(std::remove_if(destinations.begin(), destinations.end(),
					  [id](const std::unique_ptr<Destination> &x) { return x->id == id; }),
			   destinations.end());
	Save();
	Fill();
}

QString MultistreamDock::CheckEditor(const QString &server, const QString &key, uint64_t id) const
{
	const QByteArray s = server.trimmed().toUtf8();
	const QByteArray k = key.trimmed().toUtf8();

	QString problem = ProblemText(obs_multistream_check(s.constData(), k.constData()));
	if (!problem.isEmpty()) {
		return problem;
	}

	std::string mainServer;
	std::string mainKey;
	MainDestination(main, mainServer, mainKey);
	if (obs_multistream_same(s.constData(), k.constData(), mainServer.c_str(), mainKey.c_str())) {
		return QTStr("DROBS.Multistream.Problem.SameAsMain");
	}

	for (const auto &other : destinations) {
		if (other->id != id &&
		    obs_multistream_same(s.constData(), k.constData(), other->server.toUtf8().constData(),
					 other->key.toUtf8().constData())) {
			return QTStr("DROBS.Multistream.Problem.Duplicate").arg(DisplayName(*other));
		}
	}
	return QString();
}

bool MultistreamDock::ShowEditor(Destination &d, bool adding)
{
	QDialog dialog(this);
	dialog.setWindowTitle(adding ? QTStr("DROBS.Multistream.Add") : QTStr("DROBS.Multistream.Edit"));
	dialog.setMinimumWidth(460);

	auto *form = new QFormLayout();
	auto *platform = new QComboBox(&dialog);
	for (int i = 0; i < OBS_MULTISTREAM_PLATFORM_COUNT; i++) {
		/* Custom last: the named platforms are what most people want. */
		const int p = (i + 1) % OBS_MULTISTREAM_PLATFORM_COUNT;
		platform->addItem(PlatformIcon(p), QString::fromUtf8(obs_multistream_platform_name(p)), p);
	}
	platform->setCurrentIndex(platform->findData(d.platform));

	auto *name = new QLineEdit(d.name, &dialog);
	name->setPlaceholderText(QTStr("DROBS.Multistream.NamePlaceholder"));
	auto *server = new QLineEdit(d.server, &dialog);
	server->setPlaceholderText("rtmp://");
	auto *key = new QLineEdit(d.key, &dialog);
	key->setEchoMode(QLineEdit::Password);
	auto *show = new QCheckBox(QTStr("Show"), &dialog);
	auto *keyRow = new QHBoxLayout();
	keyRow->addWidget(key, 1);
	keyRow->addWidget(show);

	auto *hint = new QLabel(&dialog);
	hint->setWordWrap(true);
	hint->setOpenExternalLinks(true);
	hint->setTextFormat(Qt::RichText);

	auto *error = new QLabel(&dialog);
	error->setWordWrap(true);
	error->setStyleSheet("color: rgb(220, 60, 60);");
	error->setVisible(false);

	form->addRow(QTStr("DROBS.Multistream.Platform"), platform);
	form->addRow(QTStr("Name"), name);
	form->addRow(QTStr("Basic.AutoConfig.StreamPage.Server"), server);
	form->addRow(QTStr("Basic.AutoConfig.StreamPage.StreamKey"), keyRow);
	form->addRow(hint);
	form->addRow(error);

	auto *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	auto *layout = new QVBoxLayout(&dialog);
	layout->addLayout(form);
	layout->addWidget(box);

	auto updateHint = [platform, hint]() {
		const QString text = KeyHint(platform->currentData().toInt());
		hint->setText(text);
		hint->setVisible(!text.isEmpty());
	};

	connect(platform, &QComboBox::currentIndexChanged, &dialog, [&](int) {
		const int p = platform->currentData().toInt();
		/* Fill the server unless the user typed their own. */
		const int was = obs_multistream_detect_platform(server->text().toUtf8().constData());
		if (server->text().trimmed().isEmpty() || was != OBS_MULTISTREAM_CUSTOM) {
			server->setText(QString::fromUtf8(obs_multistream_platform_server(p)));
		}
		updateHint();
	});
	connect(show, &QCheckBox::toggled, &dialog,
		[key](bool on) { key->setEchoMode(on ? QLineEdit::Normal : QLineEdit::Password); });
	connect(box, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	connect(box, &QDialogButtonBox::accepted, &dialog, [&]() {
		const QString problem = CheckEditor(server->text(), key->text(), d.id);
		if (!problem.isEmpty()) {
			error->setText(problem);
			error->setVisible(true);
			return;
		}
		dialog.accept();
	});

	updateHint();

	if (dialog.exec() != QDialog::Accepted) {
		return false;
	}

	d.platform = platform->currentData().toInt();
	d.name = name->text().trimmed();
	d.server = server->text().trimmed();
	d.key = key->text().trimmed();
	return true;
}

void MultistreamDock::StartAll()
{
	for (auto &d : destinations) {
		if (d->enabled) {
			Start(*d);
		}
	}
	UpdateFooter();
}

void MultistreamDock::StopAll(bool force)
{
	for (auto &d : destinations) {
		Stop(*d, force);
		d->state = d->enabled ? Destination::State::Waiting : Destination::State::Off;
		d->detail.clear();
		UpdateRow(*d);
	}
	statsTimer->stop();
	UpdateFooter();
}

void MultistreamDock::Start(Destination &d)
{
	if (d.output) {
		return;
	}

	auto fail = [&](const QString &why) {
		d.state = Destination::State::Failed;
		d.detail = why;
		blog(LOG_WARNING, "[Multistream] '%s' did not start: %s", d.name.toUtf8().constData(),
		     why.toUtf8().constData());
		UpdateRow(d);
	};

	const QByteArray server = d.server.toUtf8();
	const QByteArray key = d.key.toUtf8();
	if (const int problem = obs_multistream_check(server.constData(), key.constData())) {
		fail(ProblemText(problem));
		return;
	}

	OBSOutputAutoRelease mainOutput = obs_frontend_get_streaming_output();
	obs_encoder_t *venc = mainOutput ? obs_output_get_video_encoder(mainOutput) : nullptr;
	obs_encoder_t *aenc = mainOutput ? obs_output_get_audio_encoder(mainOutput, 0) : nullptr;
	if (!venc || !aenc) {
		fail(QTStr("DROBS.Multistream.Problem.NoEncoder"));
		return;
	}

	/* Only YouTube takes HEVC and AV1 over RTMP; the rest need H.264. */
	const char *codec = obs_encoder_get_codec(venc);
	if (codec && strcmp(codec, "h264") != 0 && d.platform != OBS_MULTISTREAM_YOUTUBE) {
		fail(QTStr("DROBS.Multistream.Problem.Codec").arg(QString::fromUtf8(codec).toUpper()));
		return;
	}

	OBSDataAutoRelease settings = obs_data_create();
	obs_data_set_string(settings, "server", server.constData());
	obs_data_set_string(settings, "key", key.constData());
	obs_data_set_bool(settings, "use_auth", false);
	const std::string label = "drobs-multistream: " + d.name.toStdString();
	d.service = obs_service_create_private("rtmp_custom", label.c_str(), settings);
	d.output = obs_output_create("rtmp_output", label.c_str(), nullptr, nullptr);
	if (!d.service || !d.output) {
		Release(d);
		fail(QTStr("DROBS.Multistream.Problem.NoOutput"));
		return;
	}

	/* The main stream's encoders: no second encode. */
	obs_output_set_video_encoder(d.output, venc);
	obs_output_set_audio_encoder(d.output, aenc, 0);
	obs_output_set_service(d.output, d.service);
	obs_output_set_reconnect_settings(d.output, kRetryCount, kRetrySeconds);

	signal_handler_t *handler = obs_output_get_signal_handler(d.output);
	d.startSignal.Connect(handler, "start", OutputStarted, &d);
	d.stopSignal.Connect(handler, "stop", OutputStopped, &d);
	d.reconnectSignal.Connect(handler, "reconnect", OutputReconnecting, &d);
	d.reconnectSuccessSignal.Connect(handler, "reconnect_success", OutputReconnected, &d);

	d.state = Destination::State::Connecting;
	d.detail.clear();
	d.lastBytes = 0;
	d.kbps = 0;
	UpdateRow(d);

	blog(LOG_INFO, "[Multistream] Starting '%s' (%s)", d.name.toUtf8().constData(),
	     obs_multistream_platform_name(d.platform));

	if (!obs_output_start(d.output)) {
		const char *error = obs_output_get_last_error(d.output);
		const QString why = error && *error ? QString::fromUtf8(error)
						    : QTStr("DROBS.Multistream.Problem.ConnectFailed");
		Release(d);
		fail(why);
	}
}

void MultistreamDock::Stop(Destination &d, bool force)
{
	if (!d.output) {
		return;
	}
	blog(LOG_INFO, "[Multistream] Stopping '%s'", d.name.toUtf8().constData());
	if (force) {
		obs_output_force_stop(d.output);
	} else {
		obs_output_stop(d.output);
	}
	/* Releasing it ends the connection; the platform ends the broadcast. */
	Release(d);
	d.state = d.enabled ? Destination::State::Waiting : Destination::State::Off;
	d.detail.clear();
	d.kbps = 0;
	UpdateRow(d);
}

void MultistreamDock::Release(Destination &d)
{
	/* Disconnect first: no callback runs with `d` after this. */
	d.startSignal.Disconnect();
	d.stopSignal.Disconnect();
	d.reconnectSignal.Disconnect();
	d.reconnectSuccessSignal.Disconnect();
	d.output = nullptr;
	d.service = nullptr;
}

void MultistreamDock::OnStarted(uint64_t id)
{
	Destination *d = Find(id);
	if (!d || !d->output) {
		return;
	}
	d->state = Destination::State::Live;
	d->detail.clear();
	UpdateRow(*d);
	statsTimer->start();
	blog(LOG_INFO, "[Multistream] '%s' is live", d->name.toUtf8().constData());
}

void MultistreamDock::OnStopped(uint64_t id, int code, const QString &error)
{
	Destination *d = Find(id);
	if (!d || !d->output) {
		return;
	}
	Release(*d);
	d->kbps = 0;
	if (code == OBS_OUTPUT_SUCCESS) {
		d->state = d->enabled ? Destination::State::Waiting : Destination::State::Off;
		d->detail.clear();
	} else {
		d->state = Destination::State::Failed;
		d->detail = error.isEmpty() ? QTStr("DROBS.Multistream.Problem.ConnectFailed") : error;
		blog(LOG_WARNING, "[Multistream] '%s' stopped (code %d): %s", d->name.toUtf8().constData(), code,
		     d->detail.toUtf8().constData());
	}
	UpdateRow(*d);
}

void MultistreamDock::OnReconnecting(uint64_t id, int seconds)
{
	Destination *d = Find(id);
	if (!d || !d->output) {
		return;
	}
	d->state = Destination::State::Reconnecting;
	d->detail = QTStr("DROBS.Multistream.RetryIn").arg(seconds);
	d->kbps = 0;
	UpdateRow(*d);
}

void MultistreamDock::OnReconnected(uint64_t id)
{
	OnStarted(id);
}
