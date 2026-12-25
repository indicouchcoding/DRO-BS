#include "frontend/build/frontend-chat.pch.hpp"

/* DROBS chat stream info: see StreamInfoBar.hpp. */

namespace {

/* Viewers and uptime change slowly; a minute keeps Helix calls rare. */
constexpr int kStreamInfoRefreshMs = 60 * 1000;
constexpr int kCategorySearchDelayMs = 350;
constexpr int kCategoryIdRole = Qt::UserRole + 1;
/* Twitch's box art is 3:4. */
constexpr QSize kBoxArtSize(45, 60);
constexpr int kCategoryListHeight = 340;

QString TakeChatString(char *s)
{
	QString out = QString::fromUtf8(s ? s : "");
	obs_chat_string_free(s);
	return out;
}

/* "2h 05m", "12m". */
QString Uptime(qint64 seconds)
{
	const qint64 minutes = std::max<qint64>(0, seconds) / 60;
	if (minutes < 60) {
		return QString("%1m").arg(minutes);
	}
	return QString("%1h %2m").arg(minutes / 60).arg(minutes % 60, 2, 10, QChar('0'));
}

QString HelixUrl(const char *path, const QString &broadcasterId)
{
	return QString("https://api.twitch.tv/helix/%1=%2").arg(path, broadcasterId);
}

} // namespace

StreamInfoBar::StreamInfoBar(QWidget *parent, Request request_) : QFrame(parent), request(std::move(request_))
{
	setObjectName("drobsStreamInfo");
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(6, 4, 6, 4);
	layout->setSpacing(2);

	auto *top = new QHBoxLayout();
	liveLabel = new QLabel(this);
	liveLabel->setTextFormat(Qt::RichText);
	editButton = new QToolButton(this);
	editButton->setIcon(QIcon(":/res/images/drobs-edit.svg"));
	editButton->setIconSize(QSize(14, 14));
	editButton->setAutoRaise(true);
	editButton->setToolTip(QTStr("DROBS.StreamInfo.Edit"));
	top->addWidget(liveLabel, 1);
	top->addWidget(editButton);
	layout->addLayout(top);

	titleLabel = new QLabel(this);
	titleLabel->setWordWrap(true);
	titleLabel->setStyleSheet("font-weight: bold;");
	titleLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
	layout->addWidget(titleLabel);
	categoryLabel = new QLabel(this);
	categoryLabel->setStyleSheet("color: #9AA0AA;");
	layout->addWidget(categoryLabel);

	timer = new QTimer(this);
	timer->setInterval(kStreamInfoRefreshMs);
	connect(timer, &QTimer::timeout, this, [this]() { Refresh(); });
	connect(editButton, &QToolButton::clicked, this, [this]() { Edit(); });
	hide();
}

void StreamInfoBar::SetChannel(const QString &id, bool canEdit, const QString &whyNot)
{
	editable = canEdit;
	editButton->setVisible(canEdit || !whyNot.isEmpty());
	editButton->setEnabled(canEdit);
	editButton->setToolTip(canEdit ? QTStr("DROBS.StreamInfo.Edit") : whyNot);
	if (id == broadcasterId) {
		return;
	}
	broadcasterId = id;
	++generation;
	title.clear();
	category.clear();
	categoryId.clear();
	setVisible(!id.isEmpty());
	if (id.isEmpty()) {
		timer->stop();
		return;
	}
	liveLabel->clear();
	titleLabel->clear();
	categoryLabel->clear();
	if (active) {
		Refresh();
		timer->start();
	}
}

void StreamInfoBar::SetActive(bool on)
{
	active = on;
	if (!on) {
		timer->stop();
	} else if (!broadcasterId.isEmpty()) {
		Refresh();
		timer->start();
	}
}

