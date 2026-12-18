#pragma once

/* DROBS: a small secure WebSocket client (wss://) for chat services that
 * push over WebSocket: Twitch EventSub, Kick chat. Qt WebSockets is not in
 * the build, so this speaks RFC 6455 over a QSslSocket; the framing is in
 * rust/obs-chat. Text messages only; it answers pings itself. */

#include <QByteArray>
#include <QObject>
#include <QUrl>

class QSslSocket;
struct obs_chat_ws_reader;

class WebSocketClient : public QObject {
	Q_OBJECT

public:
	explicit WebSocketClient(QObject *parent);
	~WebSocketClient() override;

	/* Connects to a wss:// URL; Opened() once the upgrade is accepted. */
	void Open(const QUrl &url);
	/* Closes quietly: no Closed() after this. */
	void Close();
	bool IsOpen() const { return open; }
	void SendText(const QByteArray &text);

signals:
	void Opened();
	void TextMessage(const QByteArray &text);
	/* The connection ended or failed (once per Open). */
	void Closed();

private:
	QSslSocket *socket = nullptr;
	obs_chat_ws_reader *reader = nullptr;
	QByteArray handshake;
	QByteArray expectedAccept;
	bool open = false;

	void OnEncrypted(const QUrl &url);
	void OnReadyRead();
	bool ReadHandshake();
	void ReadFrames();
	void Send(int opcode, const QByteArray &payload);
	void Gone();
	void Drop();
};
