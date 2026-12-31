#!/usr/bin/env python3
"""O-48: the Olympics announcer's clips.

Makes sound/oly/announcer/<lang>/<phrase>.wav (22050 Hz, mono, 16 bit) with
macOS `say` and `afconvert`, under misc/olympics/announcer/ (the clips are
kept in the repository: Linux has no `say`); build_stadium.sh packs them into
oly_stadium.pk3. The game sends the phrase names ("olyann ..." in
g_gametype_olympics.c, OLY_Announce); an event's title is "ev_<name>", for
every event in the code/game/g_oly_ev_*.c tables.

  misc/olympics/announcer/gen_announcer.py            all languages
  misc/olympics/announcer/gen_announcer.py en         one language
  misc/olympics/announcer/gen_announcer.py --check    no `say`: every phrase
      the game sends, and every event, has an English clip (check.sh)

Voices: EN_VOICE (default Daniel, en-GB) and ES_VOICE (default Mónica, es-ES),
at SAY_RATE words a minute (default 190: a little brisker than `say`'s
default, so the clips stay short and the countdown snappy).
A language without a phrase (a new event with no Spanish title yet) has no
clip for it: the cgame falls back to the English one.
"""
import array
import os
import re
import subprocess
import sys
import tempfile
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
OUT = os.path.join(HERE, "sound", "oly", "announcer")
RATE = 22050

# phrase -> text, per language. Keep them short: they queue one after another.
PHRASES = {
    "en": {
        "next_event": "Next event:",
        "practice": "Practice round.",
        "three": "Three.",
        "two": "Two.",
        "one": "One.",
        "go": "Go!",
        "get_ready": "Get ready.",
        "next_heat": "Next heat.",
        "final_heat": "Final heat.",
        "last_standing": "Last one standing!",
        "thirty_seconds": "Thirty seconds left.",
        "ten_seconds": "Ten seconds left.",
        "time_up": "Time's up!",
        "platform_shrinks": "The platform is shrinking!",
        "new_pb": "New personal best!",
        "new_record": "New server record!",
        "foul": "Foul! No mark.",
        "eliminated": "You're out!",
        "results": "Here are the results.",
        "final_results": "The final results.",
        "gold_medal": "Gold medal!",
        "silver_medal": "Silver medal!",
        "bronze_medal": "Bronze medal!",
        "you_win": "You win!",
        "no_marks": "No valid marks.",
    },
    "es": {
        "next_event": "Siguiente prueba:",
        "practice": "Ronda de práctica.",
        "three": "Tres.",
        "two": "Dos.",
        "one": "Uno.",
        "go": "¡Ya!",
        "get_ready": "Preparados.",
        "next_heat": "Siguiente serie.",
        "final_heat": "Última serie.",
        "last_standing": "¡Gana el último en pie!",
        "thirty_seconds": "Quedan treinta segundos.",
        "ten_seconds": "Quedan diez segundos.",
        "time_up": "¡Tiempo!",
        "platform_shrinks": "¡La plataforma se encoge!",
        "new_pb": "¡Nueva marca personal!",
        "new_record": "¡Nuevo récord del servidor!",
        "foul": "¡Nulo! Sin marca.",
        "eliminated": "¡Eliminado!",
        "results": "Los resultados.",
        "final_results": "Resultados finales.",
        "gold_medal": "¡Medalla de oro!",
        "silver_medal": "¡Medalla de plata!",
        "bronze_medal": "¡Medalla de bronce!",
        "you_win": "¡Has ganado!",
        "no_marks": "Ninguna marca válida.",
    },
}

# Event titles as spoken, where the table's title does not read well aloud
# (English), and every title in Spanish. An event missing here in Spanish
# falls back to the English clip.
EVENT_SPOKEN = {
    "en": {
        "hurdles": "One hundred metre hurdles",
        "run": "Two hundred metre run",
        "iceline": "One hundred metres on ice",
        "tunnelbfg": "B F G tunnel race",
        "bfgtube": "B F G tube race",
        "pcheight": "Plasma climb: height",
        "pctime": "Plasma climb: time",
        "pcledges": "Plasma climb: ledges",
        "lgtrack": "Lightning gun tracking",
        "stackwall": "Rocket stack: wall",
        "stackramp": "Rocket stack: ramp",
    },
    "es": {
        "longjump": "Salto de longitud",
        "strafe": "Velocidad de strafe",
        "rjhigh": "Salto de altura con cohete",
        "strafejump": "Salto con strafe",
        "padjump": "Salto de longitud con impulsor",
        "circlejump": "Salto en círculo",
        "rampjump": "Salto de rampa",
        "trampoline": "Camas elásticas",
        "drop": "Caída controlada",
        "timetrial": "Contrarreloj",
        "sprint": "Final de velocidad",
        "platforms": "Plataformas de colores",
        "hurdles": "Cien metros vallas",
        "run": "Doscientos metros",
        "bhopcurve": "Curva de bunny hop",
        "slalom": "Eslalon",
        "obstacles": "Carrera de obstáculos",
        "iceline": "Cien metros sobre hielo",
        "icecircuit": "Circuito de hielo",
        "slidelap": "Vuelta deslizante",
        "bobsleigh": "Bobsleigh",
        "icefall": "Plataforma de hielo",
        "rjlong": "Salto de longitud con cohete",
        "rjdouble": "Doble salto con cohete",
        "pcheight": "Escalada con plasma: altura",
        "pctime": "Escalada con plasma: tiempo",
        "pcledges": "Escalada con plasma: cornisas",
        "gjlong": "Salto de longitud con granada",
        "gjplatform": "Plataformas con granada",
        "rpcombo": "Cohete y plasma",
        "rjtunnel": "Túnel con cohete",
        "tunnelplasma": "Carrera del túnel con plasma",
        "tunnelrocket": "Carrera del túnel con cohete",
        "tunnelbfg": "Carrera del túnel con be efe ge",
        "bfgtube": "Tubo con be efe ge",
        "halfpipe": "Medio tubo",
        "flickrail": "Flick con railgun",
        "runrail": "Correr y railgun",
        "skeet": "Tiro al plato",
        "lgtrack": "Seguimiento con rayo",
        "rocketmove": "Blanco móvil",
        "raildist": "Railgun de larga distancia",
        "flyingtarget": "Blanco volador",
        "pentathlon": "Pentatlón",
        "relay": "Relevos",
        "teamtrial": "Contrarreloj por equipos",
        "stackwall": "Cohetes apilados: muro",
        "stackramp": "Cohetes apilados: rampa",
    },
}