void StreamInfoBar::Refresh()
{
	if (broadcasterId.isEmpty() || !request) {
		return;
	}
	const int asked = generation;
	request("GET", HelixUrl("channels?broadcaster_id", broadcasterId), QByteArray(),
		[this, asked](int httpStatus, const QByteArray &body) {
			if (asked == generation && httpStatus == 200) {
				ShowChannel(body);
			}
		});
	request("GET", HelixUrl("streams?user_id", broadcasterId), QByteArray(),
		[this, asked](int httpStatus, const QByteArray &body) {
			if (asked == generation) {
				ShowStream(httpStatus, body);
			}
		});
}

void StreamInfoBar::ShowChannel(const QByteArray &body)
{
	char *t = nullptr, *c = nullptr, *id = nullptr;
	if (!obs_chat_channel_info(body.constData(), &t, &c, &id)) {
		return;
	}
	title = TakeChatString(t);
	category = TakeChatString(c);
	categoryId = TakeChatString(id);
	titleLabel->setText(title.isEmpty() ? QTStr("DROBS.StreamInfo.NoTitle") : title);
	categoryLabel->setText(category);
	categoryLabel->setVisible(!category.isEmpty());
}

void StreamInfoBar::ShowStream(int httpStatus, const QByteArray &body)
{
	if (httpStatus != 200) {
		return;
	}
	uint64_t viewers = 0;
	int64_t started = 0;
	if (!obs_chat_stream_live(body.constData(), &viewers, &started)) {
		liveLabel->setText(QString("<span style=\"color:#9AA0AA;\">%1</span>")
					   .arg(QTStr("DROBS.StreamInfo.Offline").toHtmlEscaped()));
		return;
	}
	const qint64 up = QDateTime::currentSecsSinceEpoch() - started;
	liveLabel->setText(QString("<span style=\"color:#FF4D4D;\">&#9679; %1</span> &middot; %2 &middot; %3")
				   .arg(QTStr("DROBS.StreamInfo.Live").toHtmlEscaped(),
					QTStr("DROBS.StreamInfo.Viewers").arg(viewers).toHtmlEscaped(), Uptime(up)));
}

void StreamInfoBar::Edit()
{
	if (!editable || broadcasterId.isEmpty()) {
		return;
	}
	auto *dialog = new StreamInfoDialog(this, request, broadcasterId, title, category, categoryId);
	dialog->setAttribute(Qt::WA_DeleteOnClose);
	dialog->saved = [this]() {
		Refresh();
	};
	dialog->open();
}

StreamInfoDialog::StreamInfoDialog(QWidget *parent, StreamInfoBar::Request request_, const QString &id,
				   const QString &title, const QString &category, const QString &categoryId)
	: QDialog(parent),
	  request(std::move(request_)),
	  broadcasterId(id),
	  chosenCategoryId(categoryId),
	  chosenCategory(category)
{
	setWindowTitle(QTStr("DROBS.StreamInfo.Edit"));
	setMinimumWidth(420);
	auto *layout = new QVBoxLayout(this);
	auto *form = new QFormLayout();

	titleEdit = new QLineEdit(title, this);
	titleEdit->setMaxLength(140);
	categoryEdit = new QLineEdit(category, this);
	categoryEdit->setPlaceholderText(QTStr("DROBS.StreamInfo.CategorySearch"));
	categoryEdit->setClearButtonEnabled(true);
	form->addRow(QTStr("DROBS.StreamInfo.Title"), titleEdit);
	form->addRow(QTStr("DROBS.StreamInfo.Category"), categoryEdit);
	layout->addLayout(form);

	results = new QListWidget(this);
	results->setFixedHeight(kCategoryListHeight);
	results->setIconSize(kBoxArtSize);
	results->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
	results->hide();
	layout->addWidget(results);

	error = new QLabel(this);
	error->setWordWrap(true);
	error->setStyleSheet("color: rgb(220, 60, 60);");
	error->hide();
	layout->addWidget(error);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
	layout->addWidget(buttons);
	connect(buttons, &QDialogButtonBox::accepted, this, [this]() { Save(); });
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

	images = new QNetworkAccessManager(this);
	searchTimer = new QTimer(this);
	searchTimer->setSingleShot(true);
	searchTimer->setInterval(kCategorySearchDelayMs);
	connect(searchTimer, &QTimer::timeout, this, [this]() { Search(); });
	connect(categoryEdit, &QLineEdit::textEdited, this, [this]() { searchTimer->start(); });
	connect(results, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
		chosenCategoryId = item->data(kCategoryIdRole).toString();
		chosenCategory = item->text();
		categoryEdit->setText(item->text());
		results->hide();
		error->hide();
		adjustSize();
	});
}

