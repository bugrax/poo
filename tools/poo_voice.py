#!/usr/bin/env python3
"""Poo's voice: design or pick an ElevenLabs voice and hear it on Poo's own speaker.

    python3 poo_voice.py design              # ElevenLabs designs 3 candidate voices, plays them on Poo one by one
    python3 poo_voice.py play 2              # play candidate 2 on Poo again
    python3 poo_voice.py save 2              # save candidate 2 to your ElevenLabs account as "Poo", make it the default
    python3 poo_voice.py say "Hello!"        # say something in the default voice, streamed to Poo
    python3 poo_voice.py try <voice_id>      # try a library voice with a sample sentence
    python3 poo_voice.py use <voice_id> Name # make that voice the default
    python3 poo_voice.py reset               # factory reset: Poo forgets its Wi-Fi networks and opens the setup screen

Environment: ELEVENLABS_API_KEY (or server/poo.env), POO_LANG (en | tr, default en),
POO_ADDR (default poo.local). The Poo key is read from firmware/poo/secrets.h (POO_KEY); nothing is printed.
Audio to Poo: raw PCM, 16 kHz, 16-bit, mono over TCP port 7000, after the line "POO1 <key>".
No extra Python packages needed; ffmpeg only if ElevenLabs returns mp3.
The chosen voice id goes to the server as POO_VOICE (server/poo.env).
"""
import base64, json, os, re, socket, subprocess, sys, time, urllib.error, urllib.request, wave
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
API = 'https://api.elevenlabs.io'
POO = os.environ.get('POO_ADDR', 'poo.local')
LANG = os.environ.get('POO_LANG', 'en')
CANDIDATES = HERE / 'voice-candidates'
SETTINGS = HERE / 'voice.json'          # the chosen voice id (not a secret)

DESCRIPTION = ("A cheerful, bubbly, playful cartoon character voice for a friendly children's toy called Poo. "
               'Bright, warm and slightly high-pitched, full of energy and little giggles, with a big smile in every word. '
               'Silly and kind, never scary or sarcastic. ' +
               {'en': 'Speaks clear, natural English.',
                'tr': 'Speaks Turkish natively with a clear, standard Istanbul accent.'}[LANG])
SAMPLE = {
    'en': ("Hi! I'm Poo, your talking poop friend! Hee hee, I'm so happy to see you. "
           'What shall we do today? Riddles, a song, or shall we talk about dinosaurs? Go on, ask me something!'),
    'tr': ('Merhaba! Ben Poo, senin konuşan kaka arkadaşın! Hı hı hı, seni gördüğüme çok sevindim. '
           'Bugün ne yapalım? Bilmece mi soralım, şarkı mı söyleyelim, yoksa dinozorları mı konuşalım? Hadi, bana bir soru sor!'),
}[LANG]


def eleven_key():
    k = os.environ.get('ELEVENLABS_API_KEY')
    env_file = ROOT / 'server/poo.env'
    if not k and env_file.exists():
        for line in env_file.read_text().splitlines():
            if line.startswith('ELEVENLABS_API_KEY='):
                k = line.split('=', 1)[1].split('#')[0].strip().strip('"\'')
    if not k:
        sys.exit('ElevenLabs key not found: set ELEVENLABS_API_KEY')
    return k


def poo_key():
    text = (ROOT / 'firmware/poo/secrets.h').read_text()
    m = re.search(r'#define\s+(?:POO_KEY|PLAY_TOKEN)\s+"([^"]+)"', text)
    if not m:
        sys.exit('POO_KEY not found in firmware/poo/secrets.h')
    return m.group(1)


def request(path, body=None, stream=False):
    req = urllib.request.Request(API + path, data=json.dumps(body).encode() if body is not None else None,
                                 headers={'xi-api-key': eleven_key(), 'Content-Type': 'application/json'},
                                 method='POST' if body is not None else 'GET')
    try:
        r = urllib.request.urlopen(req, timeout=120)
    except urllib.error.HTTPError as e:
        sys.exit(f'ElevenLabs {e.code}: {e.read().decode(errors="replace")[:400]}')
    return r if stream else json.loads(r.read())


def poo_connect(command=''):
    s = socket.create_connection((POO, 7000), timeout=5)
    s.sendall(f'POO1 {poo_key()}{" " + command if command else ""}\n'.encode())
    return s


