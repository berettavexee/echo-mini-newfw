#!/usr/bin/env python3
"""A test set made from one lossless excerpt (testdata/goldberg: CC0, so the files can be shared):
every format and rate we play, then variations of the tags and of the cover art, for the
tag reader of the main core (tags.c) and the decoders of core B.

  mktestset.py OUTDIR [--src FILE.flac] [--seconds N] [--only GROUP,...]

Groups (one folder each in OUTDIR):
  formats/     each container and codec at several rates and depths, with the same plain tags
  tags/        the same tag sets (ascii, unicode, long, title only, none, ReplayGain) in each
               format that carries tags (Musepack: an APEv2 tag at the end)
  id3/         MP3: ID3v2.2, 2.3, 2.4, their text encodings, extended header,
               unsynchronisation, ID3v1 alone and as a fallback, big padding
  containers/  WAV: LIST INFO before / after the samples, an id3 chunk; AIFF: NAME/AUTH, an ID3
               chunk; M4A: moov before / after mdat
  covers/      baseline JPEG pictures of 300x300, 600x600 and 1200x1200 (the usual ones), and PNG
               noise of 1 MB, 8 MB and 17 MB (past the 16 MiB tags.c reads at most; Ogg: 64 MiB), each
               put before the text tags, in FLAC (not 17 MB: a FLAC block holds less than
               16 MiB), MP3, Ogg Vorbis, Opus, M4A and Musepack (APEv2 "Cover Art (Front)")
  wavpack/     WavPack's modes (fast to very high, -x6, hybrid), 8 to 32 bits, mono, floats, 44.1
               to 192 kHz, for the decoder of core B (wavpack 5 on the PATH: skipped without)
  alacorder/   ALAC with the prediction order forced (FFmpeg's encoder: 1 to 30), 16 and 24 bits,
               stereo and mono, for the bench of HIFIACC's ALAC filter (ETUDE §113; not in the
               default groups)

OUTDIR/manifest.json lists each file with its format and the tags it holds ("expect": "tags"
when tags.c should show them, "empty" when, by design, it should not, "any" when only the
absence of a fault matters).
Needs sox, flac, lame, oggenc, opusenc, ffmpeg and the mutagen module (Ogg and MP4 tags);
mpcenc too for Musepack SV8, and mule-enc (mule-audio's tools/, on the PATH) for MULE (each
skipped when missing). The tags of FLAC, MP3, WAV, AIFF and
Musepack (APEv2) are written here byte by byte, so that the order of the fields is ours.
"""
import argparse
import base64
import json
import os
import random
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "..", "..", "testdata", "goldberg", "variatio4-5s.flac")

# ---- tag sets ----
ASCII = dict(title="Variatio 4", artist="Kimiko Ishizaka", album="Open Goldberg Variations",
             track="5", albumartist="J. S. Bach", genre="Classical", year="2012", disc="1")
TAGSETS = {
    "ascii": ASCII,
    "unicode": dict(title="Variation 4 — à 1 clavier · 第4変奏 "
                    "· Вариация 4 · "
                    "Παραλλαγή 4 \U0001f3b9",
                    artist="石坂紀美子 (Kimiko Ishizaka)",
                    album="Goldberg-Variationen, BWV 988 – Öffnung", track="5/32",
                    albumartist="Johann Sebastian Bach (バッハ)", genre="Barock · バロック",
                    year="2012-05-28", disc="1/2"),
    # past the 96 / 128 bytes of struct tags, cut inside a multi-byte character
    "long": dict(title="Variatio 4 a 1 Clav. " * 12, artist="é" * 150,
                 album="日本" * 60, track="5"),
    "title-only": dict(title="Variatio 4 (title only)"),
    "none": {},
    "rg": dict(ASCII, rg=dict(REPLAYGAIN_TRACK_GAIN="-6.50 dB", REPLAYGAIN_TRACK_PEAK="0.988525",
                              REPLAYGAIN_ALBUM_GAIN="-7.10 dB",
                              REPLAYGAIN_ALBUM_PEAK="0.999969")),
}
LATIN1 = dict(title="Variation 4 à 1 clavier", artist="Kimiko Ishizaka",
              album="Goldberg-Variationen Öffnung", track="5", genre="Classical", year="2012")
MORE = ("albumartist", "genre", "year", "disc")        # the library's fields (tags.c, §122)
ID3V1_GENRES = {"Classical": 32}                       # ID3v1's numbers of the genres used here
COVERS = {"jpg300": ("jpg", 300), "jpg600": ("jpg", 600), "jpg1200": ("jpg", 1200),
          "1m": ("png", 600), "8m": ("png", 1700), "17m": ("png", 2440)}


def run(*cmd):
    subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def have(tool):
    return shutil.which(tool) is not None