RATE_WPM = os.environ.get("SAY_RATE", "190")
VOICES = {
    "en": os.environ.get("EN_VOICE", "Daniel"),
    "es": os.environ.get("ES_VOICE", "Mónica"),
}


def events():
    """(name, title) of every event in the family tables, in table order."""
    out = []
    for fam in ("jump", "course", "arena", "weapon", "aim", "team"):
        path = os.path.join(ROOT, "code", "game", "g_oly_ev_%s.c" % fam)
        src = open(path, encoding="utf-8").read()
        m = re.search(r"const olyEvent_t olyEvents\w+\[\] = \{(.*?)OLY_EVENTS_END", src, re.S)
        if not m:
            continue
        for ev in re.finditer(r'\.name = "([a-z0-9]+)".*?\.title = "([^"]*)"', m.group(1), re.S):
            out.append((ev.group(1), ev.group(2)))
    return out


def game_phrases():
    """The fixed phrases g_gametype_olympics.c sends (string literals given to OLY_Announce)."""
    src = open(os.path.join(ROOT, "code", "game", "g_gametype_olympics.c"), encoding="utf-8").read()
    found = set()
    for call in re.finditer(r"OLY_Announce\((.*?)\);", src, re.S):
        for lit in re.findall(r'"([^"]*)"', call.group(1)):
            for tok in lit.split():
                if "%" not in tok and not tok.startswith("olyann"):
                    found.add(tok)
    return found


def clips(lang):
    """phrase -> text to speak for one language."""
    out = dict(PHRASES.get(lang, {}))
    spoken = EVENT_SPOKEN.get(lang, {})
    for name, title in events():
        if name in spoken:
            out["ev_" + name] = spoken[name]
        elif lang == "en":
            out["ev_" + name] = title
    return out


def trim(samples, threshold=300, pad=RATE * 40 // 1000):
    """Cut the quiet ends `say` leaves, keeping 40 ms either side."""
    n = len(samples)
    start = next((i for i in range(n) if abs(samples[i]) > threshold), 0)
    end = next((i for i in range(n - 1, -1, -1) if abs(samples[i]) > threshold), n - 1)
    return samples[max(0, start - pad):min(n, end + 1 + pad)]


def make(lang, phrase, text, tmp):
    aiff = os.path.join(tmp, "say.aiff")
    raw = os.path.join(tmp, "say.wav")
    subprocess.run(["say", "-v", VOICES[lang], "-r", RATE_WPM, "-o", aiff, text], check=True)
    subprocess.run(["afconvert", "-f", "WAVE", "-d", "LEI16@%d" % RATE, "-c", "1", aiff, raw], check=True,
                   stdout=subprocess.DEVNULL)
    with wave.open(raw, "rb") as w:
        assert w.getnchannels() == 1 and w.getsampwidth() == 2 and w.getframerate() == RATE, raw
        samples = array.array("h", w.readframes(w.getnframes()))
    if sys.byteorder != "little":
        samples.byteswap()
    samples = trim(samples)
    if sys.byteorder != "little":
        samples.byteswap()
    os.makedirs(os.path.join(OUT, lang), exist_ok=True)
    # a plain 44 byte header (afconvert adds a filler chunk the cgame need not skip)
    with wave.open(os.path.join(OUT, lang, phrase + ".wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(samples.tobytes())


def check():
    bad = []
    names = [n for n, _ in events()]
    want = set(game_phrases()) | {"ev_" + n for n in names}
    unknown = set(game_phrases()) - set(PHRASES["en"])
    for tok in sorted(unknown):
        bad.append("the game sends \"%s\", which has no English text here (PHRASES)" % tok)
    for tok in sorted(want):
        if not os.path.isfile(os.path.join(OUT, "en", tok + ".wav")):
            bad.append("no clip en/%s.wav (run gen_announcer.py on a Mac)" % tok)
    for line in bad:
        print("announcer: " + line)
    total = sum(os.path.getsize(os.path.join(d, f)) for d, _, fs in os.walk(OUT) for f in fs)
    langs = sorted(os.listdir(OUT)) if os.path.isdir(OUT) else []
    print("announcer: %d phrases, %d events, languages %s, %d KB of clips" %
          (len(PHRASES["en"]), len(names), " ".join(langs), total // 1024))
    return not bad


def main(argv):
    if argv[1:] == ["--check"]:
        return 0 if check() else 1
    langs = argv[1:] or sorted(PHRASES)
    with tempfile.TemporaryDirectory() as tmp:
        for lang in langs:
            todo = clips(lang)
            for phrase, text in sorted(todo.items()):
                make(lang, phrase, text, tmp)
            print("%s: %d clips (voice %s)" % (lang, len(todo), VOICES[lang]))
    return 0 if check() else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
