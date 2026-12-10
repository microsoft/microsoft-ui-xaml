import csv, sys, os
import numpy as np
from PIL import Image, ImageDraw, ImageFont

# Turns a Capture-Pen.ps1 capture into an annotated, slowed-down GIF and reports, per stroke, how many frames
# after pen-up showed neither wet nor dry ink (the wet-to-dry handoff gap).
# usage: python make_gif.py <capdir> <label> <out.gif> [slow]   (needs: pip install numpy pillow)
cap, label, out = sys.argv[1], sys.argv[2], sys.argv[3]
slow = float(sys.argv[4]) if len(sys.argv) > 4 else 4.0

frames = [(int(r['i']), float(r['t'])) for r in csv.DictReader(open(os.path.join(cap, 'frames.csv')))]
events = [dict((k, float(v)) for k, v in r.items()) for r in csv.DictReader(open(os.path.join(cap, 'events.csv')))]
load = lambda i: np.asarray(Image.open(os.path.join(cap, 'f%04d.png' % i)).convert('RGB'), dtype=np.int16)

def ink_pixels(img, ref, e):
    x0, y0 = int(e['x']) - 15, int(e['y']) - 15
    x1, y1 = int(e['x'] + e['w']) + 15, int(e['y'] + e['h']) + 15
    d = np.abs(img[y0:y1, x0:x1] - ref[y0:y1, x0:x1]).max(axis=2)
    return int((d > 60).sum())

report = []
selected = []  # (frame index, t, stroke, phase, gap)
for s, e in enumerate(events):
    before = [f for f in frames if f[1] < e['down'] - 20]
    ref = load(before[-1][0])
    window = [f for f in frames if e['down'] - 60 <= f[1] <= e['up'] + 450]
    counts = [(i, t, ink_pixels(load(i), ref, e)) for i, t in window]
    wet = max(c for i, t, c in counts if t <= e['up'] + 5)
    final = counts[-1][2]
    gap_frames = [(i, t) for i, t, c in counts if t > e['up'] and c < 0.25 * min(wet, final)]
    gap_ms = (gap_frames[-1][1] - gap_frames[0][1]) if gap_frames else 0
    report.append((s, len(counts), wet, final, len(gap_frames), gap_ms))
    gapset = {i for i, _ in gap_frames}
    for i, t, c in counts:
        phase = 'pen down' if t <= e['up'] else 'pen up %+.0f ms' % (t - e['up'])
        selected.append((i, t, s, phase, i in gapset))

for s, n, wet, final, g, gms in report:
    print('stroke %d: frames=%d wet_px=%d final_px=%d blank_frames_after_penup=%d (~%.0f ms)' % (s, n, wet, final, g, gms))
print('TOTAL blank frames after pen-up: %d' % sum(r[4] for r in report))

W = 720
try:
    font = ImageFont.truetype('segoeuib.ttf', 18); small = ImageFont.truetype('segoeui.ttf', 15)
except OSError:
    font = small = ImageFont.load_default()
out_frames, durations = [], []
for k, (i, t, s, phase, gap) in enumerate(selected):
    im = Image.open(os.path.join(cap, 'f%04d.png' % i)).convert('RGB')
    h = int(im.height * W / im.width)
    im = im.resize((W, h), Image.LANCZOS)
    canvas = Image.new('RGB', (W, h + 34), (32, 32, 32))
    canvas.paste(im, (0, 34))
    d = ImageDraw.Draw(canvas)
    d.text((10, 7), label, fill=(255, 255, 255), font=font)
    d.text((W - 250, 9), 'stroke %d  %s  (%gx slow)' % (s + 1, phase, slow), fill=(200, 200, 200), font=small)
    if gap:
        d.rectangle([0, 34, W - 1, h + 33], outline=(230, 30, 30), width=5)
        d.text((14, 44), 'BLANK FRAME: wet ink removed, dry ink not yet shown', fill=(230, 30, 30), font=font)
    nxt = selected[k + 1][1] if k + 1 < len(selected) and selected[k + 1][2] == s else t + 400
    dur = max(20, int(round((nxt - t) * slow / 10.0)) * 10)
    if gap:
        dur = max(dur, 400)  # hold blank frames so they are visible
    out_frames.append(canvas.quantize(colors=128, method=Image.Quantize.MEDIANCUT))
    durations.append(dur)
out_frames[0].save(out, save_all=True, append_images=out_frames[1:], duration=durations, loop=0, optimize=True)
print('wrote %s frames=%d size=%d KB' % (out, len(out_frames), os.path.getsize(out) // 1024))
