//! The WebSocket client framing EventSub (and Kick chat) use: RFC 6455
//! frames a client sends (always masked) and reads (never masked).

use obs_chat::websocket::{
    Frame, OP_CLOSE, OP_PING, OP_PONG, OP_TEXT, Reader, client_frame, handshake_request,
};

fn server_frame(fin: bool, opcode: u8, payload: &[u8]) -> Vec<u8> {
    let mut out = vec![if fin { 0x80 } else { 0 } | opcode];
    match payload.len() {
        n if n < 126 => out.push(n as u8),
        n if n <= 0xFFFF => {
            out.push(126);
            out.extend_from_slice(&(n as u16).to_be_bytes());
        }
        n => {
            out.push(127);
            out.extend_from_slice(&(n as u64).to_be_bytes());
        }
    }
    out.extend_from_slice(payload);
    out
}

#[test]
fn client_frames_are_masked() {
    let frame = client_frame(OP_PONG, b"hi", [1, 2, 3, 4]);
    assert_eq!(frame, [0x8A, 0x82, 1, 2, 3, 4, b'h' ^ 1, b'i' ^ 2]);
    let long = client_frame(OP_TEXT, &[0u8; 300], [0, 0, 0, 0]);
    assert_eq!(&long[..4], &[0x81, 0xFE, 0x01, 0x2C]);
    assert_eq!(long.len(), 4 + 4 + 300);
}

#[test]
fn reader_returns_whole_messages_across_reads() {
    let mut reader = Reader::default();
    let text = server_frame(true, OP_TEXT, br#"{"a":1}"#);
    reader.push(&text[..3]);
    assert_eq!(reader.next_frame(), Ok(None));
    reader.push(&text[3..]);
    assert_eq!(
        reader.next_frame(),
        Ok(Some(Frame {
            opcode: OP_TEXT,
            payload: br#"{"a":1}"#.to_vec()
        }))
    );
    assert_eq!(reader.next_frame(), Ok(None));
}

#[test]
fn reader_joins_fragments_and_passes_control_frames_between() {
    let mut reader = Reader::default();
    let mut data = server_frame(false, OP_TEXT, b"hel");
    data.extend(server_frame(true, OP_PING, b"p"));
    data.extend(server_frame(true, 0, b"lo"));
    data.extend(server_frame(true, OP_CLOSE, &[0x03, 0xE8]));
    reader.push(&data);
    assert_eq!(
        reader.next_frame(),
        Ok(Some(Frame {
            opcode: OP_PING,
            payload: b"p".to_vec()
        }))
    );
    assert_eq!(
        reader.next_frame(),
        Ok(Some(Frame {
            opcode: OP_TEXT,
            payload: b"hello".to_vec()
        }))
    );
    assert_eq!(
        reader.next_frame(),
        Ok(Some(Frame {
            opcode: OP_CLOSE,
            payload: vec![0x03, 0xE8]
        }))
    );
}

#[test]
fn reader_reads_extended_lengths_and_refuses_huge_messages() {
    let mut reader = Reader::default();
    reader.push(&server_frame(true, OP_TEXT, &[b'x'; 70_000]));
    assert_eq!(reader.next_frame().unwrap().unwrap().payload.len(), 70_000);

    let mut huge = vec![0x81, 127];
    huge.extend_from_slice(&(64u64 * 1024 * 1024).to_be_bytes());
    reader.push(&huge);
    assert!(reader.next_frame().is_err());
}

#[test]
fn handshake_asks_to_upgrade() {
    let request = handshake_request("eventsub.wss.twitch.tv", "/ws", "dGhlIHNhbXBsZSBub25jZQ==");
    assert!(request.starts_with("GET /ws HTTP/1.1\r\nHost: eventsub.wss.twitch.tv\r\n"));
    for line in [
        "Upgrade: websocket\r\n",
        "Connection: Upgrade\r\n",
        "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n",
        "Sec-WebSocket-Version: 13\r\n",
    ] {
        assert!(request.contains(line), "{line}");
    }
    assert!(request.ends_with("\r\n\r\n"));
}