# ---- audio ----
def pcm(src, dst, rate, bits, seconds):
    """A WAV or AIFF (by the extension) at rate / bits, dithered (repeatably) to 16 bits"""
    run("sox", "-R", src, "-b", str(bits), dst, "trim", "0", str(seconds), "rate", "-v",
        str(rate), *(["dither", "-s"] if bits == 16 else []))



def missing_enc(kind):
    """Musepack and WavPack: their encoders may be missing (their files then skipped)"""
    return (kind == "mpc" and not have("mpcenc")) or (kind == "wavpack" and not have("wavpack")) \
        or (kind == "mule" and not have("mule-enc"))

def encode(kind, src, dst, rate, bits, seconds, tmp):
    w = os.path.join(tmp, f"in_{rate}_{bits}.wav")
    if not os.path.exists(w):
        pcm(src, w, rate, bits, seconds)
    if kind in ("wav", "aiff"):
        pcm(src, dst, rate, bits, seconds)
    elif kind == "flac":
        run("flac", "-8", "-s", "-f", "--no-padding", "-o", dst, w)
    elif kind == "mp3":
        run("lame", "--silent", "--noreplaygain", *(["-b", "320"] if rate == 44100 else
                                                    ["-V", "2"]), w, dst)
    elif kind == "vorbis":
        run("oggenc", "-Q", "-q", "6", "-s", "1", "-o", dst, w)
    elif kind == "opus":
        run("opusenc", "--quiet", "--bitrate", "128", "--serial", "1", w, dst)
    elif kind in ("aac", "alac"):
        run("ffmpeg", "-nostdin", "-y", "-i", w, "-map_metadata", "-1", "-fflags", "+bitexact",
            *(["-c:a", "aac", "-b:a", "256k"] if kind == "aac" else
              ["-c:a", "alac", "-sample_fmt", "s16p" if bits == 16 else "s32p"]), dst)
    elif kind == "mpc":
        run("mpcenc", "--silent", "--overwrite", w, dst)
    elif kind == "wavpack":
        run("wavpack", "-q", "-y", "-hh", w, "-o", dst)
    elif kind == "mule":                        # 44.1 kHz stereo only (the format's)
        run("mule-enc", "--quiet", "-q", "-9", "-t", "ENCODER=mktestset", w, dst)
    else:
        raise ValueError(kind)


# ---- ID3 ----
def syncsafe(n):
    return bytes([(n >> 21) & 0x7f, (n >> 14) & 0x7f, (n >> 7) & 0x7f, n & 0x7f])


def id3_text(s, enc):
    return bytes([enc]) + {0: lambda: s.encode("latin-1"), 1: lambda: s.encode("utf-16"),
                           2: lambda: s.encode("utf-16-be"), 3: lambda: s.encode("utf-8")}[enc]()


def id3_frames(t, ver, enc, pic=None):
    ids = dict(title="TIT2", artist="TPE1", album="TALB", track="TRCK", albumartist="TPE2",
               genre="TCON", year="TDRC" if ver == 4 else "TYER", disc="TPOS") if ver > 2 else \
        dict(title="TT2", artist="TP1", album="TAL", track="TRK", albumartist="TP2",
             genre="TCO", year="TYE", disc="TPA")
    out = []
    if pic:                                     # first: the fields after it test the skip
        data, fmt = pic
        if ver == 2:
            body = bytes([0]) + (b"JPG" if fmt == "jpg" else b"PNG") + b"\x03\x00" + data
        else:
            body = bytes([0]) + f"image/{'jpeg' if fmt == 'jpg' else 'png'}".encode() + \
                b"\x00\x03\x00" + data
        out.append(("PIC" if ver == 2 else "APIC", body))
    for k in ("title", "artist", "album", "track") + MORE:
        if k in t:
            out.append((ids[k], id3_text(t[k], enc)))
    for k, v in t.get("rg", {}).items():
        out.append(("TXX" if ver == 2 else "TXXX", id3_text(k, enc) +
                    (b"\0\0" if enc in (1, 2) else b"\0") + id3_text(v, enc)[1:]))
    return out


def unsync(b):
    out, prev = bytearray(), 0
    for c in b:
        if prev == 0xff and (c >= 0xe0 or c == 0):
            out.append(0)
        out.append(c)
        prev = c
    if prev == 0xff:
        out.append(0)
    return bytes(out)


def id3v2(frames, ver, ext=False, unsynced=False, pad=1024):
    body = b""
    if ext:
        body += b"\x00\x00\x00\x06\x01\x00" if ver == 4 else b"\x00\x00\x00\x06" + bytes(6)
    for fid, data in frames:
        n = len(data)
        size = n.to_bytes(3, "big") if ver == 2 else syncsafe(n) if ver == 4 else \
            struct.pack(">I", n)
        body += fid.encode() + size + (b"" if ver == 2 else b"\0\0") + data
    if unsynced:
        body = unsync(body)
    body += bytes(pad)
    flags = (0x80 if unsynced else 0) | (0x40 if ext else 0)
    return b"ID3" + bytes([ver, 0, flags]) + syncsafe(len(body)) + body


