#!/usr/bin/env python3
"""A Vita3K texture pack for Chaos Rings III (PCSG00500's textures/import/ .dds files, named by
Vita3K's own hashes) to CR3-U's HD textures (<hash>.png, named by the hash of the original's
pixels) - matched by what the pictures show, not by their names.

  1. cr3view --data <the Vita copy> --export-textures <export folder>   (the originals, upright)
  2. tools/vita3k_pack.py <the pack's folder> <export folder> [<out>]   (default out: hd/ beside
     the export folder - textures/hd/ for the game folder's textures/export/, where the game looks;
     for an export folder elsewhere, give <the game folder>/textures/hd as <out>, or point
     CR3_HD_TEXTURES at the out folder)

How it matches: each export (w x h) takes the pack's pictures of the same shape at a scale s >= 1
(W = s w, H = s h; --max-scale, default 32, and within --aspect of one scale across and down) as
candidates. A candidate is boxed down (area average, premultiplied alpha, in the files' own sRGB
values) to an 8 x 8 fingerprint first, then the closest (--candidates) to the export's full size,
and compared to the export: the RMS error over the premultiplied RGB and alpha, 0..255
(premultiplied, so the colour under see-through pixels, which upscalers make up, doesn't count).
Both row orders are tried; the one the pack uses is found from the confident matches (or --flip;
Chaos Rings III's pack is top row first, as the exports). Some of a pack's files have their colour
premultiplied by alpha already: each file is read both ways where it has alpha, the closer reading
counts, and a premultiplied file is divided back out when written. The Vita's U8 masks (alpha-only
exports) are compared with the pack file's one channel, alpha, or brightness (Vita3K dumps them grey).

A match is under --threshold and under --relative times the export's own contrast (how far its
pixels are from its mean colour, RMS like the scores: a nearly empty export would match half the
pack; a flat fill matches nothing). A pack file goes to the exports it matches within --tie of its
own best: several sizes of one picture, or identical ones, take a copy each; look-alikes (a
portrait's expressions, a title in two languages) are compared only where they differ from each
other, and one closer there by --decisive wins. An export takes the best pack file that matches it
- several that are one picture (--dup) are duplicates; different pictures about equally close are
settled the same way, where they differ, or else it is ambiguous (no place they differ is no
evidence either): left out and logged, never guessed. A match that is the original itself (1x, all
but identical) isn't written.

Outputs: <out>/<hash>.png - upright, the export's shape (one scale across and down, resized
slightly where the pack's size isn't exactly that, at most 8192 a side), alpha-only pictures in the
alpha channel. <out>/vita3k_pack.csv lists every export and pack file - the match, its score, the
runner-up, what was written - and vita3k_pack.json the totals; vita3k_pack_matches.jsonl keeps the
comparisons, so --reuse decides again (other --threshold, --relative, --dup, --flip) in seconds
(comparing again only the pack files whose look-alike verdicts the new limits change).
vita3k_pack_written.json lists the pictures written: a later run (of the same --log) removes those
its own decision no longer writes - the game would still draw them - unless changed since; other
pictures in <out> are left alone (so start from an empty <out> for one this tool hasn't tracked).
Pack files that match nothing are mostly ones the game draws at run time (the text strips, 16:1
and wider: the port draws its own text) and the other language's pictures.

Needs Python 3 with NumPy and Pillow (Pillow 9.4+ reads the pack's BC2 / BC3 / DXT5 / R8 .dds).
Memory: each worker holds about four copies of the pack file it is on (4096 x 4096: 64 MB each);
--workers (default 4) sets how many. Personal use: the outputs are derived from the game's art and
the pack's maker's work - keep them out of anything shared.
"""

import argparse
import collections
import csv
import json
import math
import multiprocessing as mp
import os
import struct
import sys
import time

import numpy as np
from PIL import Image

Image.MAX_IMAGE_PIXELS = None
FP = 8          # the fingerprint's largest side
DUP = 32        # the side two pack files are compared at for "one picture"
MAX_HD = 8192   # hdShapeFits' largest side
CACHE_V = 2     # the comparisons' format (<log>_matches.jsonl): an older one is compared again
LIMITS = ('threshold', 'relative', 'tie', 'tie_abs', 'decisive')  # what the look-alike comparisons depend on


# -- the game's rules -------------------------------------------------------------------------

def hd_fits(w, h, ow, oh):
    """engine/src/assets/hd_texture.cpp's hdShapeFits"""
    if ow <= 0 or oh <= 0 or w < ow or h < oh or w > MAX_HD or h > MAX_HD:
        return False
    return 2 * abs(w * oh - h * ow) <= ow + oh


