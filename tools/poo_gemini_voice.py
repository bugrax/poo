#!/usr/bin/env python3
"""Audition Gemini Live voices directly on Poo's speaker (no server, no ElevenLabs, stdlib only).

    python3 tools/poo_gemini_voice.py list [filter]              # list Gemini prebuilt voices (optional substring filter)
    python3 tools/poo_gemini_voice.py presets                    # audition top playful voices on Poo one by one
    python3 tools/poo_gemini_voice.py try <voice_name> [text]    # speak a sample (or custom) line in <voice_name> on Poo
    python3 tools/poo_gemini_voice.py try <voice_name> --out a.wav [text]  # also save 24 kHz WAV locally
    python3 tools/poo_gemini_voice.py reset                      # factory reset: Poo forgets its Wi-Fi networks

Environment:
    GEMINI_API_KEY   (or read from firmware/poo/secrets.h)
    GEMINI_MODEL     (default: gemini-live-1)
    POO_LANG         (en | tr, default: en)
    POO_ADDR         (default: poo.local)

Poo's local device key (POO_KEY) is read from firmware/poo/secrets.h; nothing secret is printed.
Audio is streamed as native 24 kHz, 16-bit mono PCM over TCP port 7000 ("POO1 <key> 24000\\n").
"""
import base64, hashlib, json, os, re, socket, ssl, struct, sys, time, urllib.error, urllib.request, wave
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
SECRETS_H = ROOT / 'firmware/poo/secrets.h'
GEMINI_HOST = 'generativelanguage.googleapis.com'
GEMINI_MODEL = os.environ.get('GEMINI_MODEL', 'gemini-live-1')
POO = os.environ.get('POO_ADDR', 'poo.local')
LANG = os.environ.get('POO_LANG', 'auto').lower()
LANG_CODE = {'en': 'en-US', 'tr': 'tr-TR'}.get(LANG, '')

PLAYFUL_PRESETS = ['Puck', 'Leda', 'Laomedeia', 'Sadachbia', 'Zephyr', 'Fenrir']

SAMPLE = {
    'en': ("Hi! I'm Poo, your talking poop friend! Hee hee, I'm so happy to see you. "
           "What shall we do today? Riddles, a song, or dinosaurs?"),
    'tr': ("Merhaba! Ben Poo, senin konuşan kaka arkadaşın! Hı hı hı, seni gördüğüme çok sevindim. "
           "Bugün ne yapalım? Bilmece mi, şarkı mı, yoksa dinozorlar mı?"),
}.get(LANG, "Hi! I'm Poo, your talking poop friend!")


def read_define(name: str, default: str = '') -> str:
    if not SECRETS_H.exists():
        return default
    text = SECRETS_H.read_text(encoding='utf-8')
    m = re.search(rf'^\s*#define\s+{re.escape(name)}\s+"([^"]*)"', text, re.M)
    return m.group(1) if m else default


def gemini_key() -> str:
    k = os.environ.get('GEMINI_API_KEY') or read_define('GEMINI_API_KEY')
    if not k or k == 'your-gemini-api-key':
        sys.exit('GEMINI_API_KEY not found: set it in environment or firmware/poo/secrets.h')
    return k


def poo_key() -> str:
    k = read_define('POO_KEY') or read_define('PLAY_TOKEN')
    if not k:
        sys.exit('POO_KEY not found in firmware/poo/secrets.h')
    return k


# ---------------------------------------------------------------- minimal RFC 6455 WebSocket client
class _BufferedSocket:
    """Wraps a socket so bytes read past the HTTP upgrade headers are not dropped."""

    def __init__(self, sock, initial: bytes = b''):
        self._sock = sock
        self._buf = bytearray(initial)

    def recv(self, n: int) -> bytes:
        if self._buf:
            out = bytes(self._buf[:n])
            del self._buf[:n]
            return out
        return self._sock.recv(n)

    def sendall(self, data: bytes):
        return self._sock.sendall(data)

    def close(self):
        return self._sock.close()


def format_ws_close(payload: bytes) -> str:
    if len(payload) >= 2:
        (code,) = struct.unpack('!H', payload[:2])
        reason = payload[2:].decode('utf-8', errors='replace')
        return f'code={code} {reason}'.strip()
    return 'no close code'


def ws_encode_frame(opcode: int, payload: bytes, mask: bytes | None = None) -> bytes:
    if mask is None:
        mask = os.urandom(4)
    n = len(payload)
    if n <= 125:
        hdr = bytes([0x80 | (opcode & 0x0F), 0x80 | n])
    elif n <= 65535:
        hdr = struct.pack('!BBH', 0x80 | (opcode & 0x0F), 0x80 | 126, n)
    else:
        hdr = struct.pack('!BBQ', 0x80 | (opcode & 0x0F), 0x80 | 127, n)
    masked = bytes(b ^ mask[i & 3] for i, b in enumerate(payload))
    return hdr + mask + masked


