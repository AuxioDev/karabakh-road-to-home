"""Звуки боя (DSN-06): нарезка записей CC0 и синтез остального.

    python -I tools/audio/gen_sfx.py <папка записей>    # все файлы
    python -I tools/audio/gen_sfx.py                    # только синтез, нарезка не трогается
    python -I tools/audio/check_sfx.py [папка записей]  # проверка

Папка записей: ak47.wav, reload.wav, grunts.wav, sand_L1.wav, sand_L2.wav, sand_L3.wav,
sand_R3.wav (16 бит, 44.1 кГц). Источники в data/audio/ASSETS.txt;
OGG переводит в WAV tools/audio/decode.c. Нужен numpy. Записи - чужие данные: -I.

Каждый файл имеет своё зерно (crc32 от имени), поэтому правка одного звука не меняет
остальные. Пики в PEAK - это готовый микс: базовая громкость в игре 1.0.
"""
import os
import sys
import wave
import zlib

import numpy as np

SR = 44100
OUT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "data", "audio", "sfx"))

# Пик файла в долях полной шкалы.
PEAK = {"player_shot": .66, "enemy_shot": .42, "bullet_whiz": .36, "impact_dirt": .28,
        "step_dirt": .20, "reload": .26, "dry_fire": .20, "player_hurt": .48,
        "body_fall": .30, "wind_loop": .14}


class Synth:
    def __init__(self, name, dur):
        self.rng = np.random.default_rng(zlib.crc32(name.encode()))
        self.n = int(round(dur * SR))
        self.t = np.arange(self.n) / SR
        self.x = np.zeros(self.n)

    def noise(self, lo, hi, n=None):
        """Полосовой шум с СКО 1 (фильтр по спектру, поэтому бесшовный по кругу)."""
        n = n or self.n
        y = band(self.rng.standard_normal(n), lo, hi)
        return y / y.std()

    def env(self, at, decay, attack=.0004):
        """Экспонента с момента at (с), мгновенная или мягкая атака."""
        u = self.t - at
        return np.where(u < 0, 0, np.clip(u / attack, 0, 1) * np.exp(-np.maximum(u, 0) / decay))

    def burst(self, at, lo, hi, decay, amp, attack=.0004):
        self.x += amp * self.noise(lo, hi) * self.env(at, decay, attack)

    def hump(self, at, width, lo, hi, amp):
        """Шум с колоколом по времени: ткань, дыхание, шорох."""
        self.x += amp * self.noise(lo, hi) * np.exp(-((self.t - at) / width) ** 2)

    def thump(self, at, f0, f1, decay, amp, sweep=.03):
        """Низкий удар: синус, падающий с f0 до f1."""
        u = np.maximum(self.t - at, 0)
        phase = 2 * np.pi * (f1 * u + (f0 - f1) * sweep * (1 - np.exp(-u / sweep)))
        self.x += amp * np.sin(phase) * self.env(at, decay, .001)

    def metal(self, at, freqs, decay, amp):
        """Стальной щелчок: негармоничные моды и короткий шум удара."""
        u = np.maximum(self.t - at, 0)
        for i, f in enumerate(freqs):
            self.x += amp / (1 + .5 * i) * np.sin(2 * np.pi * f * u) * self.env(at, decay / (1 + .3 * i))
        self.burst(at, 1200, 9000, .004, amp * .6)

    def grains(self, t0, t1, count, lo, hi, amp):
        """Россыпь: комья земли, песок, снаряжение."""
        for at in self.rng.uniform(t0, t1, count):
            fade = 1 - .8 * (at - t0) / (t1 - t0)
            self.burst(at, lo, hi, self.rng.uniform(.001, .005), amp * fade * self.rng.uniform(.3, 1))

    def slap(self, dry, at, cutoff, amp, smear=.03):
        """Отражение от склона: копия, глухая и размазанная по времени."""
        m = int(smear * 5 * SR)
        k = self.rng.standard_normal(m) * np.exp(-np.arange(m) / (smear * SR))
        k /= np.sqrt((k ** 2).sum())
        wet = conv(lowpass(dry, cutoff), k)
        d = int(at * SR)
        self.x[d:] += amp * wet[:self.n - d]


