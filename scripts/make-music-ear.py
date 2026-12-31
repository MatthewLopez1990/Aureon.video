#!/usr/bin/env python3
"""Turn DBS-TIGER into the model that tells music from everything else in a shot.

usage: make-music-ear.py <folder with the DBS-TIGER code> <a short WAV file> <output folder>

DBS-TIGER by Bingzhe Zhang, Kai Li and Xiaolin Hu separates speech, music and effects (Apache-2.0). Weights:
huggingface.co/JusperLee/DBS-TIGER-DnR. Code: github.com/JusperLee/Dynamic-Band-Splitting. This keeps only the way to the
music, for six seconds of one channel at 44.1 kHz, and writes MusicEar.mlmodelc for Core ML on macOS 13 and later.
The network is written out again with fixed sizes, because Core ML cannot run the original's loops and lookups. The
WAV file is used to check that both give the same sound. Needs torch, coremltools, soundfile and Xcode.
"""

import math, subprocess, sys, tempfile
import numpy as np, torch, torch.nn as nn, torch.nn.functional as F

sys.path.insert(0, sys.argv[1])
from dbs.models import DBSTIGER

T, N = 517, 32  # Frames of the spectrum, and regions in every band.


def norm(x, dim):
    return x / torch.sqrt((x * x).sum(dim=dim, keepdim=True) + 1e-24)


