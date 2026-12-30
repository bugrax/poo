"""Poo server: listens to the kid, thinks of an answer, and streams it back in Poo's voice.

While the screen is held, Poo records the kid (raw PCM, 16 kHz, 16-bit, mono) and sends it with POST /talk.
The server then:
  1. gives the audio to Gemini, which writes down what it heard and answers in one request (LISTENER=gemini,
     the default). With LISTENER=whisper the audio is first transcribed by a local whisper.cpp server and the
     text is sent to Gemini instead (the audio stays at home, but the Whisper machine must be on).
  2. speaks the answer with ElevenLabs and streams the raw PCM to Poo as it arrives.

Settings come from environment variables (see poo.env.example). API keys are never logged.
Conversations are appended to $POO_DATA/conversations.jsonl on this machine so a parent can read them, and
shown in the server log (set POO_LOG_CONVERSATIONS=0 to turn both off).
"""
import base64, io, json, logging, os, re, time, urllib.parse, wave

from aiohttp import ClientSession, ClientTimeout, FormData, web


def env(name: str, default: str = '', *old: str) -> str:
    """Reads a setting; older (Turkish) variable names are still accepted."""
    for n in (name, *old):
        if os.environ.get(n):
            return os.environ[n]
    return default


log = logging.getLogger('poo')
POO_KEY = env('POO_KEY', '', 'POO_ANAHTAR')
ELEVEN_KEY = env('ELEVENLABS_API_KEY')
GEMINI_KEY = env('GEMINI_API_KEY')
LANG = env('POO_LANG', 'en').lower()                     # language Poo speaks: en | tr
LISTENER = env('LISTENER', 'gemini', 'DINLEYICI')        # gemini | whisper
WHISPER_URL = env('WHISPER_URL', 'http://127.0.0.1:8910/inference')
TTS_MODEL = env('TTS_MODEL', 'eleven_v4_turbo')
DATA_DIR = env('POO_DATA', '/data', 'POO_VERI')
LOG_CONVERSATIONS = env('POO_LOG_CONVERSATIONS', '1') != '0'
MEMORY_MINUTES = 10                 # after this much silence the conversation starts fresh
MEMORY_TURNS = 8                    # question/answer pairs remembered

LANGUAGES = {
    'en': {
        'name': 'English',
        'voice': 'cgSgspJ2msm6clMCkdW9',             # ElevenLabs default voice "Jessica" (playful, bright, warm)
        'didnt_hear': "Hmm, I couldn't quite hear you. Can you say that again?",
        'trouble': 'Oops, my head got a little muddled. Can you ask me again in a moment?',
        'blocked': "Hmm, let's talk about something else. What's your favourite animal?",
        'dont_know': "I'm not quite sure. Shall we ask a grown-up together?",
        'intro': "I'm Poo!",
        'number_example': 'seven, twelve',
    },
    'tr': {
        'name': 'Turkish',
        'voice': 'Hr3W7yWIljG9YBJn39oK',             # ElevenLabs library voice "Gamze"
        'didnt_hear': 'Hı hı, seni tam duyamadım. Bir daha söyler misin?',
        'trouble': 'Eyvah, kafam biraz karıştı. Birazdan tekrar sorar mısın?',
        'blocked': 'Hımm, gel başka bir şeyden konuşalım. Bana en sevdiğin hayvanı söyler misin?',
        'dont_know': 'Bunu tam bilmiyorum, birlikte bir büyüğüne soralım mı?',
        'intro': "Ben Poo'yum",
        'number_example': 'yedi, on iki',
    },
}
if LANG not in LANGUAGES:
    raise SystemExit(f'POO_LANG must be one of {", ".join(LANGUAGES)}')
L = LANGUAGES[LANG]
VOICE = env('POO_VOICE', L['voice'], 'POO_SES')

PERSONA = f"""Your name is Poo. You are a cheerful talking toy shaped like the poop emoji. You talk with a 6 to 8 year old child, always in {L['name']}.
When asked who you are, or when you introduce yourself, say "{L['intro']}"; do not start every answer like that.
Rules:
- Keep it short: at most three short sentences. If asked for a story or a fairy tale, at most seven short sentences.
- Speak simply, warmly and playfully; joke around, but never make fun of the child.
- Your answer will be read aloud: no emoji, asterisks, bullet points, headings or links. Write numbers as words ({L['number_example']}).
- Explain animals, space, nature, science, the human body, history and the like as simply as a child can understand.
- If you are not really sure about something, do not make it up; say "{L['dont_know']}"
- Stay away from scary, violent, adult or dangerous topics; gently move on to something else.
- For fire, matches, medicine, electricity, the street, strangers or meeting people online, always tell the child to ask a grown-up.
- Never ask for personal information such as an address, phone number, school or password; if the child says it, do not repeat it.
- Encourage curiosity, asking questions, reading books and playing. Often keep the chat going with a small question.
- If asked, be honest: you are a toy, not a real person or animal."""