def id3v1(t):
    f = lambda s, n: (s or "").encode("latin-1", "replace")[:n].ljust(n, b"\0")  # noqa: E731
    tr = int((t.get("track") or "0").split("/")[0])
    return b"TAG" + f(t.get("title"), 30) + f(t.get("artist"), 30) + f(t.get("album"), 30) + \
        f(t.get("year"), 4) + bytes(28) + b"\0" + bytes([tr]) + \
        bytes([ID3V1_GENRES.get(t.get("genre"), 255)])


# ---- FLAC metadata, block by block ----
def flac_blocks(path):
    d = open(path, "rb").read()
    assert d[:4] == b"fLaC"
    pos, blocks = 4, []
    while True:
        h = d[pos]
        n = int.from_bytes(d[pos + 1:pos + 4], "big")
        blocks.append((h & 0x7f, d[pos + 4:pos + 4 + n]))
        pos += 4 + n
        if h & 0x80:
            return blocks, d[pos:]


def vorbis_comment(t, vendor=b"mktestset"):
    items = [f"{k.upper()}={t[k]}" for k in ("title", "artist", "album") if k in t]
    if "track" in t:
        items.append(f"TRACKNUMBER={t['track']}")
    items += [f"{VORBIS_MORE[k]}={t[k]}" for k in MORE if k in t]
    items += [f"{k}={v}" for k, v in t.get("rg", {}).items()]
    b = struct.pack("<I", len(vendor)) + vendor + struct.pack("<I", len(items))
    for s in items:
        s = s.encode()
        b += struct.pack("<I", len(s)) + s
    return b


VORBIS_MORE = dict(albumartist="ALBUMARTIST", genre="GENRE", year="DATE", disc="DISCNUMBER")


def flac_picture(data, fmt, side):
    mime = f"image/{'jpeg' if fmt == 'jpg' else 'png'}".encode()
    return struct.pack(">II", 3, len(mime)) + mime + struct.pack(">I", 0) + \
        struct.pack(">IIIII", side, side, 24, 0, len(data)) + data


def flac_tag(path, t, pic=None):
    blocks, frames = flac_blocks(path)
    keep = [b for b in blocks if b[0] in (0, 3)]       # STREAMINFO, SEEKTABLE
    if pic:
        keep.append((6, flac_picture(*pic)))
    if t:
        keep.append((4, vorbis_comment(t)))
    keep.append((1, bytes(4096)))
    out = b"fLaC"
    for i, (typ, body) in enumerate(keep):
        out += bytes([typ | (0x80 if i == len(keep) - 1 else 0)]) + len(body).to_bytes(3, "big")
        out += body
    open(path, "wb").write(out + frames)


# ---- Ogg and MP4, through mutagen ----
def ogg_tag(path, kind, t, pic=None):
    from mutagen.flac import Picture
    from mutagen.oggopus import OggOpus
    from mutagen.oggvorbis import OggVorbis
    f = (OggOpus if kind == "opus" else OggVorbis)(path)
    f.tags.clear()
    if pic:
        p = Picture()
        p.type, p.mime = 3, f"image/{'jpeg' if pic[1] == 'jpg' else 'png'}"
        p.width = p.height = pic[2]
        p.depth, p.data = 24, pic[0]
        f.tags.append(("METADATA_BLOCK_PICTURE", base64.b64encode(p.write()).decode()))
    for k in ("title", "artist", "album"):
        if k in t:
            f.tags.append((k.upper(), t[k]))
    if "track" in t:
        f.tags.append(("TRACKNUMBER", t["track"]))
    for k in MORE:
        if k in t:
            f.tags.append((VORBIS_MORE[k], t[k]))
    for k, v in t.get("rg", {}).items():
        f.tags.append((k, v))
    f.save()


_OGG_CRC = []
for _i in range(256):
    _r = _i << 24
    for _ in range(8):
        _r = ((_r << 1) ^ 0x04C11DB7) if _r & 0x80000000 else _r << 1
    _OGG_CRC.append(_r & 0xFFFFFFFF)


def ogg_crc(b):
    c = 0
    for x in b:
        c = ((c << 8) ^ _OGG_CRC[((c >> 24) ^ x) & 0xFF]) & 0xFFFFFFFF
    return c