class Music(nn.Module):
    def __init__(s, m):
        super().__init__()
        s.m = m
        for L in (T, 128):
            Ls = [L]
            while len(Ls) < 5:
                Ls.append((Ls[-1] + 1) // 2)
            O = Ls[-1]
            for n in Ls:
                M = np.zeros((n, O), np.float32)
                for i in range(O):
                    a = (i * n) // O
                    b = -((-(i + 1) * n) // O)
                    M[a:b, i] = 1 / (b - a)
                s.register_buffer("fit_%d_%d" % (n, O), torch.from_numpy(M))
                s.register_buffer("stretch_%d_%d" % (O, n), torch.tensor([(i * O) // n for i in range(n)]))
            for a, b in [*zip(Ls[1:], Ls), *zip(Ls, Ls[1:])]:
                s.register_buffer("stretch_%d_%d" % (a, b), torch.tensor([(i * a) // b for i in range(b)]))

    def energy(s, mag):
        mean = mag.mean(-1)
        dev = torch.sqrt(((mag - mean.unsqueeze(-1)) ** 2).mean(-1))
        return torch.stack(
            [
                torch.log(1 + mean),
                torch.log(1 + mag.max(dim=-1).values / mean.clamp(min=1e-6)),
                torch.log(1 + dev / mean.clamp(min=1e-6)),
            ],
            -1,
        )

    def router(s, x, mag, use, F_):
        r = s.m.shared_router_backbone
        c = r.cnn_extractor(x)
        t = c.shape[3]
        y = c.permute(0, 2, 3, 1).reshape(F_, 130, 132)
        if use:
            e = r.energy_proj(s.energy(mag).reshape(F_, 1, 3)).expand(F_, 130, r.energy_dim)
        else:
            e = y[:, :, : r.energy_dim] * 0
        o, _ = r.lstm(torch.cat([y, e], -1))
        return torch.cat([o[:, -1, :66], o[:, 0, 66:]], -1).reshape(1, F_, 132)

    def probs(s, ch, x, F_):
        mag = torch.sqrt((x * x).sum(1))
        m6 = mag + 1e-6
        mn = norm(m6 - m6.mean(-1, keepdim=True), -1)
        time = 1 - (mn[:, :-1] * mn[:, 1:]).sum(-1)
        ph = torch.atan2(x[:, 1], x[:, 0])
        d = ph[:, 1:] - ph[:, :-1]
        d = torch.atan2(torch.sin(d), torch.cos(d))
        dm = d.mean(-1, keepdim=True)
        phase = torch.sqrt(((d - dm) ** 2).sum(-1) / (T - 1))
        a = m6.mean(-1)
        pad = torch.cat([a[:, :1], a, a[:, -1:]], 1)
        peak = F.relu(2 * pad[:, 1:-1] - pad[:, :-2] - pad[:, 2:])
        feat = s.router(x, mag, ch.use_energy, F_)
        sim = s.m.shared_similarity_projection
        feat = feat + sim.band_embedding.weight[ch.band_id].reshape(1, 1, -1)
        q = norm(sim.W_q(feat), -1)
        k = norm(sim.W_k(feat), -1)
        sc = 0.5 * (1 - (q[:, 1:] * k[:, :-1]).sum(-1))
        if ch.use_energy:
            e = s.energy(mag)
            de = torch.abs(e[:, 1:] - e[:, :-1]).mean(-1)
            sc = torch.clamp(sc * (1 + torch.sigmoid(sim.energy_strength) * torch.sigmoid(de)), max=1.0)
        one = torch.ones(1, 1)
        l = (
            ch.alpha * torch.cat([one, time], 1)
            + ch.beta * torch.cat([one, phase], 1)
            + ch.gamma * peak
            + ch.residual_scale * torch.cat([one, sc], 1)
            + ch.bias
        )
        l = torch.cat([torch.full((1, 1), 10.0), l[:, 1:]], 1)
        return torch.sigmoid(l)

    def region(s, ch, x, F_):
        p = s.probs(ch, x, F_)
        idx = torch.topk(p[:, 1:], N - 1, dim=1).indices + 1  # 1,31
        bins = torch.arange(F_).reshape(1, F_, 1)
        hard = torch.cat([torch.ones(1, 1), (bins == idx.reshape(1, 1, N - 1)).float().sum(2)[:, 1:]], 1)
        seg = torch.cumsum(hard, 1) - 1
        A = (torch.abs(seg.reshape(1, 1, F_) - torch.arange(N).float().reshape(1, N, 1)) < 0.5).float()  # 1,N,F
        f = ch.encoder_proj(x).permute(0, 2, 1, 3)  # 1,F,D,T
        w = 1 + torch.sigmoid(ch.boundary_pool_gain) * hard * p + torch.sigmoid(ch.interior_pool_gain) * (1 - hard) * p
        sc = ch.chunk_attn(f.mean(-1)).squeeze(-1) + torch.log(w)
        big = (A * (sc.reshape(1, 1, F_) + 1e3)).max(dim=2, keepdim=True).values - 1e3
        e = A * torch.exp(torch.clamp(sc.reshape(1, 1, F_) - big, max=0.0))
        W = e / e.sum(2, keepdim=True).clamp(min=1e-8)
        tok = torch.matmul(W, f.reshape(1, F_, 132 * T)).reshape(1, N, 132, T)
        cnt = A.sum(2)
        conf = hard * p + (1 - hard) * (1 - p)
        cm = (A * conf.reshape(1, 1, F_)).sum(2) / cnt.clamp(min=1.0)
        first = (A * (hard * p).reshape(1, 1, F_)).sum(2)
        return tok, 0.5 * (first + cm), A

    def fit(s, L, O):
        return getattr(s, "fit_%d_%d" % (L, O))

    def stretch(s, x, n, L):
        return x if n == L else x.index_select(2, getattr(s, "stretch_%d_%d" % (n, L)))

    def inject(s, b, l, g, n, L):
        return b.local_embedding(l) * s.stretch(torch.sigmoid(b.global_act(g)), n, L) + s.stretch(
            b.global_embedding(g), n, L
        )

    def uconv(s, u, x, L):
        Ls = [L]
        out = [u.spp_dw[0](u.proj_1x1(x))]
        for k in range(1, u.depth):
            out.append(u.spp_dw[k](out[-1]))
            Ls.append((Ls[-1] + 1) // 2)
        g = out[-1] * 0
        for o, n in zip(out, Ls):
            g = g + (o if n == Ls[-1] else torch.matmul(o, s.fit(n, Ls[-1])))
        g = u.globalatt(g)
        fused = [s.inject(u.loc_glo_fus[i], out[i], g, Ls[-1], Ls[i]) for i in range(u.depth)]
        ex = None
        for i in range(u.depth - 2, -1, -1):
            ex = s.inject(
                u.last_layer[i],
                fused[i],
                fused[i - 1] if i == u.depth - 2 else ex,
                Ls[(i - 1) % u.depth if i == u.depth - 2 else i + 1],
                Ls[i],
            )
        return u.res_conv(ex) + x

    def attend(s, a, x, time, freq):
        x = x.transpose(2, 3)
        time, freq = freq, time
        r = x  # 1,C,time,freq
        out = []
        for h in range(a.n_head):
            q = a.Queries[h](x).permute(0, 2, 1, 3).reshape(1, time, -1)
            k = a.Keys[h](x).permute(0, 2, 1, 3).reshape(1, time, -1)
            v = a.Values[h](x).permute(0, 2, 1, 3).reshape(1, time, 33 * freq)
            at = torch.softmax(torch.matmul(q, k.transpose(1, 2)) / math.sqrt(4 * freq), 2)
            out.append(torch.matmul(at, v).reshape(1, time, 33, freq).permute(0, 2, 1, 3))
        return (a.attn_concat_proj(torch.cat(out, 1)) + r).transpose(2, 3)

    def separate(s, x):
        R = s.m.separator
        x = x.permute(0, 2, 1, 3)
        mix = x  # 1,C,B,T
        for i in range(R.iterations):
            y = x if i == 0 else R.concat_block(mix + x)
            r = y
            f = (
                s.uconv(R.freq_path[0], y.permute(0, 3, 1, 2).reshape(T, 132, 128), 128)
                .reshape(1, T, 132, 128)
                .permute(0, 2, 1, 3)
            )
            f = R.freq_path[2](s.attend(R.freq_path[1], f, T, 128)).permute(0, 1, 3, 2)
            y = f + r
            r = y
            g = (
                s.uconv(R.frame_path[0], y.permute(0, 2, 1, 3).reshape(128, 132, T), T)
                .reshape(1, 128, 132, T)
                .permute(0, 2, 1, 3)
            )
            x = R.frame_path[2](s.attend(R.frame_path[1], g, 128, T)) + r
        return x.permute(0, 2, 1, 3)

    def mask(s, d, tok, tp, A, F_):
        outs = [tok[:, 0]]
        for i in range(1, N):
            p = tp[:, i].reshape(1, 1, 1)
            outs.append(p * tok[:, i] + (1 - p) * outs[-1])
        sm = torch.stack(outs, 1)
        z = torch.matmul(A.transpose(1, 2), sm.reshape(1, N, 132 * T)).reshape(1, F_, 132, T).permute(0, 2, 1, 3)
        for b in d.freq_refine_blocks:
            z = b["norm"](z + b["pw"](b["act"](b["dw"](z))))
        q = d.mask_net(z.permute(0, 2, 1, 3).reshape(F_, 132, T)).reshape(F_, 3, 4, T)
        re = q[:, :, 0] * torch.sigmoid(q[:, :, 1])
        im = q[:, :, 2] * torch.sigmoid(q[:, :, 3])
        return re[:, 0] - (re.sum(1) - 1) / 3, im[:, 0] - im.sum(1) / 3

    def forward(s, spec):  # 1,2,1025,T
        xs = []
        tp = []
        As = []
        sl = s.m.band_slices
        for (a, b), c in zip(sl, s.m.chunkers):
            t, p, A = s.region(c, spec[:, :, a:b], b - a)
            xs.append(t)
            tp.append(p)
            As.append(A)
        y = s.separate(torch.cat(xs, 1))
        R = []
        I = []
        for i, ((a, b), d) in enumerate(zip(sl, s.m.dechunkers)):
            r, j = s.mask(d, y[:, i * N : (i + 1) * N], tp[i], As[i], b - a)
            R.append(r)
            I.append(j)
        R = torch.cat(R, 0)
        I = torch.cat(I, 0)
        x, y = spec[0, 0], spec[0, 1]
        return torch.stack([x * R - y * I, x * I + y * R], 0).unsqueeze(0)


def check(model, music, path):
    import soundfile

    sound, _ = soundfile.read(path, dtype="float32", always_2d=True)
    sound = torch.from_numpy(sound[:264600, 0].copy())
    sound = F.pad(sound, (0, 264600 - len(sound)))[None]
    window = torch.hann_window(2048)
    spectrum = torch.stft(sound, 2048, 512, window=window, return_complex=True)
    spectrum = torch.stack([spectrum.real, spectrum.imag], 1)
    level = lambda v: 20 * math.log10(float(v.pow(2).mean().sqrt()) + 1e-12)
    with torch.inference_mode():
        before = model(sound)[0, 0]
        after = music(spectrum)
        after = torch.istft(torch.complex(after[0, 0], after[0, 1])[None], 2048, 512, window=window, length=264600)[0]
    print("The music is at %.1f dB, and both versions differ by %.1f dB" % (level(before), level(before - after)))
    if level(before - after) > level(before) - 60:
        raise SystemExit("The two versions do not agree.")
    return spectrum


if __name__ == "__main__":
    import coremltools as ct

    model = DBSTIGER.from_pretrained("JusperLee/DBS-TIGER-DnR").eval()
    music = Music(model).eval()
    spectrum = check(model, music, sys.argv[2])
    with torch.no_grad():
        traced = torch.jit.trace(music, spectrum, check_trace=False)
    # Half precision is no faster here, and quiet sound comes back as nothing.
    ear = ct.convert(
        traced,
        inputs=[ct.TensorType(name="spectrum", shape=spectrum.shape)],
        outputs=[ct.TensorType(name="music")],
        minimum_deployment_target=ct.target.macOS13,
        compute_precision=ct.precision.FLOAT32,
        compute_units=ct.ComputeUnit.CPU_ONLY,
    )
    with tempfile.TemporaryDirectory() as stage:
        ear.save(stage + "/MusicEar.mlpackage")
        subprocess.run(["xcrun", "coremlcompiler", "compile", stage + "/MusicEar.mlpackage", sys.argv[3]], check=True)