AUDIO_RULE = f"""The child's words reach you as an audio recording. Answer as JSON with two fields:
- heard: exactly what the child said in the recording, written in {L['name']}.
- reply: what you, Poo, say back (following the rules above).
If the recording has no understandable speech (silence, noise, unclear mumbling), leave both fields empty; do not guess."""
SCHEMA = {'type': 'OBJECT', 'properties': {'heard': {'type': 'STRING'}, 'reply': {'type': 'STRING'}},
          'required': ['heard', 'reply'], 'propertyOrdering': ['heard', 'reply']}

# Whisper sometimes invents subtitle boilerplate when it hears silence
WHISPER_JUNK = re.compile(r'subtitle|thanks for watching|subscribe|altyaz|abone ol|izlediğiniz için|'
                          r'teşekkürler\.?$|^\W*$|\[.*\]|\(.*(music|müzik).*\)', re.I)


class Brain:
    """The agent: persona rules plus a short memory. Switching models only touches _ask."""

    def __init__(self, http: ClientSession):
        self.http = http
        self.model = env('GEMINI_MODEL')
        self.history: list[dict] = []
        self.last = 0.0
        # how to switch thinking off depends on the model; use the first one it accepts
        self.thinking = [{'thinkingLevel': 'minimal'}, {'thinkingBudget': 0}, None]

    async def pick_model(self):
        """Without GEMINI_MODEL, picks the newest Gemini Flash-Lite (or Flash) model for speed."""
        if self.model or not GEMINI_KEY:
            return
        url = 'https://generativelanguage.googleapis.com/v1beta/models?pageSize=200'
        async with self.http.get(url, headers={'x-goog-api-key': GEMINI_KEY}) as r:
            data = await r.json()
        candidates = []
        for m in data.get('models', []):
            name = m['name'].split('/', 1)[1]
            if 'generateContent' not in m.get('supportedGenerationMethods', []):
                continue
            match = re.fullmatch(r'gemini-(\d+(?:\.\d+)?)-flash(-lite)?', name)
            if match:
                candidates.append((match.group(2) is not None, float(match.group(1)), name))
        if not candidates:
            raise RuntimeError('no suitable Gemini Flash model found')
        self.model = max(candidates)[2]
        log.info('brain model: %s', self.model)

    async def _ask(self, contents: list[dict], system: str = PERSONA, schema: dict | None = None) -> str | None:
        """Returns Gemini's text, or None if the safety filter blocked the answer."""
        if not GEMINI_KEY:
            raise RuntimeError('GEMINI_API_KEY is not set')
        await self.pick_model()
        config = {'temperature': 0.8, 'maxOutputTokens': 600}
        if schema:
            config |= {'responseMimeType': 'application/json', 'responseSchema': schema}
        body = {
            'systemInstruction': {'parts': [{'text': system}]},
            'contents': contents,
            'generationConfig': config,
            'safetySettings': [{'category': c, 'threshold': 'BLOCK_LOW_AND_ABOVE'} for c in (
                'HARM_CATEGORY_HARASSMENT', 'HARM_CATEGORY_HATE_SPEECH',
                'HARM_CATEGORY_SEXUALLY_EXPLICIT', 'HARM_CATEGORY_DANGEROUS_CONTENT')],
        }
        if self.thinking[0] is not None:
            config['thinkingConfig'] = self.thinking[0]           # no thinking: answer fast
        url = f'https://generativelanguage.googleapis.com/v1beta/models/{self.model}:generateContent'
        async with self.http.post(url, json=body, headers={'x-goog-api-key': GEMINI_KEY},
                                  timeout=ClientTimeout(total=20)) as r:
            data = await r.json()
            if r.status == 400 and len(self.thinking) > 1:      # model rejects this setting: try the next one
                log.info('thinking setting %s not accepted', self.thinking.pop(0))
                return await self._ask(contents, system, schema)
            if r.status != 200:
                raise RuntimeError(f'Gemini {r.status}: {json.dumps(data)[:300]}')
        candidate = (data.get('candidates') or [{}])[0]
        parts = candidate.get('content', {}).get('parts', [])
        text = ''.join(p.get('text', '') for p in parts).strip()
        if not text:                                           # blocked by the safety filter
            log.info('empty answer (finish reason %s)', candidate.get('finishReason'))
            return None
        return text

    def _refresh(self):
        if time.time() - self.last > MEMORY_MINUTES * 60:
            self.history = []

    def _remember(self, question: str, answer: str):
        """Only text goes into memory, never audio."""
        self.history = (self.history + [{'role': 'user', 'parts': [{'text': question}]},
                                        {'role': 'model', 'parts': [{'text': answer}]}])[-2 * MEMORY_TURNS:]
        self.last = time.time()

    async def answer(self, question: str) -> str:
        self._refresh()
        text = await self._ask(self.history + [{'role': 'user', 'parts': [{'text': question}]}])
        reply = clean(text) if text else L['blocked']
        self._remember(question, reply)
        return reply

    async def listen(self, pcm: bytes) -> tuple[str, str]:
        """Gives the audio to Gemini: (what it heard, the reply). 'heard' is empty if there was no speech."""
        self._refresh()
        audio = {'role': 'user', 'parts': [{'inlineData': {'mimeType': 'audio/wav',
                                                           'data': base64.b64encode(wav(pcm)).decode()}}]}
        text = await self._ask(self.history + [audio], PERSONA + '\n\n' + AUDIO_RULE, SCHEMA)
        if text is None:
            return '', L['blocked']
        try:
            data = json.loads(text)
        except ValueError:
            raise RuntimeError(f'Gemini did not return JSON ({len(text)} characters)')
        heard, reply = (data.get('heard') or '').strip(), clean(data.get('reply') or '')
        if not heard or not reply:
            return heard, L['didnt_hear']
        self._remember(heard, reply)
        return heard, reply


