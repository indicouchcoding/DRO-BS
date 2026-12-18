//! Just enough RFC 6455 for a chat client: the frames a client sends (always
//! masked) and a reader for the frames a server sends (never masked).
//! The C++ side owns the TLS socket; this side owns the bytes.

/// Continuation, text, binary, close, ping and pong opcodes.
pub const OP_CONTINUATION: u8 = 0x0;
pub const OP_TEXT: u8 = 0x1;
pub const OP_BINARY: u8 = 0x2;
pub const OP_CLOSE: u8 = 0x8;
pub const OP_PING: u8 = 0x9;
pub const OP_PONG: u8 = 0xA;

/// Largest message the reader will hold: chat and EventSub notifications are
/// a few KB, so anything near this is a broken or hostile peer.
pub const MAX_MESSAGE: usize = 16 * 1024 * 1024;

/// The HTTP/1.1 upgrade request that opens the WebSocket.
pub fn handshake_request(host: &str, path: &str, key: &str) -> String {
    format!(
        "GET {path} HTTP/1.1\r\nHost: {host}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\nUser-Agent: DRO-BS\r\n\r\n"
    )
}

/// One final frame from client to server, masked with `mask`.
pub fn client_frame(opcode: u8, payload: &[u8], mask: [u8; 4]) -> Vec<u8> {
    let mut out = Vec::with_capacity(payload.len() + 14);
    out.push(0x80 | (opcode & 0x0F));
    let n = payload.len();
    if n < 126 {
        out.push(0x80 | n as u8);
    } else if let Ok(short) = u16::try_from(n) {
        out.push(0x80 | 126);
        out.extend_from_slice(&short.to_be_bytes());
    } else {
        out.push(0x80 | 127);
        out.extend_from_slice(&(n as u64).to_be_bytes());
    }
    out.extend_from_slice(&mask);
    out.extend(payload.iter().enumerate().map(|(i, b)| b ^ mask[i % 4]));
    out
}

/// A whole message (fragments joined) or a control frame.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Frame {
    pub opcode: u8,
    pub payload: Vec<u8>,
}

/// The peer broke the protocol or sent too much; drop the connection.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ProtocolError;

/// Collects bytes from the socket and hands back frames as they complete.
#[derive(Debug, Default)]
pub struct Reader {
    buf: Vec<u8>,
    partial: Option<Frame>,
}

impl Reader {
    pub fn push(&mut self, bytes: &[u8]) {
        self.buf.extend_from_slice(bytes);
    }

    /// The next complete message or control frame, `Ok(None)` until more
    /// bytes arrive, or an error once the stream can't be trusted.
    pub fn next_frame(&mut self) -> Result<Option<Frame>, ProtocolError> {
        loop {
            let Some((fin, opcode, start, len)) = self.header()? else {
                return Ok(None);
            };
            if self.buf.len() < start + len {
                return Ok(None);
            }
            let payload: Vec<u8> = self.buf[start..start + len].to_vec();
            self.buf.drain(..start + len);

            if opcode >= OP_CLOSE {
                if !fin || len > 125 {
                    return Err(ProtocolError);
                }
                return Ok(Some(Frame { opcode, payload }));
            }
            let message = match (opcode, self.partial.take()) {
                (OP_CONTINUATION, Some(mut m)) => {
                    if m.payload.len() + payload.len() > MAX_MESSAGE {
                        return Err(ProtocolError);
                    }
                    m.payload.extend_from_slice(&payload);
                    m
                }
                (OP_TEXT | OP_BINARY, None) => Frame { opcode, payload },
                _ => return Err(ProtocolError),
            };
            if fin {
                return Ok(Some(message));
            }
            self.partial = Some(message);
        }
    }

    /// (fin, opcode, payload start, payload length) once the header is here.
    fn header(&self) -> Result<Option<(bool, u8, usize, usize)>, ProtocolError> {
        let b = &self.buf;
        if b.len() < 2 {
            return Ok(None);
        }
        if b[1] & 0x80 != 0 || b[0] & 0x70 != 0 {
            return Err(ProtocolError);
        }
        let (fin, opcode) = (b[0] & 0x80 != 0, b[0] & 0x0F);
        let (start, len) = match b[1] & 0x7F {
            126 if b.len() < 4 => return Ok(None),
            126 => (4, usize::from(u16::from_be_bytes([b[2], b[3]]))),
            127 if b.len() < 10 => return Ok(None),
            127 => {
                let mut n = [0u8; 8];
                n.copy_from_slice(&b[2..10]);
                (
                    10,
                    usize::try_from(u64::from_be_bytes(n)).map_err(|_| ProtocolError)?,
                )
            }
            n => (2, usize::from(n)),
        };
        if len > MAX_MESSAGE {
            return Err(ProtocolError);
        }
        Ok(Some((fin, opcode, start, len)))
    }
}
