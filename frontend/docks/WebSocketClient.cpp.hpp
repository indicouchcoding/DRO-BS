#include "frontend/build/frontend-chat.pch.hpp"

/* DROBS WebSocket client: see WebSocketClient.hpp. */

namespace {

constexpr int kOpText = 0x1;
constexpr int kOpClose = 0x8;
constexpr int kOpPing = 0x9;
constexpr int kOpPong = 0xA;
/* An upgrade answer is a few hundred bytes. */
constexpr qsizetype kMaxHandshakeBytes = qsizetype{16} * 1024;

QByteArray AcceptFor(const QByteArray &key)
{
	return QCryptographicHash::hash(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11", QCryptographicHash::Sha1)
		.toBase64();
}

/* Qt's bytes are char, obs-chat's are uint8_t: the same bytes either way. */
const uint8_t *ToBytes(const QByteArray &data)
{
	return static_cast<const uint8_t *>(static_cast<const void *>(data.constData()));
}

const char *ToChars(const uint8_t *data)
{
	return static_cast<const char *>(static_cast<const void *>(data));
}

} // namespace

WebSocketClient::WebSocketClient(QObject *parent) : QObject(parent) {}

WebSocketClient::~WebSocketClient()
{
	Drop();
}

void WebSocketClient::Open(const QUrl &url)
{
	Drop();
	reader = obs_chat_ws_reader_new();
	socket = new QSslSocket(this);
	connect(socket, &QSslSocket::encrypted, this, [this, url]() { OnEncrypted(url); });
	connect(socket, &QSslSocket::readyRead, this, &WebSocketClient::OnReadyRead);
	connect(socket, &QSslSocket::disconnected, this, &WebSocketClient::Gone);
	connect(socket, &QSslSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
		blog(LOG_INFO, "[WebSocket] %s", socket ? socket->errorString().toUtf8().constData() : "");
		Gone();
	});
	socket->connectToHostEncrypted(url.host(), static_cast<quint16>(url.port(443)));
}

void WebSocketClient::OnEncrypted(const QUrl &url)
{
	QByteArray nonce(16, Qt::Uninitialized);
	QRandomGenerator::system()->fillRange(static_cast<quint32 *>(static_cast<void *>(nonce.data())), 4);
	const QByteArray key = nonce.toBase64();
	expectedAccept = AcceptFor(key);
	QString path = url.path(QUrl::FullyEncoded);
	if (path.isEmpty()) {
		path = "/";
	}
	if (url.hasQuery()) {
		path += "?" + url.query(QUrl::FullyEncoded);
	}
	char *request =
		obs_chat_ws_handshake(url.host().toUtf8().constData(), path.toUtf8().constData(), key.constData());
	if (request) {
		socket->write(request);
		obs_chat_string_free(request);
	}
}

void WebSocketClient::OnReadyRead()
{
	if (!socket) {
		return;
	}
	const QByteArray data = socket->readAll();
	if (!open) {
		handshake += data;
		if (!ReadHandshake()) {
			return;
		}
	} else {
		obs_chat_ws_reader_push(reader, ToBytes(data), static_cast<size_t>(data.size()));
	}
	ReadFrames();
}

/* True once the upgrade is accepted; the bytes after it go to the reader. */
bool WebSocketClient::ReadHandshake()
{
	const qsizetype end = handshake.indexOf("\r\n\r\n");
	if (end < 0) {
		if (handshake.size() > kMaxHandshakeBytes) {
			Gone();
		}
		return false;
	}
	const QList<QByteArray> lines = handshake.left(end).split('\n');
	bool accepted = false;
	if (!lines.isEmpty() && lines.first().contains(" 101 ")) {
		for (const QByteArray &line : lines) {
			const qsizetype colon = line.indexOf(':');
			if (colon > 0 && line.left(colon).trimmed().toLower() == "sec-websocket-accept") {
				accepted = line.mid(colon + 1).trimmed() == expectedAccept;
			}
		}
	}
	if (!accepted) {
		blog(LOG_INFO, "[WebSocket] Upgrade refused: %s",
		     lines.isEmpty() ? "" : lines.first().trimmed().constData());
		Gone();
		return false;
	}
	const QByteArray rest = handshake.mid(end + 4);
	handshake.clear();
	open = true;
	obs_chat_ws_reader_push(reader, ToBytes(rest), static_cast<size_t>(rest.size()));
	emit Opened();
	return socket != nullptr;
}

void WebSocketClient::ReadFrames()
{
	while (socket && reader) {
		uint8_t *payload = nullptr;
		size_t len = 0;
		const int opcode = obs_chat_ws_reader_next(reader, &payload, &len);
		if (opcode == OBS_CHAT_WS_NONE) {
			return;
		}
		if (opcode == OBS_CHAT_WS_ERROR) {
			blog(LOG_INFO, "[WebSocket] Bad frame; closing");
			Gone();
			return;
		}
		const QByteArray bytes(ToChars(payload), static_cast<qsizetype>(len));
		obs_chat_ws_bytes_free(payload, len);
		if (opcode == kOpPing) {
			Send(kOpPong, bytes);
		} else if (opcode == kOpClose) {
			Send(kOpClose, bytes.left(2));
			Gone();
			return;
		} else if (opcode == kOpText) {
			emit TextMessage(bytes);
		}
	}
}

void WebSocketClient::SendText(const QByteArray &text)
{
	if (open) {
		Send(kOpText, text);
	}
}

void WebSocketClient::Send(int opcode, const QByteArray &payload)
{
	if (!socket) {
		return;
	}
	size_t len = 0;
	uint8_t *frame = obs_chat_ws_frame(opcode, ToBytes(payload), static_cast<size_t>(payload.size()),
					   QRandomGenerator::global()->generate(), &len);
	socket->write(ToChars(frame), static_cast<qint64>(len));
	obs_chat_ws_bytes_free(frame, len);
}

void WebSocketClient::Close()
{
	if (open) {
		Send(kOpClose, QByteArray("\x03\xe8", 2));
		socket->flush();
	}
	Drop();
}

void WebSocketClient::Gone()
{
	if (!socket) {
		return;
	}
	Drop();
	emit Closed();
}

/* Forgets the connection without signals. */
void WebSocketClient::Drop()
{
	open = false;
	handshake.clear();
	if (socket) {
		socket->disconnect(this);
		socket->abort();
		socket->deleteLater();
		socket = nullptr;
	}
	if (reader) {
		obs_chat_ws_reader_free(reader);
		reader = nullptr;
	}
}