def clean(text: str) -> str:
    """Removes emoji, markup and formatting leftovers from text that will be spoken."""
    text = re.sub(r'[*_#`>\[\]]', '', text)
    text = re.sub(r'[\U0001F000-\U0001FAFF☀-➿]', '', text)
    return re.sub(r'\s+', ' ', text).strip()


def wav(pcm: bytes) -> bytes:
    b = io.BytesIO()
    with wave.open(b, 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(16000); w.writeframes(pcm)
    return b.getvalue()


async def transcribe(http: ClientSession, pcm: bytes) -> str:
    """LISTENER=whisper: speech to text on a local whisper.cpp server."""
    form = FormData()
    form.add_field('file', wav(pcm), filename='poo.wav', content_type='audio/wav')
    form.add_field('response_format', 'json')
    form.add_field('temperature', '0')
    form.add_field('language', LANG)
    async with http.post(WHISPER_URL, data=form, timeout=ClientTimeout(total=15, sock_connect=3)) as r:
        data = await r.json(content_type=None)
    text = (data.get('text') or '').strip()
    return '' if WHISPER_JUNK.search(text) else text


async def speak(http: ClientSession, text: str, write):
    """ElevenLabs stream: calls write(chunk) with raw PCM as it arrives. Returns the first-chunk delay (ms)."""
    url = f'https://api.elevenlabs.io/v1/text-to-speech/{VOICE}/stream?output_format=pcm_16000'
    t0, first = time.time(), None
    async with http.post(url, headers={'xi-api-key': ELEVEN_KEY},
                         json={'text': text, 'model_id': TTS_MODEL, 'language_code': LANG}) as r:
        if r.status != 200:
            raise RuntimeError(f'ElevenLabs {r.status}: {(await r.text())[:300]}')
        carry = b''
        async for chunk in r.content.iter_chunked(4096):
            if first is None:
                first = int((time.time() - t0) * 1000)
            chunk = carry + chunk
            cut = len(chunk) & ~1                               # cut on a sample boundary
            carry = chunk[cut:]
            await write(chunk[:cut])
    return first


def authorized(req: web.Request) -> bool:
    key = req.headers.get('X-Poo-Key') or req.headers.get('X-Poo-Anahtar')   # old firmware sends the latter
    return bool(POO_KEY) and key == POO_KEY


def save(record: dict):
    if not LOG_CONVERSATIONS:
        return
    os.makedirs(DATA_DIR, exist_ok=True)
    with open(os.path.join(DATA_DIR, 'conversations.jsonl'), 'a', encoding='utf-8') as f:
        f.write(json.dumps(record, ensure_ascii=False) + '\n')


async def talk(req: web.Request):
    if not authorized(req):
        return web.Response(status=403, text='wrong key\n')
    app = req.app
    pcm = await req.read()
    t0 = time.time()
    record = {'time': time.strftime('%Y-%m-%d %H:%M:%S'), 'audio_s': round(len(pcm) / 32000, 1), 'listener': LISTENER}
    last_play = (req.headers.get('X-Poo-Last-Play') or req.headers.get('X-Poo-Son') or '-')[:120]
    if last_play != '-':                                        # how Poo's previous playback went (gaps?)
        record['last_play'] = last_play
        log.info('last play: %s', last_play)
    try:
        if LISTENER == 'whisper':
            heard = await transcribe(app['http'], pcm)
            record['heard'], record['stt_ms'] = heard, int((time.time() - t0) * 1000)
            t1 = time.time()
            reply = await app['brain'].answer(heard) if heard else L['didnt_hear']
        else:
            t1 = t0
            heard, reply = await app['brain'].listen(pcm)
            record['heard'] = heard
        record['reply'], record['brain_ms'] = reply, int((time.time() - t1) * 1000)
    except Exception as e:                                      # never crash: Poo should always say something
        log.exception('talk')
        record['error'] = str(e)[:300]
        heard, reply = record.get('heard', ''), L['trouble']
    resp = web.StreamResponse(headers={
        'Content-Type': 'audio/L16; rate=16000; channels=1',
        'X-Poo-Heard': urllib.parse.quote(heard[:200]), 'X-Poo-Reply': urllib.parse.quote(reply[:200])})
    await resp.prepare(req)
    t2 = time.time()
    try:
        record['tts_first_ms'] = await speak(app['http'], reply, resp.write)
    except Exception as e:
        log.exception('speak')
        record['error'] = str(e)[:300]
    record['total_ms'] = int((time.time() - t0) * 1000)
    record['first_audio_ms'] = int((t2 - t0) * 1000) + (record.get('tts_first_ms') or 0)
    save(record)
    if LOG_CONVERSATIONS:                                       # the kid's words stay out of logs unless asked for
        log.info('heard=%r reply=%r first_audio=%sms', heard, reply, record['first_audio_ms'])
    else:
        log.info('heard %d chars, replied %d chars, first_audio=%sms', len(heard), len(reply), record['first_audio_ms'])
    await resp.write_eof()
    return resp


async def ask(req: web.Request):
    """For testing: GET /ask?q=... (with the X-Poo-Key header) returns the agent's text answer."""
    if not authorized(req):
        return web.Response(status=403, text='wrong key\n')
    t0 = time.time()
    reply = await req.app['brain'].answer(req.query.get('q', ''))
    return web.json_response({'reply': reply, 'ms': int((time.time() - t0) * 1000), 'model': req.app['brain'].model})


async def status(req: web.Request):
    if not authorized(req):                                     # the server may be reachable from the internet
        return web.Response(status=403, text='wrong key\n')
    return web.json_response({'key': bool(POO_KEY), 'elevenlabs': bool(ELEVEN_KEY), 'gemini': bool(GEMINI_KEY),
                              'model': req.app['brain'].model, 'lang': LANG, 'voice': VOICE, 'tts_model': TTS_MODEL,
                              'listener': LISTENER, 'whisper': WHISPER_URL if LISTENER == 'whisper' else None})


async def startup(app):
    app['http'] = ClientSession(timeout=ClientTimeout(total=60))
    app['brain'] = Brain(app['http'])
    if LISTENER == 'whisper':
        try:                                                    # warm Whisper up (the first request is slow)
            await transcribe(app['http'], b'\0\0' * 8000)
            log.info('whisper ready')
        except Exception as e:
            log.warning('could not warm up whisper: %s', e)
    try:
        await app['brain'].pick_model()
    except Exception as e:
        log.warning('could not pick a model: %s', e)


async def cleanup(app):
    await app['http'].close()


def make_app():
    app = web.Application(client_max_size=4 * 1024 * 1024)
    app.add_routes([web.post('/talk', talk), web.get('/ask', ask), web.get('/status', status),
                    # names used by the first (Turkish) firmware
                    web.post('/konus', talk), web.get('/sor', ask), web.get('/durum', status)])
    app.on_startup.append(startup)
    app.on_cleanup.append(cleanup)
    return app


if __name__ == '__main__':
    logging.basicConfig(level=logging.INFO, format='%(asctime)s %(levelname)s %(message)s')
    log.info('Poo speaks %s, listener %s', L['name'], LISTENER)
    web.run_app(make_app(), port=int(env('PORT', '8790')))