def band(x, lo, hi):
    n = len(x)
    f = np.fft.rfftfreq(n, 1 / SR)
    f[0] = 1e-6
    g = 1 / np.sqrt((1 + (lo / f) ** 6) * (1 + (f / hi) ** 6))
    g[0] = 0
    return np.fft.irfft(np.fft.rfft(x) * g, n)


def conv(x, k):
    m = 1 << (len(x) + len(k)).bit_length()
    return np.fft.irfft(np.fft.rfft(x, m) * np.fft.rfft(k, m), m)[:len(x)]


def lowpass(x, fc):
    """Каузальный (без предзвона) двухполюсный ФНЧ."""
    w = 2 * np.pi * fc / SR
    n = np.arange(min(len(x), int(12 / w) + 8))
    k = n * np.exp(-w * n)
    return conv(x, k / k.sum())


def highpass(x, fc):
    w = 2 * np.pi * fc / SR
    k = np.exp(-w * np.arange(min(len(x), int(12 / w) + 8)))
    return x - conv(x, k / k.sum())


def finish(x, peak, fade_out=.04, fade_in=.0005):
    x = highpass(x, 25)
    a, b = int(fade_in * SR), int(fade_out * SR)
    x[:a] *= np.linspace(0, 1, a)
    x[-b:] *= np.linspace(1, 0, b) ** 2
    w = np.sin(np.pi * np.arange(len(x)) / (len(x) - 1)) ** 2
    x = x - w * x.sum() / w.sum()          # постоянная составляющая без сдвига краёв
    return x / np.abs(x).max() * peak


# ---------------------------------------------------------------- звуки

SRC = None          # папка записей
_cache = {}


def rec(name):
    """Запись целиком: массив (отсчёты, каналы)."""
    if name not in _cache:
        with wave.open(os.path.join(SRC, name + ".wav")) as w:
            if (w.getsampwidth(), w.getframerate()) != (2, SR):
                sys.exit(name + ".wav: нужен 16 бит 44.1 кГц")
            x = np.frombuffer(w.readframes(w.getnframes()), "<i2")
            _cache[name] = x.reshape(-1, w.getnchannels()) / 32768.0
    return _cache[name]


def cut(x, t0, dur, fade=.005):
    y = x[int(t0 * SR):int((t0 + dur) * SR)].copy()
    m = int(fade * SR)
    y[:m] *= np.linspace(0, 1, m)
    y[-m:] *= np.linspace(1, 0, m)
    return y


def put(s, y, at, amp=1.0):
    d = int(at * SR)
    y = y[:s.n - d]
    s.x[d:d + len(y)] += amp * y


def dense(x, k):
    """Мягкое насыщение: запись состоит из одного острого пика, без него она тихая."""
    return np.tanh(k * x / np.abs(x).max())


def ak(ch, onset, tail):
    """Одиночный выстрел из очереди: 80 мс нужного выстрела, дальше хвост последнего
    в очереди (tail), после которого запись чистая. Канал 1 слышит на 1.7 мс раньше."""
    x, pre, n = highpass(rec("ak47")[:, ch], 60), int(.001 * SR), int(2.0 * SR)
    shift = 0 if ch == 0 else .0017
    a = int((onset - shift) * SR) - pre
    b = int((tail - shift) * SR) - pre
    y = x[b:b + n].copy()
    m0, m1 = int(.070 * SR), int(.080 * SR)
    r = np.linspace(0, 1, m1 - m0)
    y[:m0] = x[a:a + m0]
    y[m0:m1] = x[a + m0:a + m1] * (1 - r) + y[m0:m1] * r
    return y


END1, END2 = 1.1038, 6.6568                                              # последние в очередях


