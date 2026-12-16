#include "frontend/build/frontend-chat.pch.hpp"

/* DROBS chat emote picker: see EmotePicker.hpp. */

namespace {

constexpr int kPickerIcon = 28;
constexpr int kPickerCell = 38;
/* No emote image is this big. */
constexpr qint64 kPickerMaxBytes = qint64{4} * 1024 * 1024;
constexpr int kUrlRole = Qt::UserRole + 1;

/* The emote services' and Twitch's image hosts, as the chat view allows. */
bool PickerImageHost(const QString &host)
{
	return host == "static-cdn.jtvnw.net" || host == "cdn.7tv.app" || host == "cdn.betterttv.net" ||
	       host == "cdn.frankerfacez.com";
}

/* A still, square-padded image the grid's icon size. */
QIcon StillIcon(QImage image)
{
	if (image.isNull()) {
		return QIcon();
	}
	if (image.height() != kPickerIcon) {
		image = image.scaledToHeight(kPickerIcon, Qt::SmoothTransformation);
	}
	if (image.width() > kPickerIcon) {
		image = image.scaledToWidth(kPickerIcon, Qt::SmoothTransformation);
	}
	return QIcon(QPixmap::fromImage(image));
}

} // namespace

EmotePicker::EmotePicker(QWidget *parent, Lister lister_, Cached cached_)
	: QFrame(parent, Qt::Popup),
	  lister(std::move(lister_)),
	  cached(std::move(cached_))
{
	setObjectName("drobsEmotePicker");
	setFrameShape(QFrame::StyledPanel);
	resize(320, 300);

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(6, 6, 6, 6);
	layout->setSpacing(6);

	search = new QLineEdit(this);
	search->setPlaceholderText(QTStr("DROBS.Chat.Emotes.Search"));
	search->setClearButtonEnabled(true);
	layout->addWidget(search);

	grid = new QListWidget(this);
	grid->setViewMode(QListView::IconMode);
	grid->setIconSize(QSize(kPickerIcon, kPickerIcon));
	grid->setGridSize(QSize(kPickerCell, kPickerCell));
	grid->setUniformItemSizes(true);
	grid->setMovement(QListView::Static);
	grid->setResizeMode(QListView::Adjust);
	grid->setSelectionMode(QAbstractItemView::NoSelection);
	grid->setMouseTracking(true);
	layout->addWidget(grid, 1);

	empty = new QLabel(QTStr("DROBS.Chat.Emotes.None"), this);
	empty->setWordWrap(true);
	empty->setAlignment(Qt::AlignCenter);
	layout->addWidget(empty, 1);

	network = new QNetworkAccessManager(this);

	connect(search, &QLineEdit::textChanged, this, [this]() { Refill(); });
	connect(grid, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
		const QString name = item->data(Qt::UserRole).toString();
		hide();
		if (picked) {
			picked(name);
		}
	});
	connect(grid->verticalScrollBar(), &QScrollBar::valueChanged, this, [this]() { FetchVisible(); });
}

void EmotePicker::Popup(const QPoint &corner)
{
	search->clear();
	Refill();
	move(corner - QPoint(width(), height()));
	show();
	search->setFocus();
	/* The grid has its real size only once shown. */
	QTimer::singleShot(0, this, [this]() { FetchVisible(); });
}

void EmotePicker::Refill()
{
	grid->clear();
	const QString listing = lister ? lister(search->text()) : QString();
	const QStringList lines = listing.split('\n', Qt::SkipEmptyParts);
	for (const QString &line : lines) {
		const QStringList parts = line.split('\t');
		if (parts.size() != 3) {
			continue;
		}
		auto *item = new QListWidgetItem(grid);
		item->setData(Qt::UserRole, parts[1]);
		item->setData(kUrlRole, parts[2]);
		item->setToolTip(parts[1]);
		item->setSizeHint(QSize(kPickerCell, kPickerCell));
		auto found = icons.constFind(parts[2]);
		if (found != icons.constEnd()) {
			item->setIcon(*found);
		}
	}
	const bool none = grid->count() == 0;
	grid->setVisible(!none);
	empty->setVisible(none);
	if (isVisible()) {
		FetchVisible();
	}
}

/* Downloads only the emotes on screen: a scroll fetches the next ones. */
void EmotePicker::FetchVisible()
{
	const QRect shown = grid->viewport()->rect();
	for (int i = 0; i < grid->count(); ++i) {
		QListWidgetItem *item = grid->item(i);
		if (!item->icon().isNull() || !grid->visualItemRect(item).intersects(shown)) {
			continue;
		}
		Fetch(item->data(kUrlRole).toString());
	}
}

void EmotePicker::Fetch(const QString &url)
{
	if (icons.contains(url) || pending.contains(url)) {
		return;
	}
	const QUrl address(url);
	if (cached) {
		const QIcon icon = StillIcon(cached(address));
		if (!icon.isNull()) {
			icons.insert(url, icon);
			ShowIcon(url);
			return;
		}
	}
	if (address.scheme() != "https" || !PickerImageHost(address.host())) {
		return;
	}
	pending.insert(url);
	QNetworkReply *reply = network->get(QNetworkRequest(address));
	connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64) {
		if (received > kPickerMaxBytes) {
			reply->abort();
		}
	});
	connect(reply, &QNetworkReply::finished, this, [this, reply, url]() {
		reply->deleteLater();
		pending.remove(url);
		Loaded(url, reply->error() == QNetworkReply::NoError ? reply->readAll() : QByteArray());
	});
}

void EmotePicker::Loaded(const QString &url, const QByteArray &bytes)
{
	QBuffer buffer;
	buffer.setData(bytes);
	buffer.open(QIODevice::ReadOnly);
	/* The first frame only: the picker never animates. */
	const QIcon icon = StillIcon(QImageReader(&buffer).read());
	if (icon.isNull()) {
		return;
	}
	icons.insert(url, icon);
	ShowIcon(url);
}

void EmotePicker::ShowIcon(const QString &url)
{
	const QIcon icon = icons.value(url);
	for (int i = 0; i < grid->count(); ++i) {
		QListWidgetItem *item = grid->item(i);
		if (item->data(kUrlRole).toString() == url) {
			item->setIcon(icon);
		}
	}
}