def poo_finish(s):
    """Done sending: close our side and wait until Poo has played everything and closes the connection."""
    s.shutdown(socket.SHUT_WR)
    s.settimeout(60)
    while s.recv(64):
        pass


def poo_play(pcm: bytes):
    with poo_connect() as s:
        for i in range(0, len(pcm), 4096):
            s.sendall(pcm[i:i + 4096])
        poo_finish(s)


def to_pcm16k(data: bytes, kind: str) -> bytes:
    if kind.startswith('audio/pcm') or kind == 'pcm':
        return data
    return subprocess.run(['ffmpeg', '-v', 'error', '-i', '-', '-f', 's16le', '-ac', '1', '-ar', '16000', '-'],
                          input=data, capture_output=True, check=True).stdout


def write_wav(path: Path, pcm: bytes):
    with wave.open(str(path), 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(16000); w.writeframes(pcm)


def design():
    print('ElevenLabs is designing voices (this can take half a minute)...')
    r = request('/v1/text-to-voice/design', {'voice_description': DESCRIPTION, 'model_id': 'eleven_multilingual_ttv_v2',
                                              'text': SAMPLE, 'auto_generate_text': False})
    CANDIDATES.mkdir(exist_ok=True)
    found = []
    for i, p in enumerate(r['previews'], 1):
        pcm = to_pcm16k(base64.b64decode(p['audio_base_64']), p.get('media_type', 'audio/mpeg'))
        (CANDIDATES / f'candidate-{i}.pcm').write_bytes(pcm)
        write_wav(CANDIDATES / f'candidate-{i}.wav', pcm)
        found.append({'no': i, 'generated_voice_id': p['generated_voice_id'], 'seconds': round(len(pcm) / 32000, 1)})
    (CANDIDATES / 'candidates.json').write_text(json.dumps(
        {'description': DESCRIPTION, 'text': r.get('text', SAMPLE), 'candidates': found}, ensure_ascii=False, indent=1))
    for c in found:
        print(f"playing on Poo: candidate {c['no']} ({c['seconds']} s)")
        poo_play((CANDIDATES / f"candidate-{c['no']}.pcm").read_bytes())
        time.sleep(1.5)


def play(no):
    poo_play((CANDIDATES / f'candidate-{no}.pcm').read_bytes())


def save(no):
    c = next(x for x in json.loads((CANDIDATES / 'candidates.json').read_text())['candidates'] if x['no'] == int(no))
    r = request('/v1/text-to-voice', {'voice_name': 'Poo', 'voice_description': DESCRIPTION,
                                      'generated_voice_id': c['generated_voice_id']})
    SETTINGS.write_text(json.dumps({'voice_id': r['voice_id'], 'name': 'Poo', 'candidate': int(no)}, indent=1))
    print(f"saved: Poo voice {r['voice_id']} (put it in server/poo.env as POO_VOICE)")


def say(text, model='eleven_v3', voice=None):
    voice = voice or json.loads(SETTINGS.read_text())['voice_id']
    t0 = time.time()
    r = request(f'/v1/text-to-speech/{voice}/stream?output_format=pcm_16000',
                {'text': text, 'model_id': model, 'language_code': LANG}, stream=True)
    total = 0
    with poo_connect() as s:
        while True:
            chunk = r.read(4096)
            if not chunk:
                break
            if total == 0:
                print(f'first audio after {int((time.time() - t0) * 1000)} ms')
            s.sendall(chunk)
            total += len(chunk)
        poo_finish(s)
    print(f'sent {total / 32000:.1f} s of audio')


def reset():
    with poo_connect('RESET') as s:
        s.settimeout(5)
        print('Poo:', s.recv(100).decode(errors='replace').strip() or '(no answer)')


if __name__ == '__main__':
    a = sys.argv[1:] or ['?']
    if a[0] == 'design': design()
    elif a[0] == 'play': play(a[1])
    elif a[0] == 'save': save(a[1])
    elif a[0] == 'say': say(' '.join(a[1:]))
    elif a[0] == 'try': say(' '.join(a[2:]) or SAMPLE, voice=a[1])
    elif a[0] == 'use':
        SETTINGS.write_text(json.dumps({'voice_id': a[1], 'name': ' '.join(a[2:]) or 'Poo'}, indent=1))
        print('default voice:', a[1])
    elif a[0] == 'reset': reset()
    else: print(__doc__)
