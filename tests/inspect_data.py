"""Reference spectrum calculation for three seconds of stereo audio at 48 kHz."""
from cmath import exp
from math import cos, log10, pi

RATE, FFT = 48000, 8192
LENGTH = 3 * RATE
EDGES = [20, 60, 180, 500, 2000, 6000, 18000]
WINDOW = [0.5 - 0.5 * cos(2*pi*i/FFT) for i in range(FFT)]
REVERSE = [int(f"{i:013b}"[::-1], 2) for i in range(FFT)]
TWIDDLE = [exp(-2j*pi*i/FFT) for i in range(FFT//2)]


def powers(samples, start):
    a = [WINDOW[k]*samples[start+k] for k in REVERSE]
    half = 1
    while half < FFT:
        step = FFT//(2*half)
        for k in range(half):
            w = TWIDDLE[k*step]
            for i in range(k,FFT,2*half):
                x,y = a[i], w*a[i+half]
                a[i],a[i+half] = x+y, x-y
        half *= 2
    return [abs(z)**2 for z in a[:FFT//2+1]]


def measure(channels):
    energy = sum(x*x for ch in channels for x in ch)/(2*LENGTH)
    peak = max(abs(x) for ch in channels for x in ch)
    if not energy:
        return dict(rms=None, peak=None, bands=[None]*6)
    spectrum = [0.]*(FFT//2+1)
    starts = list(range(0,LENGTH-FFT+1,FFT//2))
    for ch in channels:
        for i in starts:
            for k, power in enumerate(powers(ch,i)):
                spectrum[k] += power
    total = sum(spectrum)
    bands = []
    for lo,hi in zip(EDGES,EDGES[1:]):
        p = sum(v for i,v in enumerate(spectrum) if lo*FFT <= i*RATE < hi*FFT)
        bands.append(10*log10(p/total) if p else None)
    return dict(rms=10*log10(energy),peak=20*log10(peak),bands=bands)


def assess(dry,wet):
    a,b=measure(dry),measure(wet)
    if a["rms"] is None or b["rms"] is None:
        return {"dry":a,"wet":b,"difference":None,"balance":[None]*6}
    return dict(dry=a,wet=b,difference=b["rms"]-a["rms"],
                balance=[y-x if x is not None and y is not None and min(x,y)>=-45 else None
                         for x,y in zip(a["bands"],b["bands"])])