def fit_size(W, H, w, h):
    """A size hd_fits for a (w, h) original, as close as can be to the pack's (W, H)"""
    if hd_fits(W, H, w, h):
        return W, H
    s = min(math.sqrt((W / w) * (H / h)), MAX_HD / w, MAX_HD / h)
    s = max(s, 1.0)
    for ds in (0, -1e-6, 1e-6):
        nw, nh = max(w, round(w * (s + ds))), max(h, round(h * (s + ds)))
        if hd_fits(nw, nh, w, h):
            return nw, nh
    return w * int(s), h * int(s)


# -- reading ----------------------------------------------------------------------------------

def read_export(path):
    """(PIL RGBA image, alpha-only flag) of an export (<hash>.png, upright)"""
    with Image.open(path) as im:
        flags = int(im.info.get('cr-flags', '0') or 0)
        return im.convert('RGBA'), bool(flags & 1)


# DX10 formats Pillow doesn't read, uncompressed: DXGI number -> (bytes a pixel, PIL raw mode)
RAW_DXGI = {61: (1, 'L'), 28: (4, 'RGBA'), 29: (4, 'RGBA'), 87: (4, 'BGRA'), 91: (4, 'BGRA'), 49: (2, 'LA')}


def read_dds_raw(path):
    """the largest level of an uncompressed DX10 .dds (R8, RG8, RGBA8, BGRA8), or None"""
    with open(path, 'rb') as f:
        head = f.read(148)
        if len(head) < 148 or head[:4] != b'DDS ' or head[84:88] != b'DX10':
            return None
        h, w = struct.unpack_from('<II', head, 12)
        fmt = struct.unpack_from('<I', head, 128)[0]
        if fmt not in RAW_DXGI:
            return None
        n, mode = RAW_DXGI[fmt]
        data = f.read(w * h * n)
    if len(data) < w * h * n:
        raise ValueError('truncated')
    if mode == 'LA':  # (RG8: luminance R, alpha G - the Vita's U8U8)
        a = np.frombuffer(data, np.uint8).reshape(h, w, 2)
        return Image.fromarray(np.dstack([a[..., 0], a[..., 0], a[..., 0], a[..., 1]]), 'RGBA')
    return Image.frombytes('RGBA' if n == 4 else 'L', (w, h), data, 'raw', mode)


def read_pack(path):
    """(PIL RGBA image, single-channel flag) of a pack file's largest level; a one-channel .dds
    (R8: the Vita's U8 masks) becomes (0, 0, 0, value), as the game's exports have it"""
    im = read_dds_raw(path)
    if im is None:
        with Image.open(path) as f:
            f.load()
            im = f.copy()
    if im.mode in ('L', 'I', 'I;16', 'F'):
        m = im.convert('L')
        z = Image.new('L', m.size, 0)
        return Image.merge('RGBA', (z, z, z, m)), True
    return im.convert('RGBA'), False


def premul(im):
    return im.convert('RGBa')


def box(pim, w, h):
    return np.asarray(pim.resize((w, h), Image.BOX), dtype=np.float32)


def fp_size(w, h):
    return min(w, FP), min(h, FP)


def rmse(a, b):
    d = a - b
    return float(np.sqrt(np.mean(d * d)))


