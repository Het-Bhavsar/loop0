"""Ambiq's own sleep model (sleepKIT, SD-2-TCN-SM: asleep or awake, no stages), run on a computer over the band's raw motion.

The model file is NOT part of LOOPØ. Its training data (CMIDSS) is under CC BY-NC-SA 4.0, non-commercial, and Ambiq gives no
separate licence for this older file. Download it yourself, for non-commercial research only:
https://ambiqai-model-zoo.s3.us-west-2.amazonaws.com/sleepkit/detect/sd-2-tcn-sm/latest/model.tflite
It needs `pip install ai-edge-litert numpy`.
How good it is: Ambiq's page says 95.9 %. When Ambiq scored this file again on 43 recordings in Sept 2026 it got 92.2 %, and found 83 % of
the sleep (sleepkit docs, detection-comparison). On this band it has never been tried on a person."""
from math import atan2, cos, degrees, pi, sqrt

EPOCH_S, WINDOW, HOP, FRAME = 5, 12, 6, 240  # as in Ambiq's configs/sd-2-tcn-sm.json: rows of 60 s every 30 s, frames of 2 h


def epochs(acc, tz_minutes=0):
    """acc: (unix_s, x, y, z) in g, as in RawPage.acc. Returns {epoch number: (local seconds of the day, ENMO in g, z angle in degrees)}."""
    box = {}
    for t, x, y, z in acc:
        b = box.setdefault(int(t // EPOCH_S), [0, 0.0, 0.0, 0.0, 0.0])
        b[0] += 1; b[1] += x; b[2] += y; b[3] += z; b[4] += max(0.0, sqrt(x * x + y * y + z * z) - 1)
    return {k: ((k * EPOCH_S + tz_minutes * 60) % 86400, e / n, degrees(atan2(z, sqrt(x * x + y * y))))
            for k, (n, x, y, z, e) in box.items() if n >= 60}  # at least half of the 125 samples


def features(ep):
    """Ambiq's feature set FS-W-A-5: [(unix_s of the row, [time of day, movement mean, spread, angle mean, spread] or None)]."""
    if not ep:
        return []
    def ms(v):
        m = sum(v) / len(v); return m, sqrt(sum((q - m) ** 2 for q in v) / len(v))
    out, first, last = [], min(ep), max(ep)
    for k in range(first, last - WINDOW + 2, HOP):
        w = [ep[i] for i in range(k, k + WINDOW) if i in ep]
        out.append((k * EPOCH_S, [cos(2 * pi * sum(q[0] for q in w) / len(w) / 86400), *ms([q[1] for q in w]), *ms([q[2] for q in w])] if len(w) == WINDOW else None))
    return out


def predict(model_path, rows):
    """[(unix_s, value, or None where motion is missing)]. Above 0.5 = asleep. It is not a true chance: the file ends in
    two softmax steps, so it only runs from 0.27 to 0.73. Give it whole days: every column is scaled by the
    mean and spread of the recording, as in Ambiq's training, so one night alone gives wrong answers."""
    import numpy as np
    from ai_edge_litert.interpreter import Interpreter
    ok = np.array([r[1] is not None for r in rows])
    if len(rows) < FRAME or not ok.any():
        raise ValueError("at least 2 hours of motion are needed")
    x = np.array([r[1] if r[1] is not None else [np.nan] * 5 for r in rows], dtype=np.float32)
    x = np.where(ok[:, None], x, np.nanmedian(x, axis=0))
    x = (x - x[ok].mean(0)) / np.sqrt(x[ok].var(0) + 1e-6)
    net = Interpreter(model_path=str(model_path)); net.allocate_tensors()
    i, o = net.get_input_details()[0], net.get_output_details()[0]
    if list(i["shape"]) != [1, FRAME, 5]:
        raise ValueError("this is not the SD-2-TCN-SM model")
    (si, zi), (so, zo) = i["quantization"], o["quantization"]
    total, seen = np.zeros(len(x)), np.zeros(len(x))
    for a in sorted({*range(0, len(x) - FRAME + 1, FRAME // 2), len(x) - FRAME}):
        net.set_tensor(i["index"], np.clip(np.round(x[None, a:a + FRAME] / si + zi), -128, 127).astype(np.int8)); net.invoke()
        total[a:a + FRAME] += (net.get_tensor(o["index"])[0, :, 1].astype(np.float32) - zo) * so; seen[a:a + FRAME] += 1
    return [(r[0], float(p) if k else None) for r, p, k in zip(rows, total / seen, ok)]
