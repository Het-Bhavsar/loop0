"""RESEARCH ONLY. Sorts an ECG recording into regular, possible AFib, other or noisy. Not a diagnosis, not for deciding about anyone's health, and not part of the app.
Learned from 8,528 hand-labelled recordings of another device (PhysioNet Challenge 2017). Never tried on a LOOPØ recording. How often it is wrong: docs/sleep-and-rhythm.md."""
import json, math
from dataclasses import dataclass
from pathlib import Path
from ._beats import measure
from .ecg import remove_hum
LABELS = ("regular", "possible_af", "other", "noisy"); _model = None

@dataclass
class Rhythm:
    label: str             # one of LABELS
    shares: dict           # how much the model leans to each label, together 1. Not the chance of having it
    beats: int
    mains_hz: "int | None"  # hum that was taken out first
    warning: str = "Research only, not a diagnosis"

def scores(x, m):
    """x: the 30 numbers of measure(). Each tree is five lists: which number, limit, left, right, value"""
    v = list(m["base"]); x = [min(250., max(-20., a)) for a in x]
    for i, (f, lim, le, ri, val) in enumerate(m["trees"]):
        k = 0
        while f[k] >= 0: k = le[k] if x[f[k]] <= lim[k] else ri[k]
        v[i % 4] += val[k]
    e = [math.exp(a - max(v)) for a in v]; return [a / sum(e) for a in e]

def sort_rhythm(uv, hz=250):
    """uv: the untouched ECG in microvolts, 9 seconds or more"""
    global _model
    if len(uv) < 9 * hz: raise ValueError("needs 9 seconds or more")
    if _model is None: _model = json.loads(Path(__file__).with_name("rhythm_model.json").read_text())
    c = remove_hum([int(v) for v in uv], hz); f = measure(c.microvolts, hz)
    if f is None: return Rhythm("noisy", dict(zip(LABELS, (0., 0., 0., 1.))), 0, c.mains_hz)
    s = scores(f, _model); return Rhythm(LABELS[s.index(max(s))], dict(zip(LABELS, s)), f[0], c.mains_hz)