def player_shot(name, i):
    s = Synth(name, 1.0)
    ch, onset, tail, sl1, sl2 = [(0, 1.1038, END1, .175, .31), (0, 6.6568, END2, .205, .36),
                                 (1, 5.7482, END2, .15, .275)][i]
    put(s, dense(ak(ch, onset, tail), 4.0), 0)
    # Запись почти пуста уже через 20 мс: синтезированное тело снизу, иначе выстрел слабый.
    s.burst(.003, 110, 1500 - 250 * i, [.034, .042, .030][i], .42)
    s.thump(.002, 175 - 10 * i, [52, 46, 60][i], .045, .50)
    s.x = np.tanh(1.5 * s.x)
    dry = s.x.copy()
    s.slap(dry, sl1, 1300, .20)                                          # склон: запись очень сухая
    s.slap(dry, sl2, 800, .16, .05)
    return finish(s.x, PEAK["player_shot"], .12)


def enemy_shot(name, i):
    s = Synth(name, 2.0)
    gap, top, sl, ch, onset, tail = [(.11, 2200, (.34, .62), 1, 6.0229, END2),
                                     (.15, 1700, (.43, .80), 0, 5.9302, END2),
                                     (.08, 2500, (.28, .55), 1, .9212, END1)][i]
    shot = dense(ak(ch, onset, tail), 3.0)
    put(s, highpass(lowpass(shot, top), 300), 0, 1.0)                    # щелчок пули
    put(s, lowpass(shot, 600), gap, 1.1)                                 # глухой удар выстрела
    s.burst(gap, 60, 420 + 60 * i, .075, .35, .004)
    s.thump(gap, 105 - 8 * i, 44 + 4 * i, .085, .5)
    s.x = np.tanh(1.5 * s.x)
    dry = s.x.copy()
    s.burst(gap + .01, 110, 800, .42, .06, .05)                          # раскат
    for k, at in enumerate(sl):
        s.slap(dry, gap + at, 700 - 220 * k, .34 - .10 * k, .07)
    return finish(s.x, PEAK["enemy_shot"], .4)


def bullet_whiz(name, i):
    dur, f0, f1, at = [(.32, 6500, 1500, .060), (.42, 4200, 900, .085), (.24, 8500, 2600, .040)][i]
    s = Synth(name, dur)
    steps = 12                                                           # свист вниз: доплер
    c = np.linspace(0, dur * .75, steps)
    for k in range(steps):
        fc = f0 * (f1 / f0) ** (k / (steps - 1))
        s.x += s.noise(fc * .8, fc * 1.2) * np.exp(-((s.t - c[k]) / (dur * .07)) ** 2)
    s.x *= np.where(s.t < at, np.exp(-((s.t - at) / (at * .45)) ** 2), np.exp(-(s.t - at) / (dur * .17)))
    if i != 1:
        s.burst(at - .01, 1500, 9000, .0025, 1.2 if i == 2 else .7)      # щелчок пролёта
    return finish(s.x, PEAK["bullet_whiz"])


def impact_dirt(name, i):
    s = Synth(name, .55)
    s.burst(0, 500, 3800 - 600 * i, .008, .7)
    s.burst(.001, 120, 900 + 250 * i, .035 + .01 * i, .8)
    s.thump(0, 150 - 15 * i, 60 + 8 * i, .035, .9)
    s.grains(.05, .40, 14 + 6 * i, 900, 5000, .22)
    return finish(s.x, PEAK["impact_dirt"], .1)


def step_dirt(name, i):
    src = ["sand_L1", "sand_L2", "sand_L3", "sand_R3"][i]
    x = highpass(rec(src).mean(1), 70)[:int(.30 * SR)]
    return finish(dense(x, 2.0), PEAK["step_dirt"], .08)


