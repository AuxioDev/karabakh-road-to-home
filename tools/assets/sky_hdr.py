"""Radiance .hdr equirect -> tonemapped 8-bit PNG.   python -I sky_hdr.py in.hdr out.png [width] [exposure]"""
import sys, zlib, struct
import numpy as np

def read_hdr(p):
    b = open(p, 'rb').read(); o = b.index(b'\n\n') + 2; e = b.index(b'\n', o)
    _, h, _, w = b[o:e].split(); h, w = int(h), int(w); o = e + 1
    img = np.zeros((h, w, 4), np.uint8); d = np.frombuffer(b, np.uint8)
    for y in range(h):
        if not (d[o] == 2 and d[o+1] == 2 and (int(d[o+2]) << 8 | int(d[o+3])) == w): sys.exit('only RLE scanlines supported')
        o += 4
        for c in range(4):
            x = 0
            while x < w:
                n = int(d[o]); o += 1
                if n > 128: img[y, x:x+n-128, c] = d[o]; o += 1; x += n - 128
                else: img[y, x:x+n, c] = d[o:o+n]; o += n; x += n
    return img[..., :3].astype(np.float32) * np.ldexp(1.0, img[..., 3].astype(int) - 136).astype(np.float32)[..., None]

def write_png(p, a):
    h, w, _ = a.shape
    f = np.zeros((h, w*3), np.int16); r = a.reshape(h, -1).astype(np.int16)
    f[:, :] = r; f[1:] -= r[:-1]                     # "up" filter
    raw = np.concatenate([np.full((h, 1), 2, np.uint8), (f & 255).astype(np.uint8)], 1).tobytes()
    def ch(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    open(p, 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + ch(b'IDAT', zlib.compress(raw, 9)) + ch(b'IEND', b''))

if __name__ == '__main__':
    im = read_hdr(sys.argv[1]); W = int(sys.argv[3]) if len(sys.argv) > 3 else 2048
    k = im.shape[1] // W
    if k > 1: im = im[:im.shape[0]//k*k, :W*k].reshape(im.shape[0]//k, k, W, k, 3).mean((1, 3))
    lum = im[:im.shape[0]//2] @ np.array([.2126, .7152, .0722], np.float32)
    ex = float(sys.argv[4]) if len(sys.argv) > 4 else .45 / float(np.median(lum))
    x = im * ex; x = np.clip(x * (2.51*x + .03) / (x * (2.43*x + .59) + .14), 0, 1)        # ACES fit
    s = np.where(x <= .0031308, 12.92*x, 1.055*x**(1/2.4) - .055)
    write_png(sys.argv[2], (s*255 + .5).astype(np.uint8)); print(im.shape, 'exposure', ex)
