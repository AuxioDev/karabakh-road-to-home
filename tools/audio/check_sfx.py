"""Проверка data/audio/sfx после gen_sfx.py. Код возврата 1 при любой ошибке.

    python -I tools/audio/check_sfx.py [папка записей]

Без папки нарезанные файлы не сверяются с генератором. Проверяет формат и уровни. Характер звука скрипт не оценивает: нужны уши.
"""
import os
import sys
import wave

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))   # под python -I
from gen_sfx import OUT, PEAK, SR, render_all

EXPECTED = (["player_shot_%d" % i for i in (1, 2, 3)] + ["enemy_shot_%d" % i for i in (1, 2, 3)]
            + ["bullet_whiz_%d" % i for i in (1, 2, 3)] + ["impact_dirt_%d" % i for i in (1, 2, 3)]
            + ["step_dirt_%d" % i for i in (1, 2, 3, 4)] + ["reload", "dry_fire"]
            + ["player_hurt_%d" % i for i in (1, 2)] + ["body_fall", "wind_loop"])
fails = []


def need(ok, msg):
    if not ok:
        fails.append(msg)


def db(v):
    return 20 * np.log10(max(v, 1e-9))


def centroid(x):
    p = np.abs(np.fft.rfft(x)) ** 2
    return (np.fft.rfftfreq(len(x), 1 / SR) * p).sum() / p.sum()


def mix(shots):
    out = np.zeros(int(SR * .1) * len(shots) + max(map(len, shots)))
    for k, x in enumerate(shots):
        out[int(SR * .1) * k:][:len(x)] += x
    return np.abs(out).max()


src = sys.argv[1] if len(sys.argv) > 1 else None
fresh, data = render_all(src), {}
if src:
    need(sorted(f[:-4] for f in fresh) == sorted(EXPECTED), "generator names differ from the list")
else:
    print("no recordings folder: cut files are not compared with the generator")
print("%-16s %6s %6s %7s %7s %9s %7s" % ("file", "s", "peak", "dBFS", "rms dB", "DC", "cent Hz"))
for name in EXPECTED:
    path = os.path.join(OUT, name + ".wav")
    if not os.path.exists(path):
        need(False, name + ": missing")
        continue
    with wave.open(path) as w:
        need((w.getnchannels(), w.getsampwidth(), w.getframerate()) == (1, 2, SR), name + ": format")
        pcm = np.frombuffer(w.readframes(w.getnframes()), "<i2")
    need(name + ".wav" not in fresh or np.array_equal(pcm, fresh[name + ".wav"]), name + ": differs from a fresh render")
    x = data[name] = pcm / 32768.0
    peak, dc = np.abs(x).max(), x.mean()
    base = name.rstrip("_1234")
    need(peak < .9 and abs(peak - PEAK[base]) < .002, name + ": peak %.3f" % peak)
    need(abs(dc) < 2e-4, name + ": DC %.5f" % dc)
    if name != "wind_loop":
        need(max(abs(x[0]), abs(x[-1])) < .001, name + ": edges")
    print("%-16s %6.2f %6.3f %7.1f %7.1f %9.6f %7.0f"
          % (name, len(x) / SR, peak, db(peak), db(x.std()), dc, centroid(x)))

if len(data) == len(EXPECTED):
    need(abs(len(data["reload"]) / SR - 2.4) < .001, "reload is not 2.4 s")
    w = data["wind_loop"]
    need(10 <= len(w) / SR <= 15, "wind length")
    step = np.abs(np.diff(w))
    seam = abs(w[0] - w[-1])
    # Стык: и скачок, и излом не больше обычных внутри файла, уровень по краям близкий.
    kink = np.abs(np.diff(np.r_[w[-2:], w[:2]], 2)).max()
    need(seam <= np.percentile(step, 99.9), "wind seam step")
    need(kink <= np.abs(np.diff(w, 2)).max(), "wind seam kink")
    h = SR // 2
    lvl = abs(db(w[:h].std()) - db(w[-h:].std()))
    need(lvl < 6, "wind seam level")
    print("wind seam step %.5f (max inside %.5f), kink %.5f, level gap %.1f dB" % (seam, step.max(), kink, lvl))

    for base, n in (("player_shot", 3), ("enemy_shot", 3), ("bullet_whiz", 3),
                    ("impact_dirt", 3), ("step_dirt", 4), ("player_hurt", 2)):
        worst = 0
        for a in range(1, n + 1):
            for b in range(a + 1, n + 1):
                p, q = data["%s_%d" % (base, a)], data["%s_%d" % (base, b)]
                m = min(len(p), len(q))
                worst = max(worst, abs((p[:m] * q[:m]).sum()) / np.sqrt((p[:m] ** 2).sum() * (q[:m] ** 2).sum()))
        need(worst < .95, base + ": variants too alike")
        print("%-12s max variant correlation %.2f" % (base, worst))

    P = [data["player_shot_%d" % i] for i in (1, 2, 3)]
    E = [data["enemy_shot_%d" % i] for i in (1, 2, 3)]
    need(max(map(centroid, E)) < min(map(centroid, P)), "enemy shot not duller than player shot")
    rot = mix([P[k % 3] for k in range(10)])
    same = max(mix([p] * 10) for p in P)
    need(max(rot, same) < 1, "10-shot burst clips")
    print("10 shots at 0.1 s: rotated %.3f (%.1f dBFS), same file %.3f" % (rot, db(rot), same))
    # Справка: наша очередь и три стрелка (каждый раз в 0.4 с, вразнобой), 200 случайных боёв.
    rng = np.random.default_rng(1)
    for vol in (1.0, .6):
        peaks = []
        for _ in range(200):
            buf = np.zeros(SR * 4)
            for k in range(10):
                buf[int(SR * .1 * k):][:len(P[k % 3])] += P[k % 3]
            for e in range(3):
                for at in np.arange(rng.uniform(0, .4), 1.2, .4):
                    x = E[rng.integers(3)]
                    buf[int(SR * at):][:len(x)] += vol * x
            peaks.append(np.abs(buf).max())
        # В игре общая громкость 0.7 (kHeadroom в Audio.cpp).
        need(max(peaks) * .7 < 1 or vol > .6, "firefight clips at 0.7 master")
        print("at 0.7 master: worst %.2f, fights that clip %d of 200" % (max(peaks) * .7, sum(p * .7 >= 1 for p in peaks)))
        print("burst + 3 enemies at volume %.1f: median peak %.2f, worst %.2f"
              % (vol, np.median(peaks), max(peaks)))

for f in fails:
    print("FAIL", f)
print("RESULT:", "FAIL" if fails else "OK, %d files" % len(data))
sys.exit(bool(fails))