def peak(a, b, grid=16):
    """the worst RMS error of a (grid x grid) cell: a difference in one place (another language's
    words on a title, a changed detail) that the whole picture's error hides"""
    h, w = a.shape[:2]
    gy, gx = min(grid, h), min(grid, w)
    d = (a - b) ** 2
    d = d[:h // gy * gy, :w // gx * gx].reshape(gy, h // gy, gx, w // gx, -1).mean(axis=(1, 3, 4))
    return float(np.sqrt(d.max()))


# -- step 1: the exports ----------------------------------------------------------------------

def index_export(path):
    try:
        im, alpha = read_export(path)
    except Exception as e:  # noqa: BLE001 - a broken file is reported, not fatal
        return os.path.basename(path), None, str(e)
    w, h = im.size
    pim = premul(im)
    fw, fh = fp_size(w, h)
    arr = np.asarray(pim, dtype=np.float32).reshape(-1, 4)
    # (its contrast: each channel's spread over the picture, as an RMS like the scores - not the
    # spread between channels, which gives a flat opaque fill, (0, 0, 0, 255), 110)
    return os.path.basename(path)[:-4], dict(w=w, h=h, alpha=alpha, fp=box(pim, fw, fh),
                                             std=float(np.sqrt(arr.var(0).mean())), mean=arr.mean(0).tolist()), None


# -- step 2: the pack, a worker per file -------------------------------------------------------

G = {}  # the worker's view of the exports (fork: inherited)


def worker_init(index, args):
    G['index'] = index
    G['args'] = args
    G['cache'] = collections.OrderedDict()
    G['cache_px'] = 0


def export_px(name):
    """an export's premultiplied pixels (float32), from a small per-worker cache"""
    c = G['cache']
    if name in c:
        c.move_to_end(name)
        return c[name]
    im, _ = read_export(os.path.join(G['args'].export, name + '.png'))
    a = np.asarray(premul(im), dtype=np.float32)
    c[name] = a
    G['cache_px'] += a.size
    while G['cache_px'] > 24 << 20 and len(c) > 1:  # (about 100 MB)
        _, old = c.popitem(last=False)
        G['cache_px'] -= old.size
    return a


def candidate_sizes(W, H, args):
    out = []
    for (w, h) in G['index']['sizes']:
        sx, sy = W / w, H / h
        if sx < 0.999 or sy < 0.999 or max(sx, sy) > args.max_scale:
            continue
        if abs(sx - sy) > args.aspect * max(sx, sy):
            continue
        out.append((w, h))
    return out


def as_mask(im, single):
    """a pack file as an alpha-only picture (0, 0, 0, mask), as the game's U8 exports are: its
    one channel; else its alpha if it has any, else its brightness (Vita3K dumps a U8 mask as
    grey, and the pack's upscales of those are grey and opaque)"""
    if single:
        return im
    a = im.getchannel('A')
    mask = a if a.getextrema()[0] < 250 else im.convert('L')
    z = Image.new('L', im.size, 0)
    return Image.merge('RGBA', (z, z, z, mask))


def match_pack(rel):
    args = G['args']
    path = os.path.join(args.pack, rel)
    t0 = time.time()
    try:
        im, single = read_pack(path)
    except Exception as e:  # noqa: BLE001
        return dict(pack=rel, error=str(e), v=CACHE_V)
    W, H = im.size
    opaque = im.getchannel('A').getextrema()[0] >= 255
    views = {False: premul(im)}  # (False: as a picture; True: as a mask, for the alpha-only exports)
    if not opaque:  # ('pm': its bytes read as premultiplied already - some of the pack's files are)
        views['pm'] = Image.frombytes('RGBa', im.size, im.tobytes())
    res = dict(pack=rel, W=W, H=H, single=single, cands=[], v=CACHE_V, limits={k: getattr(args, k) for k in LIMITS})
    # the pack file at DUP x DUP (its own shape squeezed), to tell duplicates apart from look-alikes
    dup = box(views[False], DUP, DUP)
    res['dup'] = dup
    res['std'] = float(dup.std())
    sizes = candidate_sizes(W, H, args)
    if not sizes:
        res['secs'] = round(time.time() - t0, 3)
        return res
    if any(G['index']['by_size'][s][2].any() for s in sizes):
        views[True] = premul(as_mask(im, single))
    # coarse: fingerprints, both row orders
    fps = {}
    coarse = []
    for (w, h) in sizes:
        fw, fh = fp_size(w, h)
        names, arr, alpha = G['index']['by_size'][(w, h)]
        d = np.full(len(names), np.inf, np.float32)
        for m in (False, True):
            sel = np.nonzero(alpha == m)[0]
            if not len(sel):
                continue
            for v in (m, 'pm') if not m and 'pm' in views else (m,):  # (a see-through picture: both readings)
                if (fw, fh, v) not in fps:
                    f = box(views[v], fw, fh)
                    fps[(fw, fh, v)] = (f, f[::-1])
                f, ff = fps[(fw, fh, v)]
                d[sel] = np.minimum(d[sel], np.minimum(np.abs(arr[sel] - f).mean(axis=(1, 2, 3)),
                                                       np.abs(arr[sel] - ff).mean(axis=(1, 2, 3))))
        keep = np.nonzero(d < args.coarse)[0]
        coarse.extend((float(d[i]), names[i], w, h, bool(alpha[i])) for i in keep)
    coarse.sort()
    best_d = coarse[0][0] if coarse else 0
    coarse = [c for c in coarse if c[0] <= best_d + args.coarse_window][:args.candidates]
    # fine: the full size, both row orders
    downs, arrs = {}, {}
    for d, name, w, h, m in coarse:
        if m and not maskish(im, single):
            continue  # (a coloured picture is no U8 mask's upscale)
        if (w, h, m) not in downs:
            downs[(w, h, m)] = box(views[m], w, h)
        down = downs[(w, h, m)]
        e = arrs[name] = export_px(name)
        c = dict(export=name, w=w, h=h, mask=m, fp=round(d, 3),
                 asis=round(rmse(down, e), 3), flip=round(rmse(down[::-1], e), 3),
                 peak_asis=round(peak(down, e), 3), peak_flip=round(peak(down[::-1], e), 3))
        if not m and not opaque:
            # the pack's colour already multiplied by its alpha (some of its files are): its bytes
            # read as premultiplied; the better reading counts, and is undone when written
            if (w, h, 'pm') not in downs:
                downs[(w, h, 'pm')] = box(views['pm'], w, h)
            pd = downs[(w, h, 'pm')]
            for o, dd in (('asis', pd), ('flip', pd[::-1])):
                sp = rmse(dd, e)
                if sp < c[o] * 0.9 - 0.25:
                    c['straight_' + o], c[o], c['premul_' + o] = c[o], round(sp, 3), True
                    c['peak_' + o] = round(peak(dd, e), 3)
        res['cands'].append(c)
    # look-alikes (a portrait's expressions, a title in two languages): of the exports this file
    # matches about equally, compared only where they differ from each other
    for o in ('asis', 'flip'):
        tied = look_alikes(res['cands'], o, args, G['index']['exports'])
        if not tied:
            continue

        def against(ca, cb):
            if (ca['w'], ca['h'], ca['mask']) != (cb['w'], cb['h'], cb['mask']):
                return  # (one picture at two sizes: a copy each)
            down = downs[(ca['w'], ca['h'], 'pm' if tied[0].get('premul_' + o) and not ca['mask'] else ca['mask'])]
            r = where_they_differ(down[::-1] if o == 'flip' else down, arrs[ca['export']], arrs[cb['export']])
            if r is None:
                return  # (the same picture: a copy each)
            if r[0] <= args.decisive * r[1]:
                cb.setdefault('beaten_' + o, ca['export'])
            elif r[1] <= args.decisive * r[0]:
                ca.setdefault('beaten_' + o, cb['export'])

        for cb in tied[1:]:  # (every one against the closest overall...)
            against(tied[0], cb)
        left = [c for c in tied if 'beaten_' + o not in c][:12]
        for i, ca in enumerate(left):  # (...then those left against each other)
            for cb in left[i + 1:]:
                against(ca, cb)
    res['secs'] = round(time.time() - t0, 3)
    return res


def maskish(im, single):
    """could this pack file be a U8 mask's upscale: one channel, grey, or one colour with alpha"""
    if single:
        return True
    t = np.asarray(im.resize((32, 32), Image.BOX), dtype=np.float32)
    rgb, a = t[..., :3], t[..., 3]
    if (np.abs(rgb[..., 0] - rgb[..., 1]) + np.abs(rgb[..., 1] - rgb[..., 2])).mean() < 4:
        return True
    seen = a > 16
    return bool(seen.any() and rgb[seen].std(axis=0).max() < 4)


def acceptable(score, export, args, std=None):
    """under --threshold, and small beside the export's own contrast (--relative): a flat or
    nearly empty export would otherwise match half the pack; a flat fill matches nothing"""
    if std is None:
        std = G['index']['exports'][export]['std']
    if std < 1.0:
        return False  # (a flat fill: nothing to upscale, and every flat file would fit it)
    return score <= args.threshold and score <= args.relative * std


def look_alikes(cands, o, lim, exports):
    """the candidates (row order o) compared where they differ: acceptable under lim's limits, and
    within its tie window of the best"""
    ok = [c for c in cands if acceptable(c[o], c['export'], lim, exports[c['export']]['std'])]
    if not ok:
        return []
    s1 = min(c[o] for c in ok)
    return sorted((c for c in ok if c[o] <= s1 * lim.tie + lim.tie_abs), key=lambda c: c[o])


def stale(r, args, exports):
    """must a cached pack file's comparisons be made again for these limits: an older cache's, or
    its look-alike verdicts (beaten_*) made among other candidates or with another --decisive"""
    if r.get('v') != CACHE_V:
        return True
    if not r.get('cands'):
        return False
    old = argparse.Namespace(**r['limits'])
    for o in ('asis', 'flip'):
        a = [c['export'] for c in look_alikes(r['cands'], o, old, exports)]
        b = [c['export'] for c in look_alikes(r['cands'], o, args, exports)]
        if (len(a) > 1 or len(b) > 1) and (a != b or old.decisive != args.decisive):
            return True
    return False


def where_they_differ(down, ea, eb, at=24):
    """(error against a, against b) over the pixels where a and b differ, or None if they don't"""
    diff = np.abs(ea - eb).max(axis=2) > at
    if diff.sum() < 8:
        return None
    da = down[diff] - ea[diff]
    db = down[diff] - eb[diff]
    return float(np.sqrt(np.mean(da * da))), float(np.sqrt(np.mean(db * db)))


def settle(job):
    """an export matched about equally by pack files that are different pictures: the one that
    is decisively closest where they differ from each other, or None (ambiguous)"""
    name, w, h, alpha, flip, packs = job
    args = G['args']
    e = np.asarray(premul(read_export(os.path.join(args.export, name + '.png'))[0]), dtype=np.float32)
    downs = []
    for rel, pm in packs:  # (pm: its colour premultiplied already - read as match_pack chose)
        im, single = read_pack(os.path.join(args.pack, rel))
        v = Image.frombytes('RGBa', im.size, im.tobytes()) if pm else premul(as_mask(im, single) if alpha else im)
        d = box(v, w, h)
        downs.append(d[::-1] if flip else d)
    for i, di in enumerate(downs):
        wins = True
        for j, dj in enumerate(downs):
            if i == j:
                continue
            r = where_they_differ(e, di, dj)
            if r is None or not r[0] <= args.decisive * r[1]:  # (no place they differ: no evidence either way)
                wins = False
                break
        if wins:
            return name, packs[i][0]
    return name, None


# -- step 3: the decision ----------------------------------------------------------------------

def decide(index, results, args):
    """(row order flipped?, its votes, per-export decisions, per-pack notes); the exports with
    rivals still to settle are marked 'rivals'"""
    T = args.threshold
    # the row order: from confident matches whose picture isn't the same both ways up
    votes = collections.Counter()
    for r in results:
        cs = r.get('cands') or []
        if not cs:
            continue
        b = min(cs, key=lambda c: min(c['asis'], c['flip']))
        lo, hi = sorted((b['asis'], b['flip']))
        if lo < T and hi > 2 * lo + 2:
            votes['flip' if b['flip'] < b['asis'] else 'asis'] += 1
    if args.flip == 'auto':
        flip = votes['flip'] > votes['asis']
    else:
        flip = args.flip == 'yes'
    key = 'flip' if flip else 'asis'

    pack_dup = {r['pack']: np.asarray(r['dup'], np.float32) for r in results if 'dup' in r}

    def same_picture(p, q):
        return np.abs(pack_dup[p] - pack_dup[q]).mean() < args.dup

    exports = index['exports']
    # each pack file: the exports it matches (acceptable, within the tie window of its own best,
    # not beaten where look-alikes differ)
    by_export = collections.defaultdict(list)  # export -> [(score, pack, cand)]
    pack_note = {}
    for r in results:
        cs = [c for c in r.get('cands') or [] if acceptable(c[key], c['export'], args, exports[c['export']]['std'])]
        if not cs:
            pack_note[r['pack']] = 'unmatched'
            continue
        s1 = min(c[key] for c in cs)
        win = s1 * args.tie + args.tie_abs
        tied = [c for c in cs if c[key] <= win and not c.get('beaten_' + key)]
        for c in tied:
            by_export[c['export']].append((c[key], r['pack'], c))
        pack_note[r['pack']] = 'matched %d' % len(tied)

    decisions = {}
    for name in exports:
        cands = sorted(by_export.get(name, []), key=lambda t: t[0])
        if not cands:
            decisions[name] = dict(status='unmatched')
            continue
        s1, p1, c1 = cands[0]
        win = s1 * args.tie + args.tie_abs
        rivals = [(s, p) for s, p, _ in cands[1:] if s <= win and not same_picture(p, p1)]
        dups = [p for s, p, _ in cands[1:] if same_picture(p, p1)]
        others = [(s, p) for s, p, _ in cands[1:] if not same_picture(p, p1)]
        d = dict(status='matched', pack=p1, score=s1, cand=c1, dups=dups, cands=cands,
                 second=others[0] if others else None)
        if rivals:
            d['status'] = 'rivals'
            d['rivals'] = rivals
        decisions[name] = d
    return flip, votes, decisions, pack_note


# -- step 4: writing ---------------------------------------------------------------------------

def write_one(job):
    rel, flip, targets, out = job
    try:
        im, single = read_pack(os.path.join(G['args'].pack, rel))
    except Exception as e:  # noqa: BLE001
        return rel, [(t[0], 'failed: %s' % e) for t in targets]
    if flip:
        im = im.transpose(Image.FLIP_TOP_BOTTOM)
    done = []
    W, H = im.size
    straight = None
    for name, w, h, alpha, pm in targets:
        src = im
        if pm:  # (its colour premultiplied: divided back out, as the game's pictures are straight)
            if straight is None:
                straight = Image.frombytes('RGBa', im.size, im.tobytes()).convert('RGBA')
            src = straight
        nw, nh = fit_size(W, H, w, h)
        o = src if (nw, nh) == (W, H) else src.resize((nw, nh), Image.LANCZOS)
        if alpha:  # (a mask: its value in alpha, no colour - as the export has it)
            o = as_mask(o, single)
        path = os.path.join(out, name + '.png')
        tmp = path + '.part'
        o.save(tmp, 'PNG', compress_level=args_compress())
        os.replace(tmp, path)
        done.append((name, '%dx%d' % (nw, nh) + ('' if (nw, nh) == (W, H) else ' (resized from %dx%d)' % (W, H)) +
                     (', colour un-premultiplied' if pm else '')))
    return rel, done


def args_compress():
    return G['args'].compress


# -- main --------------------------------------------------------------------------------------

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('pack', help='the Vita3K pack: its folder of .dds files (any subfolders)')
    ap.add_argument('export', help='the exports: cr3view --export-textures <folder> of the Vita copy')
    ap.add_argument('out', nargs='?', help="where the HD textures go (default: hd/ beside the export folder - textures/hd "
                                           "for textures/export; the game reads <game folder>/textures/hd or CR3_HD_TEXTURES)")
    ap.add_argument('--workers', type=int, default=4, help='processes (default 4; each holds ~4 copies of a pack file)')
    ap.add_argument('--threshold', type=float, default=20.0,
                    help='the largest RMS error (0..255, premultiplied RGBA) that counts as a match (default 20)')
    ap.add_argument('--tie', type=float, default=1.5,
                    help='scores within best x TIE + TIE_ABS of the best are "about equal" (default 1.5)')
    ap.add_argument('--tie-abs', type=float, default=1.0, help='(default 1)')
    ap.add_argument('--relative', type=float, default=0.9,
                    help="... and at most this times the export's own contrast (its pixels' RMS distance from its mean "
                         "colour - a flat fill's error; default 0.9)")
    ap.add_argument('--decisive', type=float, default=0.75,
                    help='where look-alikes differ, a match closer by this factor wins (default 0.75)')
    ap.add_argument('--dup', type=float, default=3.0,
                    help='two pack files closer than this (mean abs, 0..255, at 32x32) are one picture (default 3)')
    ap.add_argument('--flip', choices=('auto', 'yes', 'no'), default='auto',
                    help="the pack's row order: found from the matches (auto), bottom row first (yes) or top first (no)")
    ap.add_argument('--max-scale', type=float, default=32.0, help='the largest pack/export scale tried (default 32)')
    ap.add_argument('--aspect', type=float, default=0.02, help='how far the two scales may differ, relatively (default 0.02)')
    ap.add_argument('--coarse', type=float, default=24.0, help="the fingerprints' cut-off (mean abs, 0..255; default 24)")
    ap.add_argument('--coarse-window', type=float, default=12.0, help='fingerprints within this of the best go on (default 12)')
    ap.add_argument('--candidates', type=int, default=24, help='at most this many go on to the full compare (default 24)')
    ap.add_argument('--compress', type=int, default=6, help='PNG compression level (default 6)')
    ap.add_argument('--dry-run', action='store_true', help='match and log, write (and remove) no pictures')
    ap.add_argument('--limit', type=int, help='only the first N pack files (tests)')
    ap.add_argument('--reuse', action='store_true',
                    help="decide again from the last run's comparisons (<log>_matches.jsonl): other --threshold, "
                         "--relative, --dup or --flip (the pack files whose look-alike verdicts change compared again)")
    ap.add_argument('--log', help='the mapping CSV (default <out>/vita3k_pack.csv; the totals beside it as .json)')
    args = ap.parse_args()
    args.workers = max(1, args.workers)
    if not args.out:
        args.out = os.path.join(os.path.dirname(os.path.abspath(args.export.rstrip('/\\'))), 'hd')
    os.makedirs(args.out, exist_ok=True)
    log = args.log or os.path.join(args.out, 'vita3k_pack.csv')
    ctx = mp.get_context('fork' if sys.platform.startswith('linux') else 'spawn')
    t0 = time.time()

    # 1. the exports
    paths = sorted(os.path.join(args.export, f) for f in os.listdir(args.export)
                   if f.endswith('.png') and len(f) == 20)
    exports, bad = {}, []
    with ctx.Pool(args.workers) as pool:
        for name, info, err in pool.imap_unordered(index_export, paths, chunksize=16):
            if info is None:
                bad.append((name, err))
            else:
                exports[name] = info
    by_size = collections.defaultdict(list)
    for name, info in exports.items():
        by_size[(info['w'], info['h'])].append(name)
    index = dict(exports=exports, sizes=sorted(by_size),
                 by_size={k: (v, np.stack([exports[n]['fp'] for n in v]), np.array([exports[n]['alpha'] for n in v]))
                          for k, v in by_size.items()})
    print('%d exports (%d sizes)%s, %.0fs' % (len(exports), len(by_size), ', %d unreadable' % len(bad) if bad else '',
                                               time.time() - t0), flush=True)

    # 2. the pack
    packs = []
    for root, _, files in os.walk(args.pack):
        for f in files:
            if f.lower().endswith('.dds'):
                packs.append(os.path.relpath(os.path.join(root, f), args.pack))
    packs.sort()
    if args.limit:
        packs = packs[:args.limit]
    results, redo, cached = [], packs, {}
    cache = os.path.splitext(log)[0] + '_matches.jsonl'
    if args.reuse and os.path.exists(cache):  # (the last run's comparisons: only the decision again)
        with open(cache) as f:
            for line in f:
                r = json.loads(line)
                if 'dup' in r:
                    r['dup'] = np.array(r['dup'], np.float32).reshape(DUP, DUP, 4)
                cached[r['pack']] = r
        # (except where the new limits change which look-alikes are compared, a file new to the pack, or an older cache)
        results = [cached[p] for p in packs if p in cached and not stale(cached[p], args, exports)]
        done = {r['pack'] for r in results}
        redo = [p for p in packs if p not in done]
        print('  %d pack files\' comparisons from %s, %d to compare again' % (len(results), cache, len(redo)), flush=True)

    def line(r):
        return json.dumps(dict(r, dup=np.rint(r['dup']).astype(int).ravel().tolist()) if 'dup' in r else r) + '\n'
    with open(cache + '.part', 'w') as f:
        for r in results:
            f.write(line(r))
        want = set(packs)
        for p, r in cached.items():  # (the other pack files' - a --limit run's cache keeps them)
            if p not in want:
                f.write(line(r))
        if redo:
            with ctx.Pool(args.workers, worker_init, (index, args), maxtasksperchild=200) as pool:
                for i, r in enumerate(pool.imap_unordered(match_pack, redo, chunksize=1), 1):
                    results.append(r)
                    f.write(line(r))
                    if i % 100 == 0 or i == len(redo):
                        print('  %d / %d pack files, %.0fs' % (i, len(redo), time.time() - t0), flush=True)
    os.replace(cache + '.part', cache)

    # 3. decide
    flip, votes, decisions, pack_note = decide(index, results, args)
    key = 'flip' if flip else 'asis'
    print("row order: %s (%d confident matches bottom row first, %d top first)" %
          ('bottom row first - flipped' if flip else 'top row first - as is', votes['flip'], votes['asis']), flush=True)

    # 3b. exports matched about equally by different pictures: the decisively closest where they differ, else ambiguous
    pm_of = {}  # (each candidate's reading: its colour premultiplied already or not)
    for n, d in decisions.items():
        for _, p, c in d.get('cands', ()):
            pm_of[(n, p)] = bool(c.get('premul_' + key))
    todo = [(n, exports[n]['w'], exports[n]['h'], exports[n]['alpha'], flip,
             [(p, pm_of[(n, p)]) for p in [d['pack']] + [p for _, p in d['rivals']]])
            for n, d in decisions.items() if d['status'] == 'rivals']
    if todo:
        with ctx.Pool(args.workers, worker_init, (None, args), maxtasksperchild=200) as pool:
            for name, winner in pool.imap_unordered(settle, todo):
                d = decisions[name]
                if winner is None:
                    d['status'] = 'ambiguous'
                    continue
                s, p, c = next(t for t in d['cands'] if t[1] == winner)
                if p != d['pack']:  # (a rival won: the closest overall is the one it won over now)
                    beat = sorted([(d['score'], d['pack'])] + [t for t in d['rivals'] if t[1] != p])
                    d.update(rivals=beat, second=beat[0])
                d.update(status='matched', settled=True, pack=p, score=s, cand=c)
        print('%d exports had look-alike rivals: %d settled, %d ambiguous' %
              (len(todo), sum(1 for d in decisions.values() if d.get('settled')),
               sum(1 for d in decisions.values() if d['status'] == 'ambiguous')), flush=True)

    # 4. write
    res_by_pack = {r['pack']: r for r in results}
    jobs = collections.defaultdict(list)
    for name, d in decisions.items():
        if d['status'] == 'matched':
            e = exports[name]
            r = res_by_pack[d['pack']]
            if (r['W'], r['H']) == (e['w'], e['h']) and d['score'] < 1:
                d['same'] = True  # (the original itself: nothing to gain)
                continue
            jobs[d['pack']].append((name, e['w'], e['h'], e['alpha'], bool(d['cand'].get('premul_' + key))))
    written = {}
    if not args.dry_run:
        with ctx.Pool(args.workers, worker_init, (None, args), maxtasksperchild=200) as pool:
            for rel, done in pool.imap_unordered(write_one, [(p, flip, t, args.out) for p, t in sorted(jobs.items())]):
                for name, what in done:
                    written[name] = what

    # 4b. what an earlier run (of this log) wrote that this decision doesn't: removed - the game would
    # still draw it - unless changed since; <log>_written.json lists this run's (other HD textures untouched)
    manifest = os.path.splitext(log)[0] + '_written.json'
    out_real = os.path.realpath(args.out)
    try:
        with open(manifest) as f:
            m = json.load(f)
        before = m['files'] if os.path.realpath(m['out']) == out_real else {}
    except (OSError, ValueError, KeyError, TypeError):
        before = {}
    now = {t[0] for ts in jobs.values() for t in ts} if args.dry_run else \
          {n for n, w in written.items() if not w.startswith('failed')}
    gone, n_removed, n_kept = {}, 0, 0
    for name, stamp in sorted(before.items()):
        if name in now:
            continue
        path = os.path.join(args.out, name + '.png')
        try:
            st = os.stat(path)
        except OSError:
            continue
        if [st.st_size, st.st_mtime_ns] != stamp:
            gone[name], n_kept = 'kept: an earlier run wrote it, changed since', n_kept + 1
            continue
        if not args.dry_run:
            os.remove(path)
        gone[name], n_removed = ('would be removed' if args.dry_run else 'removed') + ': an earlier run wrote it', n_removed + 1
    if not args.dry_run:
        files = {}
        for name in sorted(now):
            st = os.stat(os.path.join(args.out, name + '.png'))
            files[name] = [st.st_size, st.st_mtime_ns]
        with open(manifest + '.part', 'w') as f:
            json.dump(dict(out=out_real, files=files), f)
        os.replace(manifest + '.part', manifest)

    # 5. the log
    used = collections.Counter(d['pack'] for d in decisions.values() if d['status'] == 'matched')
    with open(log, 'w', newline='') as f:
        wr = csv.writer(f)
        wr.writerow(['kind', 'name', 'size', 'status', 'match', 'match_size', 'scale', 'score', 'other_order_score',
                     'runner_up', 'runner_up_score', 'duplicates', 'written', 'note'])
        for name in sorted(decisions):
            d, e = decisions[name], exports[name]
            size = '%dx%d' % (e['w'], e['h'])
            if d['status'] == 'unmatched':
                wr.writerow(['export', name, size, 'unmatched', '', '', '', '', '', '', '', '', gone.get(name, ''),
                             'a flat fill: nothing to upscale' if e['std'] < 1 else ''])
                continue
            r = res_by_pack[d['pack']]
            c = d['cand']
            sec = d.get('second')
            wr.writerow(['export', name, size, d['status'], d['pack'], '%dx%d' % (r['W'], r['H']),
                         '%.3f' % (r['W'] / e['w']), '%.3f' % d['score'], '%.3f' % c['asis' if flip else 'flip'],
                         sec[1] if sec else '', '%.3f' % sec[0] if sec else '', ' '.join(d['dups']),
                         written.get(name, '') or ('not written: the original itself' if d.get('same') else '') +
                         ('; ' if d.get('same') and name in gone else '') + gone.get(name, ''),
                         ('%s rivals: ' % ('won over' if d.get('settled') else 'no clear winner among') +
                          ' '.join('%s=%.2f' % (p, s) for s, p in d.get('rivals', []))) if d.get('rivals') else
                         ('flat' if e['std'] < 1 else '')])
        for r in sorted(results, key=lambda r: r['pack']):
            cs = r.get('cands') or []
            b = min(cs, key=lambda c: c[key]) if cs else None
            st = 'error' if 'error' in r else 'used' if used[r['pack']] else \
                 'matched, not best' if pack_note.get(r['pack'], '').startswith('matched') else 'unmatched'
            wr.writerow(['pack', r['pack'], '%dx%d' % (r['W'], r['H']) if 'W' in r else '', st,
                         b['export'] if b else '', '%dx%d' % (b['w'], b['h']) if b else '',
                         '%.3f' % (r['W'] / b['w']) if b else '', '%.3f' % b[key] if b else '',
                         '%.3f' % b['flip' if not flip else 'asis'] if b else '', '', '', '', used[r['pack']] or '',
                         r.get('error', '') or ('premultiplied colour' if b and b.get('premul_' + key) else '')])

    st = collections.Counter(d['status'] for d in decisions.values())
    scores = np.array([d['score'] for d in decisions.values() if d['status'] == 'matched'])
    hist = {}
    edges = [0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 12, 14, 16, 18, 20, 25]
    for lo, hi in zip(edges, edges[1:] + [1e9]):
        hist['%g-%s' % (lo, hi if hi < 1e9 else '')] = int(((scores >= lo) & (scores < hi)).sum())
    premul_files = len({d['pack'] for d in decisions.values() if d['status'] == 'matched' and d['cand'].get('premul_' + key)})
    pack_st = collections.Counter('error' if 'error' in r else 'used' if used[r['pack']] else
                                  'matched, not best' if pack_note.get(r['pack'], '').startswith('matched') else 'unmatched'
                                  for r in results)
    summary = dict(exports=len(exports), unreadable_exports=bad, pack_files=len(results),
                   exports_flat=sum(1 for e in exports.values() if e['std'] < 1), exports_matched=st['matched'], exports_ambiguous=st['ambiguous'], exports_unmatched=st['unmatched'],
                   pack_files_used=pack_st['used'], pack_files_matched_not_best=pack_st['matched, not best'],
                   pack_files_unmatched=pack_st['unmatched'], pack_files_unreadable=pack_st['error'],
                   written=len(written), **{'would_remove' if args.dry_run else 'removed': n_removed},
                   kept_changed_since=n_kept, matched_original_itself=sum(1 for d in decisions.values() if d.get('same')),
                   row_order='flipped' if flip else 'as is', row_order_votes=dict(votes),
                   pack_files_premultiplied=premul_files,
                   score_quantiles={q: round(float(np.quantile(scores, q / 100)), 3) for q in (5, 25, 50, 75, 95, 99)} if len(scores) else {},
                   score_histogram=hist, threshold=args.threshold, seconds=round(time.time() - t0))
    with open(os.path.splitext(log)[0] + '.json', 'w') as f:
        json.dump(summary, f, indent=1)
    print(json.dumps({k: v for k, v in summary.items() if k != 'unreadable_exports'}, indent=1))
    print('log: %s' % log)


if __name__ == '__main__':
    main()