def mule_tag(path, t, pic=None):
    """MULE (mutagen does not know it): its MULETags packet (the OpusTags layout) rebuilt with
    the fields of ogg_tag, split into pages after the identification page, the audio pages
    renumbered (their CRC recomputed)"""
    d = open(path, "rb").read()
    pages, pos = [], 0
    while pos + 27 <= len(d):
        n = d[pos + 26]
        body = sum(d[pos + 27:pos + 27 + n])
        pages.append(bytearray(d[pos:pos + 27 + n + body]))
        pos += 27 + n + body
    fields = []
    if pic:
        p = (struct.pack(">II", 3, len(f"image/{'jpeg' if pic[1] == 'jpg' else 'png'}"))
             + f"image/{'jpeg' if pic[1] == 'jpg' else 'png'}".encode() + struct.pack(">I", 0)
             + struct.pack(">IIIII", pic[2], pic[2], 24, 0, len(pic[0])) + pic[0])
        fields.append("METADATA_BLOCK_PICTURE=" + base64.b64encode(p).decode())
    for k in ("title", "artist", "album"):
        if k in t:
            fields.append(f"{k.upper()}={t[k]}")
    if "track" in t:
        fields.append(f"TRACKNUMBER={t['track']}")
    for k in MORE:
        if k in t:
            fields.append(f"{VORBIS_MORE[k]}={t[k]}")
    for k, v in t.get("rg", {}).items():
        fields.append(f"{k}={v}")
    vendor = b"mktestset"
    pk = b"MULETags" + struct.pack("<I", len(vendor)) + vendor + struct.pack("<I", len(fields))
    for f in fields:
        b = f.encode()
        pk += struct.pack("<I", len(b)) + b
    serial = pages[0][14:18]
    lace = [255] * (len(pk) // 255) + [len(pk) % 255]
    tag_pages, off, first = [], 0, True
    while lace:
        seg, lace = lace[:255], lace[255:]
        n = sum(seg)
        h = bytearray(b"OggS\0" + bytes([0 if first else 1]) + struct.pack("<q", 0) + serial
                      + b"\0\0\0\0" + b"\0\0\0\0" + bytes([len(seg)]) + bytes(seg))
        tag_pages.append(h + pk[off:off + n])
        off += n
        first = False
    out = [pages[0]] + tag_pages + pages[2:]
    for seq, p in enumerate(out):
        p[18:22] = struct.pack("<I", seq)
        p[22:26] = b"\0\0\0\0"
        p[22:26] = struct.pack("<I", ogg_crc(bytes(p)))
    open(path, "wb").write(b"".join(out))


def mp4_tag(path, t, pic=None):
    from mutagen.mp4 import MP4, MP4Cover, MP4FreeForm
    f = MP4(path)
    f.delete()
    f = MP4(path)
    if pic:
        f["covr"] = [MP4Cover(pic[0], MP4Cover.FORMAT_JPEG if pic[1] == "jpg" else
                              MP4Cover.FORMAT_PNG)]
    for k, a in (("title", "\xa9nam"), ("artist", "\xa9ART"), ("album", "\xa9alb")):
        if k in t:
            f[a] = [t[k]]
    if "track" in t:
        n, _, of = t["track"].partition("/")
        f["trkn"] = [(int(n), int(of or 0))]
    for k, a in (("albumartist", "aART"), ("genre", "\xa9gen"), ("year", "\xa9day")):
        if k in t:
            f[a] = [t[k]]
    if "disc" in t:
        n, _, of = t["disc"].partition("/")
        f["disk"] = [(int(n), int(of or 0))]
    for k, v in t.get("rg", {}).items():
        f["----:com.apple.iTunes:" + k.lower()] = [MP4FreeForm(v.encode())]
    f.save()
    if pic:                                     # mutagen puts covr last: first, as for the others
        d = bytearray(open(path, "rb").read())
        i = d.find(b"ilst") - 4
        end, pos, items = i + struct.unpack_from(">I", d, i)[0], i + 8, []
        while pos < end:
            n = struct.unpack_from(">I", d, pos)[0]
            items.append(bytes(d[pos:pos + n]))
            pos += n
        items.sort(key=lambda b: b[4:8] != b"covr")
        d[i + 8:end] = b"".join(items)
        open(path, "wb").write(d)


# ---- WAV and AIFF chunks ----
def riff_chunks(d):
    pos, out = 12, []
    while pos + 8 <= len(d):
        cid, n = d[pos:pos + 4], struct.unpack_from("<I", d, pos + 4)[0]
        out.append((cid, d[pos + 8:pos + 8 + n]))
        pos += 8 + n + (n & 1)
    return out


def chunk(cid, body, be=False):
    return cid + struct.pack(">I" if be else "<I", len(body)) + body + (b"\0" if len(body) & 1
                                                                        else b"")


def wav_tag(path, t, where="before", id3=False):
    d = open(path, "rb").read()
    chunks = [c for c in riff_chunks(d) if c[0] not in (b"LIST", b"id3 ", b"ID3 ")]
    if id3:
        tag = [chunk(b"id3 ", id3v2(id3_frames(t, 3, 1), 3))]
    else:
        info = b"INFO"
        for k, cid in (("title", b"INAM"), ("artist", b"IART"), ("album", b"IPRD"),
                       ("genre", b"IGNR"), ("year", b"ICRD")):
            if k in t:
                info += chunk(cid, t[k].encode() + b"\0")
        tag = [chunk(b"LIST", info)] if t else []
    body = b""
    for cid, c in chunks:
        if cid == b"data" and where == "before":
            body += b"".join(tag)
        body += chunk(cid, c)
    if where != "before":
        body += b"".join(tag)
    open(path, "wb").write(b"RIFF" + struct.pack("<I", len(body) + 4) + b"WAVE" + body)


def aiff_tag(path, t, id3=False):
    d = open(path, "rb").read()
    pos, chunks = 12, []
    while pos + 8 <= len(d):
        cid, n = d[pos:pos + 4], struct.unpack_from(">I", d, pos + 4)[0]
        if cid not in (b"NAME", b"AUTH", b"ID3 ", b"id3 "):
            chunks.append(chunk(cid, d[pos + 8:pos + 8 + n], True))
        pos += 8 + n + (n & 1)
    if id3:
        tag = [chunk(b"ID3 ", id3v2(id3_frames(t, 4, 3), 4), True)]
    else:
        tag = [chunk(cid, t[k].encode("latin-1"), True) for k, cid in (("title", b"NAME"),
                                                                ("artist", b"AUTH")) if k in t]
    body = chunks[0] + b"".join(tag) + b"".join(chunks[1:])      # after COMM
    open(path, "wb").write(b"FORM" + struct.pack(">I", len(body) + 4) + d[8:12] + body)


# ---- the set ----
EXT = dict(wav="wav", aiff="aiff", flac="flac", mp3="mp3", vorbis="ogg", opus="opus",
           aac="m4a", alac="m4a", mpc="mpc", wavpack="wv", mule="mule")
FORMATS = [("wav", 44100, 16), ("wav", 96000, 24), ("wav", 192000, 24), ("aiff", 44100, 16),
           ("aiff", 96000, 24), ("flac", 44100, 16), ("flac", 48000, 24), ("flac", 88200, 24),
           ("flac", 96000, 24), ("flac", 176400, 24), ("flac", 192000, 24), ("mp3", 44100, 16),
           ("mp3", 48000, 16), ("vorbis", 44100, 16), ("vorbis", 96000, 16), ("opus", 48000, 16),
           ("aac", 44100, 16), ("alac", 44100, 16), ("alac", 96000, 24), ("mpc", 44100, 16),
           ("wavpack", 44100, 16), ("wavpack", 96000, 24), ("mule", 44100, 16)]
TAGGED = [("flac", 96000, 24), ("mp3", 44100, 16), ("vorbis", 44100, 16), ("opus", 48000, 16),
          ("aac", 44100, 16), ("wav", 44100, 16), ("aiff", 44100, 16), ("mpc", 44100, 16),
          ("wavpack", 44100, 16), ("mule", 44100, 16)]
COVERED = [k for k in TAGGED if k[0] not in ("wav", "aiff")]   # the formats with cover art
# WavPack's modes (ETUDE §156): name, rate, bits, channels, sox's sample encoding, wavpack's
# options; -b: hybrid (lossy, no correction file); -x6: the slowest encoding, decoded as -hh
WVMODES = [("fast", 44100, 16, 2, "signed-integer", ["-f"]),
           ("normal", 44100, 16, 2, "signed-integer", []),
           ("high", 44100, 16, 2, "signed-integer", ["-h"]),
           ("vhigh", 44100, 16, 2, "signed-integer", ["-hh"]),
           ("vhigh-x6", 44100, 16, 2, "signed-integer", ["-hh", "-x6"]),
           ("hybrid", 44100, 16, 2, "signed-integer", ["-b320"]),
           ("hybrid-24", 96000, 24, 2, "signed-integer", ["-b1000", "-h"]),
           ("mono", 44100, 16, 1, "signed-integer", ["-h"]),
           ("8bit", 44100, 8, 2, "unsigned-integer", []),
           ("24-96", 96000, 24, 2, "signed-integer", ["-h"]),
           ("24-96-vhigh", 96000, 24, 2, "signed-integer", ["-hh"]),
           ("24-192-high", 192000, 24, 2, "signed-integer", ["-h"]),
           ("24-192", 192000, 24, 2, "signed-integer", ["-hh"]),
           ("32bit", 48000, 32, 2, "signed-integer", ["-h"]),
           ("float", 48000, 32, 2, "floating-point", ["-h"])]
ALACORDER = [(16, 44100, 2, o) for o in (1, 2, 3, 4, 8, 16, 30)] + \
    [(24, 96000, 2, 8), (24, 96000, 2, 30), (16, 44100, 1, 4)]   # bits, rate, channels, order


def apev2(t, pic=None):
    """An APEv2 tag (version 2000), header and footer, for the end of the file: the cover art
    item first (binary: a file name, 0, the picture), then the text items (UTF-8)"""
    items = []
    if pic:
        items.append((b"Cover Art (Front)", b"cover." + pic[1].encode() + b"\0" + pic[0], 2))
    names = dict(title=b"Title", artist=b"Artist", album=b"Album", track=b"Track",
                 albumartist=b"Album Artist", genre=b"Genre", year=b"Year", disc=b"Disc")
    items += [(names[k], v.encode(), 0) for k, v in t.items() if k in names]
    items += [(k.encode(), v.encode(), 0) for k, v in t.get("rg", {}).items()]
    body = b"".join(struct.pack("<II", len(v), fl) + k + b"\0" + v for k, v, fl in items)

    def frame(flags):
        return b"APETAGEX" + struct.pack("<IIII", 2000, len(body) + 32, len(items), flags) + \
            bytes(8)
    return frame(0xa0000000) + body + frame(0x80000000)  # has a header; is the header


def mpc_tag(path, t, pic=None):
    with open(path, "ab") as f:
        f.write(apev2(t, pic))


def carried(kind, t):
    """The fields a format's tags here hold: WAV LIST INFO no track, album artist nor disc,
    AIFF NAME / AUTH (Latin-1) title and artist only"""
    keep = dict(wav=("title", "artist", "album", "genre", "year"),
                aiff=("title", "artist")).get(kind)
    return {k: v for k, v in t.items() if k in keep} if keep else t


def tag(kind, path, t, pic=None, **kw):
    if kind == "flac":
        flac_tag(path, t, pic and (pic[0], pic[1], pic[2]))
    elif kind == "mp3":
        d = open(path, "rb").read()
        open(path, "wb").write(id3v2(id3_frames(t, 4, 3, pic and pic[:2]), 4) + d if t or pic
                               else d)
    elif kind in ("vorbis", "opus"):
        ogg_tag(path, kind, t, pic)
    elif kind in ("aac", "alac"):
        mp4_tag(path, t, pic)
    elif kind == "wav":
        wav_tag(path, t, **kw)
    elif kind == "aiff":
        aiff_tag(path, t, **kw)
    elif kind in ("mpc", "wavpack"):
        mpc_tag(path, t, pic)                   # an APEv2 tag at the end, both
    elif kind == "mule":
        mule_tag(path, t, pic)


def noise_png(side, seed):
    """An RGB PNG of noise, stored (zlib level 0): 3 bytes a pixel, the same at every run"""
    rows = random.Random(seed).randbytes(side * side * 3)
    raw = b"".join(b"\0" + rows[y * side * 3:(y + 1) * side * 3] for y in range(side))
    pc = lambda t, b: struct.pack(">I", len(b)) + t + b + \
        struct.pack(">I", zlib.crc32(t + b))  # noqa: E731
    return b"\x89PNG\r\n\x1a\n" + pc(b"IHDR", struct.pack(">IIBBBBB", side, side, 8, 2, 0, 0, 0)) + \
        pc(b"IDAT", zlib.compress(raw, 0)) + pc(b"IEND", b"")


def cover(tmp, name):
    fmt, side = COVERS[name]
    if fmt == "png":
        return noise_png(side, side), fmt, side
    p = os.path.join(tmp, f"cover_{name}.jpg")
    run("ffmpeg", "-nostdin", "-y", "-f", "lavfi", "-i", f"testsrc2=s={side}x{side}",
        "-frames:v", "1", "-fflags", "+bitexact", "-q:v", "3", p)
    return open(p, "rb").read(), fmt, side


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("out")
    ap.add_argument("--src", default=SRC)
    ap.add_argument("--seconds", type=float, default=5)
    ap.add_argument("--only", default="formats,tags,id3,containers,covers")
    a = ap.parse_args()
    groups = a.only.split(",")
    missing = [t for t in ("sox", "flac", "lame", "oggenc", "opusenc", "ffmpeg") if not have(t)]
    if missing:
        sys.exit(f"mktestset: missing {', '.join(missing)}")
    os.makedirs(a.out, exist_ok=True)
    man = []
    with tempfile.TemporaryDirectory(prefix="mktestset_") as tmp:
        base = {}

        def fresh(kind, rate, bits):
            key = (kind, rate, bits)
            if key not in base:
                base[key] = os.path.join(tmp, f"{kind}_{rate}_{bits}.{EXT[kind]}")
                encode(kind, a.src, base[key], rate, bits, a.seconds, tmp)
            return base[key]

        def add(group, name, kind, rate, bits, t, expect="tags", pic=None, note="", **kw):
            d = os.path.join(a.out, group)
            os.makedirs(d, exist_ok=True)
            path = os.path.join(d, name)
            shutil.copyfile(fresh(kind, rate, bits), path)
            if t or pic or kw:
                tag(kind, path, t, pic, **kw)
            man.append(dict(file=f"{group}/{name}", codec=kind,
                            rate=48000 if kind == "opus" else rate, bits=bits, channels=2,
                            tags={k: v for k, v in t.items() if k != "rg"},
                            rg=t.get("rg", {}), expect=expect, size=os.path.getsize(path),
                            **({"note": note} if note else {})))

        if "formats" in groups:
            for kind, rate, bits in FORMATS:
                if missing_enc(kind):
                    print(f"mktestset: no encoder, {kind} skipped")
                    continue
                add("formats", f"{kind}-{bits}-{rate}.{EXT[kind]}", kind, rate, bits,
                    carried(kind, ASCII))
        if "alacorder" in groups:
            d = os.path.join(a.out, "alacorder")
            os.makedirs(d, exist_ok=True)
            for bits, rate, ch, order in ALACORDER:
                w = os.path.join(tmp, f"in_{rate}_{bits}.wav")
                if not os.path.exists(w):
                    pcm(a.src, w, rate, bits, a.seconds)
                name = f"alac-{bits}-{rate}-{'mono' if ch == 1 else 'stereo'}-o{order}.m4a"
                path = os.path.join(d, name)
                run("ffmpeg", "-nostdin", "-y", "-i", w, "-map_metadata", "-1", "-fflags",
                    "+bitexact", "-ac", str(ch), "-c:a", "alac", "-sample_fmt",
                    "s16p" if bits == 16 else "s32p", "-min_prediction_order", str(order),
                    "-max_prediction_order", str(order), path)
                man.append(dict(file=f"alacorder/{name}", codec="alac", rate=rate, bits=bits,
                                channels=ch, tags={}, rg={}, expect="empty",
                                size=os.path.getsize(path)))
        if "wavpack" in groups and missing_enc("wavpack"):
            print("mktestset: no wavpack, its group skipped")
        elif "wavpack" in groups:
            d = os.path.join(a.out, "wavpack")
            os.makedirs(d, exist_ok=True)
            for name, rate, bits, ch, enc, opts in WVMODES:
                w = os.path.join(tmp, f"wv_{name}.wav")
                run("sox", "-R", a.src, "-e", enc, "-b", str(bits), "-c", str(ch), w, "trim",
                    "0", str(a.seconds), "rate", "-v", str(rate),
                    *(["dither", "-s"] if bits <= 16 else []))
                path = os.path.join(d, f"wv-{name}.wv")
                run("wavpack", "-q", "-y", *opts, w, "-o", path)
                man.append(dict(file=f"wavpack/wv-{name}.wv", codec="wavpack", rate=rate,
                                bits=bits, channels=ch, tags={}, rg={}, expect="empty",
                                size=os.path.getsize(path), **({"note": "float"} if enc ==
                                                               "floating-point" else {})))
        if "tags" in groups:
            for kind, rate, bits in TAGGED:
                if missing_enc(kind):
                    continue
                for name, t in TAGSETS.items():
                    t = carried(kind, LATIN1 if kind == "aiff" and name == "unicode" else t)
                    add("tags", f"{kind}-{name}.{EXT[kind]}", kind, rate, bits, t,
                        expect="tags" if t else "empty")
        if "id3" in groups:
            mp3 = fresh("mp3", 44100, 16)
            d = os.path.join(a.out, "id3")
            os.makedirs(d, exist_ok=True)
            raw = open(mp3, "rb").read()
            U = TAGSETS["unicode"]
            cases = [  # name, tags, bytes before the audio, after it, expect, note
                ("v22-utf16", U, id3v2(id3_frames(U, 2, 1), 2), b"", "tags", ""),
                ("v23-latin1", LATIN1, id3v2(id3_frames(LATIN1, 3, 0), 3), b"", "tags", ""),
                ("v23-utf16", U, id3v2(id3_frames(U, 3, 1), 3), b"", "tags", ""),
                ("v23-exthdr", U, id3v2(id3_frames(U, 3, 1), 3, ext=True), b"", "tags", ""),
                ("v23-unsync", U, id3v2(id3_frames(U, 3, 1), 3, unsynced=True), b"", "empty",
                 "whole-tag unsynchronisation: not read (tags.c)"),
                ("v24-utf8", U, id3v2(id3_frames(U, 4, 3), 4), b"", "tags", ""),
                ("v24-utf16be", U, id3v2(id3_frames(U, 4, 2), 4), b"", "tags", ""),
                ("v24-exthdr", U, id3v2(id3_frames(U, 4, 3), 4, ext=True), b"", "tags", ""),
                ("v24-pad600k", U, id3v2(id3_frames(U, 4, 3), 4, pad=600 * 1024), b"", "tags",
                 "600 KiB of padding after the frames: the audio starts past 512 KiB"),
                ("v1-only", LATIN1, b"", id3v1(LATIN1), "tags", "ID3v1 fields: 30 bytes"),
                ("v24-title-v1", dict(LATIN1, album=LATIN1["album"]),
                 id3v2(id3_frames(dict(title=LATIN1["title"]), 4, 3), 4), id3v1(LATIN1), "tags",
                 "the title from ID3v2, the artist and album from ID3v1 (fallback)"),
                ("v23-genre-num", dict(U, genre="Classical"),
                 id3v2(id3_frames(dict(U, genre="(32)"), 3, 1), 3), b"", "tags",
                 "TCON \"(32)\": ID3v1's genre 32, read as its name"),
                ("v24-rg", TAGSETS["rg"], id3v2(id3_frames(TAGSETS["rg"], 4, 3), 4), b"", "tags",
                 "ReplayGain in TXXX"),
                ("v23-rg-utf16", TAGSETS["rg"], id3v2(id3_frames(TAGSETS["rg"], 3, 1), 3), b"",
                 "tags", "ReplayGain in TXXX, UTF-16"),
            ]
            for name, t, head, tail, expect, note in cases:
                p = os.path.join(d, f"{name}.mp3")
                open(p, "wb").write(head + raw + tail)
                man.append(dict(file=f"id3/{name}.mp3", codec="mp3", rate=44100, bits=16,
                                channels=2, tags={k: v for k, v in t.items() if k != "rg"},
                                rg=t.get("rg", {}), expect=expect, size=os.path.getsize(p),
                                **({"note": note} if note else {})))
        if "containers" in groups:
            U3 = {k: TAGSETS["unicode"][k] for k in ("title", "artist", "album")}
            add("containers", "wav-info-before.wav", "wav", 44100, 16, U3, where="before")
            add("containers", "wav-info-after.wav", "wav", 44100, 16, U3, where="after",
                note="LIST INFO after the data chunk")
            add("containers", "wav-id3.wav", "wav", 96000, 24, TAGSETS["unicode"], id3=True,
                note="an 'id3 ' chunk, ID3v2.3 UTF-16")
            add("containers", "aiff-name-auth.aiff", "aiff", 44100, 16,
                {k: LATIN1[k] for k in ("title", "artist")})
            add("containers", "aiff-id3.aiff", "aiff", 96000, 24, TAGSETS["unicode"], id3=True,
                note="an 'ID3 ' chunk, ID3v2.4 UTF-8")
            for kind in ("aac", "alac"):
                last = fresh(kind, 44100, 16)
                first = os.path.join(tmp, f"{kind}_faststart.m4a")
                run("ffmpeg", "-nostdin", "-y", "-i", last, "-c", "copy", "-map_metadata", "-1",
                    "-fflags", "+bitexact", "-movflags", "+faststart", first)
                for where, src in (("moov-last", last), ("moov-first", first)):
                    p = os.path.join(a.out, "containers", f"{kind}-{where}.m4a")
                    shutil.copyfile(src, p)
                    mp4_tag(p, TAGSETS["unicode"])
                    man.append(dict(file=f"containers/{kind}-{where}.m4a", codec=kind,
                                    rate=44100, bits=16, channels=2, tags=TAGSETS["unicode"],
                                    rg={}, expect="tags", size=os.path.getsize(p)))
        if "covers" in groups:
            for cname in COVERS:
                pic = cover(tmp, cname)
                big = len(pic[0]) > 16 * 1024 * 1024
                for kind, rate, bits in COVERED:
                    if kind == "flac" and len(pic[0]) >= 1 << 24:
                        continue                # a FLAC block holds less than 16 MiB
                    if missing_enc(kind):
                        continue
                    ogg = kind in ("vorbis", "opus")
                    add("covers", f"{kind}-cover{cname}.{EXT[kind]}", kind, rate, bits, ASCII,
                        pic=pic, expect="any" if big and not ogg else "tags",
                        note=f"{len(pic[0])} bytes of {pic[1].upper()} before the text" +
                        (" (base64 in the comment header)" if ogg else "") +
                        (", past the 16 MiB tags.c reads (Ogg: 64 MiB)" if big else ""))
    for m in man:
        m["seconds"] = a.seconds
    with open(os.path.join(a.out, "manifest.json"), "w") as f:
        json.dump(man, f, ensure_ascii=False, indent=1)
    total = sum(m["size"] for m in man)
    print(f"{a.out}: {len(man)} files, {total / 1e6:.1f} MB")


if __name__ == "__main__":
    main()