def _recv_exact(sock, n: int) -> bytes:
    buf = bytearray()
    while len(buf) < n:
        chunk = sock.recv(n - len(buf))
        if not chunk:
            raise EOFError('WebSocket connection closed')
        buf.extend(chunk)
    return bytes(buf)


def ws_recv_frame(sock) -> tuple[bool, int, bytes]:
    b0, b1 = _recv_exact(sock, 2)
    fin = bool(b0 & 0x80)
    opcode = b0 & 0x0F
    masked = bool(b1 & 0x80)
    length = b1 & 0x7F
    if length == 126:
        (length,) = struct.unpack('!H', _recv_exact(sock, 2))
    elif length == 127:
        (length,) = struct.unpack('!Q', _recv_exact(sock, 8))
    mask = _recv_exact(sock, 4) if masked else None
    payload = _recv_exact(sock, length)
    if mask:
        payload = bytes(b ^ mask[i & 3] for i, b in enumerate(payload))
    return fin, opcode, payload


def ws_recv_message(sock) -> tuple[int, bytes]:
    msg_op = 0
    buf = bytearray()
    while True:
        fin, op, payload = ws_recv_frame(sock)
        if op == 0x9:  # PING
            sock.sendall(ws_encode_frame(0xA, payload))
            continue
        if op == 0xA:  # PONG
            continue
        if op == 0x8:  # CLOSE
            return op, payload
        if op != 0x0:
            msg_op = op
        buf.extend(payload)
        if fin:
            return msg_op, bytes(buf)


def ws_connect_gemini(key: str):
    raw = socket.create_connection((GEMINI_HOST, 443), timeout=15)
    ctx = ssl.create_default_context()
    sock = ctx.wrap_socket(raw, server_hostname=GEMINI_HOST)
    ws_key = base64.b64encode(os.urandom(16)).decode('ascii')
    path = f'/ws/google.ai.generativelanguage.v1beta.GenerativeService.BidiGenerateContent?key={key}'
    req = (
        f'GET {path} HTTP/1.1\r\n'
        f'Host: {GEMINI_HOST}\r\n'
        f'Upgrade: websocket\r\n'
        f'Connection: Upgrade\r\n'
        f'Sec-WebSocket-Key: {ws_key}\r\n'
        f'Sec-WebSocket-Version: 13\r\n\r\n'
    )
    sock.sendall(req.encode('ascii'))
    resp = bytearray()
    while b'\r\n\r\n' not in resp:
        chunk = sock.recv(1024)
        if not chunk:
            sock.close()
            raise RuntimeError('Handshake closed unexpectedly')
        resp.extend(chunk)
    head_bytes, leftover = bytes(resp).split(b'\r\n\r\n', 1)
    head = head_bytes.decode('latin1', errors='replace')
    status_line = head.splitlines()[0] if head else ''
    if ' 101 ' not in status_line:
        sock.close()
        raise RuntimeError(f'WebSocket upgrade failed: {status_line}')
    expected = base64.b64encode(hashlib.sha1((ws_key + '258EAFA5-E914-47DA-95CA-C5AB0DC85B11').encode()).digest()).decode()
    if f'sec-websocket-accept: {expected}'.lower() not in head.lower():
        sock.close()
        raise RuntimeError('Invalid Sec-WebSocket-Accept header')
    return _BufferedSocket(sock, leftover)


# ---------------------------------------------------------------- Poo TCP port 7000
def poo_connect(command: str = ''):
    s = socket.create_connection((POO, 7000), timeout=5)
    s.sendall(f'POO1 {poo_key()}{" " + command if command else ""}\n'.encode('ascii'))
    return s


def poo_finish(s):
    s.shutdown(socket.SHUT_WR)
    s.settimeout(60)
    while s.recv(64):
        pass