void StreamInfoDialog::Search()
{
	const QString query = categoryEdit->text().trimmed();
	const int asked = ++searchGeneration;
	if (query.isEmpty()) {
		results->hide();
		return;
	}
	const QString url = "https://api.twitch.tv/helix/search/categories?first=20&query=" +
			    QString::fromUtf8(QUrl::toPercentEncoding(query));
	QPointer<StreamInfoDialog> self(this);
	request("GET", url, QByteArray(), [self, asked](int httpStatus, const QByteArray &body) {
		/* The dialog may have closed while Twitch answered. */
		if (self && asked == self->searchGeneration && httpStatus == 200) {
			self->ShowResults(body);
		}
	});
}

void StreamInfoDialog::ShowResults(const QByteArray &body)
{
	results->clear();
	/* Rows keep their height while the pictures load. */
	QPixmap blank(kBoxArtSize);
	blank.fill(Qt::transparent);
	const QString listing = TakeChatString(obs_chat_categories(body.constData()));
	const QStringList lines = listing.split('\n', Qt::SkipEmptyParts);
	for (const QString &line : lines) {
		const QStringList parts = line.split('\t');
		auto *item = new QListWidgetItem(QIcon(blank), parts.value(1), results);
		item->setData(kCategoryIdRole, parts.value(0));
		if (!parts.value(2).isEmpty()) {
			LoadBoxArt(results->row(item), parts.value(2), searchGeneration);
		}
	}
	results->setVisible(results->count() > 0);
	adjustSize();
}

void StreamInfoDialog::LoadBoxArt(int row, const QString &url, int asked)
{
	QNetworkReply *reply = images->get(QNetworkRequest(QUrl(url)));
	connect(reply, &QNetworkReply::finished, this, [this, reply, row, asked]() {
		reply->deleteLater();
		QListWidgetItem *item = asked == searchGeneration ? results->item(row) : nullptr;
		QPixmap art;
		if (item && reply->error() == QNetworkReply::NoError && art.loadFromData(reply->readAll())) {
			item->setIcon(QIcon(art));
		}
	});
}

void StreamInfoDialog::Save()
{
	if (categoryEdit->text().trimmed() != chosenCategory) {
		error->setText(QTStr("DROBS.StreamInfo.PickCategory"));
		error->show();
		return;
	}
	char *built = obs_chat_channel_update_body(titleEdit->text().toUtf8().constData(),
						   chosenCategoryId.toUtf8().constData());
	const QString body = TakeChatString(built);
	if (body.isEmpty()) {
		error->setText(QTStr("DROBS.StreamInfo.BadTitle"));
		error->show();
		return;
	}
	setEnabled(false);
	QPointer<StreamInfoDialog> self(this);
	request("PATCH", HelixUrl("channels?broadcaster_id", broadcasterId), body.toUtf8(),
		[self](int httpStatus, const QByteArray &) {
			if (!self) {
				return;
			}
			self->setEnabled(true);
			if (httpStatus == 204 || httpStatus == 200) {
				if (self->saved) {
					self->saved();
				}
				self->accept();
				return;
			}
			self->error->setText(httpStatus == 401 || httpStatus == 403
						     ? QTStr("DROBS.StreamInfo.NeedReconnect")
						     : QTStr("DROBS.StreamInfo.SaveFailed").arg(httpStatus));
			self->error->show();
		});
}
