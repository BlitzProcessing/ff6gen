import numpy as np

RATE, FPS = 44100, 60
PSG_CLOCK = 3579545
NOISE_CLK = [PSG_CLOCK / 512, PSG_CLOCK / 1024, PSG_CLOCK / 2048]

def lfsr_noise(n, clk, seed=0x4000):
    out = np.empty(n)
    s, ph, step = seed, 0.0, clk / 2 / RATE
    bit = 1.0
    for i in range(n):
        ph += step
        while ph >= 1:
            ph -= 1
            fb = (s ^ (s >> 3)) & 1
            s = (s >> 1) | (fb << 15)
            bit = 1.0 if s & 1 else -1.0
        out[i] = bit
    return out

def centroid(x, rate):
    sp = np.abs(np.fft.rfft(x * np.hanning(len(x)))) ** 2
    f = np.fft.rfftfreq(len(x), 1 / rate)
    return float((sp * f).sum() / max(sp.sum(), 1e-12))

NOISE_CENT = [centroid(lfsr_noise(8192, c), RATE) for c in NOISE_CLK]

def fit(x, rate):
    n = int(rate / FPS)
    frames = [x[i:i + n] for i in range(0, len(x), n)]
    rms = np.array([np.sqrt((f ** 2).mean()) if len(f) else 0 for f in frames])
    top = max(rms.max(), 1e-9)
    whole = x[:min(len(x), 4 * n)]
    sp = np.abs(np.fft.rfft(whole * np.hanning(len(whole))))
    fr = np.fft.rfftfreq(len(whole), 1 / rate)
    peak = float(sp[1:].max() / max(sp[1:].mean(), 1e-9))
    tonal = peak > 12 and centroid(x, rate) < 1500
    c = centroid(x, rate)
    nrate = int(np.argmin([abs(np.log(c / k)) for k in NOISE_CENT]))
    rows = []
    for f, r in zip(frames, rms):
        att = 15 if r <= 0 else min(15, int(round(-20 * np.log10(r / top) / 2)))
        if tonal and len(f) >= 32:
            s = np.abs(np.fft.rfft(f * np.hanning(len(f)), 4096))
            hz = float(np.fft.rfftfreq(4096, 1 / rate)[1 + np.argmax(s[1:])])
            flat = float(np.exp(np.log(s + 1e-9).mean()) / (s.mean() + 1e-9))
            rows.append((hz, att, nrate if flat > 0.3 else None, min(15, att + 3)))
        else:
            rows.append((0, 15, nrate, att))
    return rows, ('tone + noise attack' if tonal else 'noise rate %d (clock/%d)' % (nrate, 512 << nrate)), peak, c
