#!/usr/bin/env python3
"""Pack the built-in orchestra from VSCO 2: Community Edition (Versilian Studios, CC0).

usage: make-orchestra.py <folder with the VSCO 2 CE recordings> <output folder> [--check]

Each instrument becomes one AAC file with every note in a row, and orchestra.json says where each note
starts, how it is tuned and which part can be held. Needs ffmpeg and macOS afconvert.
"""
import array, json, math, multiprocessing, os, re, subprocess, sys, tempfile, wave

RATE, STEPS = 48000, {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}


def named(octaves):
    """The pitch in a file name. These libraries count octaves one lower than most."""
    def pitch(path):
        note, sharp, octave = re.findall(r"_([A-G])(#?)(-?\d)[_.]", os.path.basename(path))[0]
        return STEPS[note] + bool(sharp) + 12 * (int(octave) + 1 + octaves)
    return pitch


def piano(path):
    return 21 + int(path.rsplit("_", 1)[1][:3]) * 2


# name: folder pattern, pitch, layers from soft to loud, seconds kept, held or struck
INSTRUMENTS = {
    "piano": (r"Keys/Upright Piano/Player_dyn([13])_rr1_0(?:04|06|08|10|12|14|16|18|20|22|24|26|28|30|32|34|36|38|40)\.wav", piano, 6.5, False),
    "strings": (r"Strings/Violin Section/susVib/.*_v(\d)\.wav", named(1), 5.5, True),
    "violas": (r"Strings/Viola Section/susvib/.*_(?:C2|D2|E2|G2|B2|D3|F3|A3)_v(\d)_1\.wav", named(1), 5.5, True),
    "tremolo": (r"Strings/Violin Section/Trem/.*_v(\d)\.wav", named(1), 5, True),
    "lowtremolo": (r"Strings/Cello Section/trem/.*_v(\d)_1\.wav", named(1), 5, True),
    "cello": (r"Strings/Cello Section/susvib/.*_v(\d)_1\.wav", named(1), 5.5, True),
    "bass": (r"Strings/Solo Contrabass/SusVib/.*_(?:E0|G0|A#0|C#?1|E1|F#1|A1|C#2)_v(\d)_rr1\.wav", named(1), 5.5, True),
    "pluck": (r"Strings/Violin Section/Pizz/.*_v(\d)_rr1\.wav", named(1), 1.6, False),
    "lowpluck": (r"Strings/Cello Section/pizzT/.*_v(\d)_RR1\.wav", named(1), 2.2, False),
    "harp": (r"Strings/Harp/KSHarp_.*_()[mpf]+\.wav", named(0), 5, False),
    "flute": (r"Woodwinds/Flute/susvib/.*_v(\d)_1\.wav", named(1), 5.5, True),
    "clarinet": (r"Woodwinds/Clarinet/susLong/.*_v([13])_rr1_sum\.wav", named(1), 5.5, True),
    "oboe": (r"Woodwinds/Oboe/Vib/.*_v(\d)_Main\.wav", named(1), 5, True),
    "horn": (r"Brass/F Horn/sus/.*_v([13])_1\.wav", named(1), 5.5, True),
    "marimba": (r"Percussion/Marimba/.*_(loud)_01\.wav", named(1), 3, False),
    "bells": (r"Percussion/Glock/glock_(medium)_.*\.wav", named(1), 3.5, False),
    "timpani": (r"Percussion/Timpani/Timpani\d_Hit_v(\d)_rr1_Sum\.wav", None, 4, False),
    "drum": (r"Percussion/BDrumNewhit_v([2-6])_rr1_Sum\.wav", None, 3, False),
}


def decode(path):
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-ac", "2", "-ar", str(RATE), "-f", "s16le", "-"],
                         check=True, capture_output=True).stdout
    return array.array("h", raw)


def strength(mono, hz, rate):
    step, re_, im = 2 * math.pi * hz / rate, 0.0, 0.0
    n = len(mono)
    for i, v in enumerate(mono):
        w = v * (0.5 - 0.5 * math.cos(2 * math.pi * i / n))
        re_ += w * math.cos(step * i)
        im += w * math.sin(step * i)
    return math.hypot(re_, im) / n


def hertz(pitch):
    return 440 * 2 ** ((pitch - 69) / 12)