def reload(name, i):
    """В записи два звука: щелчок магазина (около 0.28 с) и затвор (1.04-1.40 с).
    Раздвинуты по времени под действие в 2.4 с, магазин звучит дважды."""
    s = Synth(name, 2.4)
    x = rec("reload")[:, 0]
    mag, bolt = cut(x, .10, .42, .02), cut(x, 1.02, .536, .005)
    u = np.arange(int(len(mag) / .86)) * .86
    s.hump(.16, .08, 400, 3500, .010)                                    # ткань
    put(s, mag, .34, 2.6)                                                # магазин вышел: удар в 0.52
    s.hump(.82, .12, 400, 2800, .014)                                    # подсумок
    s.hump(1.12, .09, 500, 3500, .014)
    put(s, np.interp(u, np.arange(len(mag)), mag), 1.28, 3.1)            # магазин встал: ниже, 1.49
    s.hump(1.72, .06, 400, 3000, .010)
    put(s, bolt, 1.86)                                                   # затвор: 1.88, 2.04, 2.12
    return finish(s.x, PEAK["reload"], .1)


def dry_fire(name, i):
    s = Synth(name, .16)
    s.metal(.001, [2700, 4100], .005, .8)
    s.metal(.016, [1500, 3200], .009, .4)
    return finish(s.x, PEAK["dry_fire"])


def player_hurt(name, i):
    """Удар в тело и короткий сдавленный стон. Длинные крики из записи не взяты."""
    s = Synth(name, .85)
    s.thump(0, 130 - 25 * i, 48 + 6 * i, .07, 1.3)
    s.burst(0, 60, 380, .05, .8, .002)
    t0, dur = [(6.93, .44), (38.82, .62)][i]
    v = cut(highpass(rec("grunts")[:, 0], 90), t0, dur, .03)
    put(s, lowpass(v / np.abs(v).max(), 4500), .05, .9)
    return finish(s.x, PEAK["player_hurt"], .15)


def body_fall(name, i):
    s = Synth(name, .95)
    s.hump(.06, .05, 300, 2200, .12)                                     # одежда
    s.thump(.11, 120, 58, .04, .7)                                       # колени
    s.burst(.11, 70, 500, .04, .5, .003)
    s.thump(.30, 105, 46, .07, 1.2)                                      # корпус
    s.burst(.30, 60, 450, .07, .9, .003)
    s.metal(.33, [780, 1900, 3100], .015, .08)                           # снаряжение
    s.hump(.42, .07, 500, 3000, .08)
    s.grains(.31, .65, 12, 900, 4000, .15)
    return finish(s.x, PEAK["body_fall"], .2)


def wind_loop(name, i):
    """Синтез: в записи mild wind ниже 200 Гц гул микрофона, выше ровный шум на -51 дБ."""
    s = Synth(name, 12.0)                                                # всё периодично на 12 с

    def lfo(depth):
        y = sum(np.sin(2 * np.pi * k * s.t / 12 + s.rng.uniform(0, 6.28)) / k for k in (1, 2, 3, 5))
        return 1 + depth * y / np.abs(y).max()
    x = s.noise(60, 260) * lfo(.35) + .45 * s.noise(250, 900) * lfo(.7) + .12 * s.noise(900, 2600) * lfo(.85)
    x += .16 * s.noise(430, 520) * lfo(.95)
    return x / np.abs(x).max() * PEAK["wind_loop"]


SETS = [(player_shot, 3), (enemy_shot, 3), (bullet_whiz, 3), (impact_dirt, 3), (step_dirt, 4),
        (reload, 0), (dry_fire, 0), (player_hurt, 2), (body_fall, 0), (wind_loop, 0)]


RECORDED = ("player_shot", "enemy_shot", "step_dirt", "reload", "player_hurt")


def render_all(src=None):
    """Имя файла -> отсчёты int16. Без папки записей только синтез."""
    global SRC
    SRC, out = src, {}
    for fn, count in SETS:
        if not src and fn.__name__ in RECORDED:
            continue
        for i in range(max(count, 1)):
            name = fn.__name__ + ("_%d" % (i + 1) if count else "")
            out[name + ".wav"] = np.round(fn(name, i) * 32767).astype("<i2")
    return out


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    for fname, pcm in render_all(sys.argv[1] if len(sys.argv) > 1 else None).items():
        with wave.open(os.path.join(OUT, fname), "wb") as w:
            w.setnchannels(1)
            w.setsampwidth(2)
            w.setframerate(SR)
            w.writeframes(pcm.tobytes())
        print("wrote", fname)
