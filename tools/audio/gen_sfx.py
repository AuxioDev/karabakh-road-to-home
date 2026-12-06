"""Синтез звуков боя (DSN-06). Внешних записей нет, поэтому нет и лицензий.

    python tools/audio/gen_sfx.py        # пишет data/audio/sfx/*.wav
    python tools/audio/check_sfx.py      # проверка

Нужен numpy. Каждый файл имеет своё зерно (crc32 от имени), поэтому правка одного
звука не меняет остальные. Пики в PEAK - это готовый микс: базовая громкость в игре 1.0.
"""
import os
import wave
import zlib

import numpy as np

SR = 44100
OUT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "data", "audio", "sfx"))

# Пик файла в долях полной шкалы.
PEAK = {"player_shot": .66, "enemy_shot": .42, "bullet_whiz": .36, "impact_dirt": .28,
        "step_dirt": .13, "reload": .26, "dry_fire": .20, "player_hurt": .48,
        "body_fall": .30, "wind_loop": .07}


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

def player_shot(name, i):
    s = Synth(name, 1.0)
    bright, low, sl1, sl2 = [(8500, 52, .175, .31), (6200, 46, .205, .36), (10500, 60, .15, .275)][i]
    s.metal(0, [3100 + 300 * i, 4700 + 250 * i], .004, .35)              # боёк
    s.burst(.002, 500, bright, [.010, .014, .008][i], 1.0)               # хлопок
    s.burst(.003, 110, 1500 - 250 * i, [.034, .042, .030][i], .75)       # тело
    s.thump(.002, 175 - 10 * i, low, .045, 1.5)                          # толчок
    s.x = np.tanh(1.6 * s.x)                                             # грязь, плотность
    dry = s.x.copy()
    s.metal(.052 + .004 * i, [2250 + 170 * i, 3700 - 120 * i], .009, .07)  # затвор
    s.burst(.006, 160, 2200, .16, .050, .02)                             # открытое поле
    s.slap(dry, sl1, 1300, .20)
    s.slap(dry, sl2, 800, .16, .05)
    return finish(s.x, PEAK["player_shot"], .12)


def enemy_shot(name, i):
    s = Synth(name, 2.0)
    gap, top, sl = [(.11, 3000, (.34, .62)), (.15, 2300, (.43, .80)), (.08, 3500, (.28, .55))][i]
    s.burst(0, 700, top, .009, .85)                                      # сверхзвуковой щелчок
    s.burst(.004, 300, 1300, .035, .25)
    s.burst(gap, 60, 420 + 60 * i, .075, .65, .004)                      # глухой удар выстрела
    s.thump(gap, 105 - 8 * i, 44 + 4 * i, .085, .9)
    s.x = np.tanh(1.2 * s.x)
    dry = s.x.copy()
    s.burst(gap + .01, 110, 800, .42, .075, .05)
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
    s = Synth(name, .30)
    toe = [.085, .100, .075, .095][i]
    s.thump(0, 120 - 8 * i, 62 + 6 * i, .022, .7)
    s.burst(0, 80, 420 + 60 * i, .022, .6, .003)
    s.burst(toe, 110, 600, .020, .22, .006)
    s.hump(toe * .6, .035, 700, 3200 + 350 * i, .10)
    s.grains(.005, toe + .07, 10 + 3 * i, 1200, 4500, .28)
    return finish(s.x, PEAK["step_dirt"], .08)


def reload(name, i):
    s = Synth(name, 2.4)
    s.hump(.16, .08, 400, 3500, .035)                                    # ткань
    s.metal(.38, [1900, 3300, 5100], .012, .40)                          # защёлка
    s.hump(.46, .04, 900, 5000, .10)
    s.metal(.52, [820, 1750, 2900], .020, .45)                           # магазин вышел
    s.thump(.52, 200, 120, .02, .25)
    s.hump(.82, .12, 400, 2800, .05)                                     # подсумок
    s.hump(1.12, .09, 500, 3500, .05)
    s.metal(1.36, [900, 2100, 3400], .012, .35)                          # зацеп магазина
    s.hump(1.43, .04, 900, 4500, .08)
    s.metal(1.50, [640, 1500, 2700], .026, .85)                          # магазин встал
    s.thump(1.50, 190, 100, .03, .6)
    s.hump(1.72, .06, 400, 3000, .04)
    s.hump(1.90, .035, 1500, 6000, .14)                                  # затвор назад
    s.metal(1.94, [1250, 2500, 4300], .018, .65)
    s.hump(2.06, .018, 1500, 6500, .12)
    s.metal(2.09, [1050, 2300, 3900, 5600], .030, 1.0)                   # затвор вперёд
    s.thump(2.09, 220, 130, .025, .55)
    return finish(s.x, PEAK["reload"], .1)


def dry_fire(name, i):
    s = Synth(name, .16)
    s.metal(.001, [2700, 4100], .005, .8)
    s.metal(.016, [1500, 3200], .009, .4)
    return finish(s.x, PEAK["dry_fire"])


def player_hurt(name, i):
    s = Synth(name, .85)
    s.thump(0, 130 - 25 * i, 48 + 6 * i, .07, 1.3)                       # удар в тело, глухо
    s.burst(0, 60, 380, .05, .8, .002)
    s.burst(.002, 200, 900, .018, .35, .002)
    a, b = [(.24, .50), (.32, .60)][i]
    # Дыхание: короткий вдох и сдавленный выдох, шум через форманты, без голоса.
    for lo, hi, g in ((450, 750, 1.0), (1000, 1500, .55), (2200, 3000, .25)):
        s.hump(a, .055, lo * 1.15, hi * 1.15, .10 * g)
        s.hump(b, .10, lo * .85, hi * .85, .13 * g)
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
    s = Synth(name, 12.0)                                                # всё периодично на 12 с

    def lfo(depth):
        y = sum(np.sin(2 * np.pi * k * s.t / 12 + s.rng.uniform(0, 6.28)) / k for k in (1, 2, 3, 5))
        return 1 + depth * y / np.abs(y).max()
    x = s.noise(60, 260) * lfo(.35) + .45 * s.noise(250, 900) * lfo(.7) + .12 * s.noise(900, 2600) * lfo(.85)
    x += .16 * s.noise(430, 520) * lfo(.95)
    return x / np.abs(x).max() * PEAK["wind_loop"]


SETS = [(player_shot, 3), (enemy_shot, 3), (bullet_whiz, 3), (impact_dirt, 3), (step_dirt, 4),
        (reload, 0), (dry_fire, 0), (player_hurt, 2), (body_fall, 0), (wind_loop, 0)]


def render_all():
    """Имя файла -> отсчёты int16."""
    out = {}
    for fn, count in SETS:
        for i in range(max(count, 1)):
            name = fn.__name__ + ("_%d" % (i + 1) if count else "")
            out[name + ".wav"] = np.round(fn(name, i) * 32767).astype("<i2")
    return out


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    for fname, pcm in render_all().items():
        with wave.open(os.path.join(OUT, fname), "wb") as w:
            w.setnchannels(1)
            w.setsampwidth(2)
            w.setframerate(SR)
            w.writeframes(pcm.tobytes())
        print("wrote", fname)