def prepare(job):
    name, path, pitch, layer, keep, held = job
    pcm = decode(path)
    n = len(pcm) // 2
    block = RATE // 200
    level = [max(1, max(abs(v) for v in pcm[i * 2:(i + block) * 2:3])) for i in range(0, n - block, block)]
    peak = max(level)
    onset = next(i for i, v in enumerate(level) if v > peak * (0.03 if held else 0.02)) * block
    start = max(0, onset - RATE // 200)
    frames = min(n - start, int(keep * RATE))
    # A held note ends where the player lets go.
    if held:
        steady = sorted(level[len(level) // 4:len(level) // 2])[len(level) // 8]
        last = max(i for i, v in enumerate(level) if v > steady * 0.45) * block
        frames = min(frames, last - start - RATE // 8)
    body = pcm[start * 2:(start + frames) * 2]
    # Tune by looking around the written pitch.
    small = [(body[i] + body[i + 1]) / 2 for i in range(0, len(body) - 1, 6)]  # 16 kHz
    probe = small[int(0.25 * RATE / 3):int(1.0 * RATE / 3)] if len(small) > RATE / 3 else small[len(small) // 8:len(small) // 2]
    if pitch is None and name == "timpani":
        pitch = max(range(38, 60), key=lambda p: strength(probe[::2], hertz(p), RATE / 6))
    note = 36 if pitch is None else pitch
    cents = 0
    if pitch is not None:
        for width, step in ((60, 12), (10, 3)):
            cents = max((cents + c for c in range(-width, width + 1, step)), key=lambda c: strength(probe, hertz(note + c / 100), RATE / 3))
    octave = [round(strength(probe, hertz(note + 12 * o + cents / 100), RATE / 3)) for o in (-1, 0, 1)] if pitch is not None else []
    # Every note is packed equally loud. The player decides how loud it is heard.
    part = body[int(0.4 * RATE) * 2:int(3 * RATE) * 2] if held else body[:int(0.35 * RATE) * 2]
    rms = math.sqrt(sum(v * v for v in part[::5]) / max(1, len(part[::5])))
    top = max(abs(v) for v in body)
    gain = min((2600 if held else 3600) / max(1, rms), 30000 / max(1, top))
    fade = int((0.05 if held else 0.35) * RATE)
    for i in range(frames):
        g = gain * min(1, i / 48, (frames - 1 - i) / fade)
        body[2 * i] = int(body[2 * i] * g)
        body[2 * i + 1] = int(body[2 * i + 1] * g)
    return {"name": name, "pitch": round(note + cents / 100, 2), "layer": layer, "frames": frames, "octave": octave,
            "file": os.path.basename(path), "pcm": body.tobytes()}


def main(source, output, check):
    paths = [os.path.relpath(os.path.join(folder, f), source) for folder, _, files in os.walk(source) for f in files]
    jobs = []
    for name, (pattern, pitch, keep, held) in INSTRUMENTS.items():
        for path in sorted(p for p in paths if re.fullmatch(pattern, p)):
            layer = re.fullmatch(pattern, path).group(1)
            jobs.append((name, os.path.join(source, path), pitch and pitch(path), layer, keep, held))
    with multiprocessing.Pool(max(1, os.cpu_count() - 1)) as pool:
        notes = pool.map(prepare, jobs, chunksize=4)
    os.makedirs(output, exist_ok=True)
    index = {}
    for name, (_, _, _, held) in INSTRUMENTS.items():
        mine = [n for n in notes if n["name"] == name]
        layers = sorted({n["layer"] for n in mine})
        gap, sound, places = bytes(RATE // 20 * 4), b"", []
        for n in sorted(mine, key=lambda n: (n["layer"], n["pitch"])):
            places.append([n["pitch"], layers.index(n["layer"]), len(sound) // 4 + 0, n["frames"]])
            sound += n["pcm"] + gap
            if check:
                print(f'{name:11} {n["file"]:44} {n["pitch"]:6} layer {n["layer"]} {n["frames"] / RATE:4.1f}s {n["octave"]}')
        with tempfile.NamedTemporaryFile(suffix=".wav") as raw:
            with wave.open(raw.name, "wb") as w:
                w.setparams((2, 2, RATE, 0, "NONE", ""))
                w.writeframes(sound)
            subprocess.run(["afconvert", "-f", "m4af", "-d", "aac", "-b", "80000", "-q", "127", raw.name, os.path.join(output, name + ".m4a")], check=True)
        index[name] = {"held": held, "layers": len(layers), "notes": places}
    with open(os.path.join(output, "orchestra.json"), "w") as f:
        json.dump(index, f, separators=(",", ":"))
    total = sum(os.path.getsize(os.path.join(output, f)) for f in os.listdir(output))
    print(f"{len(notes)} notes, {total / 1048576:.1f} MB")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2], "--check" in sys.argv)