def write_wav(path: Path, pcm24k: bytes):
    with wave.open(str(path), 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(24000)
        w.writeframes(pcm24k)


# ---------------------------------------------------------------- commands
def list_voices(filt: str = ''):
    import urllib.parse
    needle = filt.lower()
    shown = 0
    page_token = ''
    key = gemini_key()
    for _ in range(50):
        params = {'type': 'prebuilt', 'page_size': '200'}
        if page_token:
            params['page_token'] = page_token
        url = f'https://{GEMINI_HOST}/v1beta/voices?{urllib.parse.urlencode(params)}'
        req = urllib.request.Request(url, headers={'x-goog-api-key': key})
        try:
            with urllib.request.urlopen(req, timeout=30) as r:
                data = json.loads(r.read().decode('utf-8'))
        except urllib.error.HTTPError as e:
            sys.exit(f'Gemini {e.code}: {e.read().decode(errors="replace")[:400]}')
        for v in data.get('voices') or []:
            name = v.get('name') or v.get('voiceName') or v.get('id') or ''
            desc = v.get('description') or v.get('style') or ''
            line = f'{name}  {desc}'.strip()
            if needle and needle not in line.lower():
                continue
            print(line)
            shown += 1
        page_token = data.get('next_page_token') or data.get('nextPageToken') or ''
        if not page_token:
            break
    if shown == 0:
        print('(no matching voices found)')


def synthesize_live(voice_name: str, text: str) -> bytes:
    key = gemini_key()
    sock = ws_connect_gemini(key)
    try:
        speech_cfg = {'voiceConfig': {'prebuiltVoiceConfig': {'voiceName': voice_name}}}
        if LANG_CODE and '2.5' not in GEMINI_MODEL:
            speech_cfg['languageCode'] = LANG_CODE
        setup = {
            'setup': {
                'model': f'models/{GEMINI_MODEL}',
                'generationConfig': {
                    'responseModalities': ['AUDIO'],
                    'temperature': 0.8,
                    'speechConfig': speech_cfg,
                },
                'systemInstruction': {
                    'parts': [{
                        'text': (
                            'You are Poo, a cheerful, bubbly, playful cartoon toy speaking to a kid. '
                            f'Read the user text warmly in {LANG_CODE} with lively toy energy and a smile.'
                        )
                    }]
                },
            }
        }
        sock.sendall(ws_encode_frame(0x1, json.dumps(setup).encode('utf-8')))

        # Wait for setupComplete
        while True:
            op, payload = ws_recv_message(sock)
            if op == 0x8:
                raise RuntimeError(f'Server closed socket during setup ({format_ws_close(payload)})')
            msg = json.loads(payload.decode('utf-8'))
            if 'setupComplete' in msg:
                break

        # Send text turn
        prompt = f'Please say this exact line cheerfully: {text}'
        sock.sendall(ws_encode_frame(0x1, json.dumps({'realtimeInput': {'text': prompt}}).encode('utf-8')))

        pcm = bytearray()
        while True:
            op, payload = ws_recv_message(sock)
            if op == 0x8:
                if not pcm:
                    raise RuntimeError(f'Server closed socket before audio ({format_ws_close(payload)})')
                print(f'Server closed socket ({format_ws_close(payload)})')
                break
            msg = json.loads(payload.decode('utf-8'))
            sc = msg.get('serverContent') or {}
            mt = sc.get('modelTurn') or {}
            for part in mt.get('parts') or []:
                inline = part.get('inlineData') or part.get('inline_data') or {}
                b64 = inline.get('data')
                if b64:
                    pcm.extend(base64.b64decode(b64))
            if sc.get('turnComplete') or sc.get('interrupted'):
                break
        return bytes(pcm)
    finally:
        try:
            sock.sendall(ws_encode_frame(0x8, struct.pack('!H', 1000)))
        except OSError:
            pass
        sock.close()


def try_voice(args):
    if not args:
        sys.exit('usage: python3 tools/poo_voice.py try <voice_name> [--out file.wav] [text]')
    voice = args[0]
    rest = args[1:]
    out_wav = None
    if '--out' in rest:
        i = rest.index('--out')
        out_wav = Path(rest[i + 1])
        rest = rest[:i] + rest[i + 2:]
    text = ' '.join(rest).strip() or SAMPLE
    t0 = time.time()
    print(f'Generating {voice} ({GEMINI_MODEL}, {LANG_CODE})...')
    pcm = synthesize_live(voice, text)
    dt = int((time.time() - t0) * 1000)
    print(f'Got {len(pcm) / 48000:.1f} s of 24 kHz audio in {dt} ms')
    if out_wav:
        write_wav(out_wav, pcm)
        print(f'Saved {out_wav}')
    else:
        with poo_connect('24000') as s:
            for i in range(0, len(pcm), 4096):
                s.sendall(pcm[i:i + 4096])
            poo_finish(s)


def audition_presets():
    for v in PLAYFUL_PRESETS:
        print(f'--- {v} ---')
        try:
            try_voice([v])
        except Exception as e:
            print(f'failed for {v}: {e}')
        time.sleep(1.5)


def reset():
    with poo_connect('RESET') as s:
        s.settimeout(5)
        print('Poo:', s.recv(100).decode(errors='replace').strip() or '(no answer)')


if __name__ == '__main__':
    a = sys.argv[1:] or ['?']
    if a[0] == 'list':
        list_voices(a[1] if len(a) > 1 else '')
    elif a[0] == 'presets':
        audition_presets()
    elif a[0] == 'try':
        try_voice(a[1:])
    elif a[0] == 'reset':
        reset()
    else:
        print(__doc__)
