#!/usr/bin/env python
"""Canonicalize a .glb/.gltf so raylib 5.5 can skin it.   python -I bake_gltf.py in out [options]

Why (raylib 5.5 rmodels.c):
 - LoadGLTF takes the bind pose from joint *world* transforms, but LoadModelAnimationsGLTF builds
   frames from joint *local* TRS only: any transform above the root joints (Blender's Armature:
   -90 deg X, scale x100) is lost. Here it is folded into the joints.
 - UpdateModelAnimationBones mishandles joint scale: all joints get unit scale.
 - The file's inverse bind matrices are ignored: node rest must equal the true bind pose, which is
   not always how files are exported. Here bind = mesh world * inverse(IBM), so skinning is exact.
 - A joint without a channel falls back to its rest TRS, and GetPoseAtTimeGLTF returns key 1 for
   any time past a channel's last key, and ignores 1-key channels. All clips are resampled to
   shared uniform keys whose last key lies between two raylib frames (17 ms each).
 - baseColorFactor is linear in glTF but raylib shows it raw: converted to sRGB.
Meshes are merged per material into one skinned mesh (or one static mesh with --static).
"""
import sys, os, json, struct, argparse, fnmatch
import numpy as np

CT = {5120: 'i1', 5121: 'u1', 5122: 'i2', 5123: 'u2', 5125: 'u4', 5126: 'f4'}
NC = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}

def q2m(q):
    x, y, z, w = np.asarray(q, float) / np.linalg.norm(q)
    return np.array([[1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)],
                     [2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)],
                     [2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)]])

def m2q(m):
    k = np.array([[m[0,0]-m[1,1]-m[2,2], 0, 0, 0], [m[1,0]+m[0,1], m[1,1]-m[0,0]-m[2,2], 0, 0],
                  [m[2,0]+m[0,2], m[2,1]+m[1,2], m[2,2]-m[0,0]-m[1,1], 0],
                  [m[2,1]-m[1,2], m[0,2]-m[2,0], m[1,0]-m[0,1], m[0,0]+m[1,1]+m[2,2]]]) / 3
    w, v = np.linalg.eigh(k)          # lower triangle used
    q = v[:, -1]
    return q if q[3] >= 0 else -q

def rigid(m):
    """Nearest rigid transform of an affine 4x4, plus its axis scales."""
    s = np.linalg.norm(m[:3, :3], axis=0)
    u, _, vt = np.linalg.svd(m[:3, :3])
    r = u @ vt
    if np.linalg.det(r) < 0: r = u @ np.diag([1, 1, -1]) @ vt
    o = np.eye(4); o[:3, :3] = r; o[:3, 3] = m[:3, 3]
    return o, s

def trs(t, r, s):
    m = np.eye(4); m[:3, :3] = q2m(r) * np.asarray(s); m[:3, 3] = t
    return m

def euler(xyz):
    m = np.eye(3)
    for ax, a in enumerate(np.radians(xyz)):
        c, s = np.cos(a), np.sin(a)
        r = np.eye(3); i, j = [(1, 2), (2, 0), (0, 1)][ax]
        r[i, i] = r[j, j] = c; r[i, j] = -s; r[j, i] = s
        m = r @ m
    return m

class Gltf:
    def __init__(self, path):
        self.dir = os.path.dirname(os.path.abspath(path))
        b = open(path, 'rb').read(); blob = None
        if b[:4] == b'glTF':
            o = 12
            while o < len(b):
                n, t = struct.unpack('<II', b[o:o+8]); d = b[o+8:o+8+n]; o += 8 + n
                if t == 0x4E4F534A: self.j = json.loads(d.decode('utf8'))
                elif t == 0x004E4942: blob = d
        else: self.j = json.loads(b.decode('utf8'))
        self.buf = [self.read(x['uri']) if 'uri' in x else blob for x in self.j['buffers']]
        N = self.j['nodes']; self.parent = {c: i for i, n in enumerate(N) for c in n.get('children', [])}

    def read(self, uri):
        p = os.path.abspath(os.path.join(self.dir, uri))
        if ':' in uri or os.path.commonpath([p, self.dir]) != self.dir: sys.exit('refusing uri ' + uri[:80])
        return open(p, 'rb').read()

    def view(self, i):
        v = self.j['bufferViews'][i]; o = v.get('byteOffset', 0)
        return self.buf[v['buffer']][o:o+v['byteLength']], v.get('byteStride')

    def acc(self, i):
        a = self.j['accessors'][i]
        if 'sparse' in a: sys.exit('sparse accessor unsupported')
        d, stride = self.view(a['bufferView'])
        dt = np.dtype('<' + CT[a['componentType']]); nc = NC[a['type']]; n = a['count']
        raw = np.ndarray((n, nc), dt, d, a.get('byteOffset', 0), (stride or dt.itemsize*nc, dt.itemsize))
        out = raw.astype(np.float64 if dt.kind == 'f' else np.int64)
        if a.get('normalized'): out = out / float(np.iinfo(dt).max)
        return out

    def local(self, i, over=None):
        n = self.j['nodes'][i]
        if 'matrix' in n: return np.array(n['matrix'], float).reshape(4, 4).T
        o = (over or {}).get(i, {})
        return trs(o.get('translation', n.get('translation', [0, 0, 0])), o.get('rotation', n.get('rotation', [0, 0, 0, 1])),
                   o.get('scale', n.get('scale', [1, 1, 1])))

    def world(self, i, over=None, cache=None):
        cache = {} if cache is None else cache
        if i not in cache:
            m = self.local(i, over)
            cache[i] = self.world(self.parent[i], over, cache) @ m if i in self.parent else m
        return cache[i]

def sample(path, t, v, x):
    if x <= t[0] or len(t) == 1: return v[0]
    if x >= t[-1]: return v[-1]
    i = int(np.searchsorted(t, x, 'right')) - 1
    f = (x - t[i]) / (t[i+1] - t[i]); a, b = v[i], v[i+1]
    if path != 'rotation': return a + (b - a) * f
    d = a @ b
    if d < 0: b, d = -b, -d
    if d > .9995: q = a + (b - a) * f
    else:
        th = np.arccos(d); q = (np.sin((1-f)*th)*a + np.sin(f*th)*b) / np.sin(th)
    return q / np.linalg.norm(q)

def srgb(c): return [(12.92*x if x <= .0031308 else 1.055*x**(1/2.4) - .055) for x in c]

class Writer:
    def __init__(self): self.b = bytearray(); self.views = []; self.accs = []
    def view(self, data, target=None):
        while len(self.b) % 4: self.b += b'\0'
        v = {'buffer': 0, 'byteOffset': len(self.b), 'byteLength': len(data)}
        if target: v['target'] = target
        self.b += data; self.views.append(v); return len(self.views) - 1
    def acc(self, arr, typ, dt, target=None, mm=False):
        arr = np.ascontiguousarray(arr, '<' + dt)
        a = {'bufferView': self.view(arr.tobytes(), target), 'componentType': [k for k in CT if CT[k] == dt][0],
             'count': len(arr), 'type': typ}
        if mm:
            r = arr.reshape(len(arr), -1); a['min'] = [float(x) for x in r.min(0)]; a['max'] = [float(x) for x in r.max(0)]
        self.accs.append(a); return len(self.accs) - 1

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('src'); ap.add_argument('dst')
    ap.add_argument('--static', action='store_true', help='no skin: bake the bind pose')
    ap.add_argument('--clips', help='comma list of names without prefix; "new=old" renames; default all')
    ap.add_argument('--height', type=float, help='scale the bind-pose height (Y) to this many meters')
    ap.add_argument('--length', type=float, help='scale the longest axis to this many meters')
    ap.add_argument('--scale', type=float, default=1.0)
    ap.add_argument('--rot', default='0,0,0', help='euler degrees XYZ, applied before scaling')
    ap.add_argument('--origin', default='feet', help='feet | center | keep | x,y,z in output meters')
    ap.add_argument('--color', action='append', default=[], help='Material=RRGGBB (sRGB)')
    ap.add_argument('--drop-material', action='append', default=[])
    ap.add_argument('--drop-node', action='append', default=[], help='mesh node name glob')
    ap.add_argument('--linear-color', action='store_true', help='do not convert baseColorFactor to sRGB')
    ap.add_argument('--texture', help='replacement image for base color textures (png)')
    ap.add_argument('--retarget', help='json spec: clips copied from other humanoid rigs, optional two-handed rifle pose')
    ap.add_argument('--anim', action='append', default=[], help='name=path of a glb the retarget spec refers to')
    a = ap.parse_args()
    g = Gltf(a.src); j = g.j; N = j['nodes']
    mesh_nodes = [i for i, n in enumerate(N) if 'mesh' in n and not any(fnmatch.fnmatch(n.get('name', ''), p) for p in a.drop_node)]
    skins = j.get('skins', [])
    skinned = not a.static and bool(skins)
    W = {i: g.world(i) for i in range(len(N))}

    spec = None
    # joints, parents first
    joints, bind = [], {}
    if skins:
        src = skins[0]['joints']
        if any(s['joints'] != src for s in skins): sys.exit('skins with different joint lists unsupported')
        def depth(i): return 1 + depth(g.parent[i]) if i in g.parent else 0
        joints = sorted(src, key=depth)
        remap = np.array([joints.index(i) for i in src])
        err = 0
        for mi in mesh_nodes:
            if 'skin' not in N[mi]: continue
            ibm = g.acc(skins[N[mi]['skin']]['inverseBindMatrices']).reshape(-1, 4, 4).transpose(0, 2, 1)
            for k, jn in enumerate(src):
                b = W[mi] @ np.linalg.inv(ibm[k])
                if jn in bind: err = max(err, np.abs(rigid(bind[jn])[0] - rigid(b)[0]).max())
                else: bind[jn] = b
        ext = np.ptp([bind[k][:3, 3] for k in joints], axis=0).max()
        print('joints %d; bind disagreement between skins %.4g (skeleton size %.3g)' % (len(joints), err, ext))
        rest = max(np.abs(W[k][:3, 3] - bind[k][:3, 3]).max() for k in joints)
        print('rest vs bind joint offset %.4g, relative %.3f' % (rest, rest / ext))

    # geometry in world space at bind, per material
    prims = {}
    for mi in mesh_nodes:
        M = W[mi]; Nm = np.linalg.inv(M[:3, :3]).T
        for p in j['meshes'][N[mi]['mesh']]['primitives']:
            if p.get('mode', 4) != 4: continue
            mat = p.get('material')
            mname = j['materials'][mat]['name'] if mat is not None else ''
            if mname in a.drop_material: continue
            at = p['attributes']; v = g.acc(at['POSITION'])
            n = g.acc(at['NORMAL']) if 'NORMAL' in at else np.zeros_like(v)
            idx = g.acc(p['indices']).ravel() if 'indices' in p else np.arange(len(v))
            v = v @ M[:3, :3].T + M[:3, 3]; n = n @ Nm.T
            n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
            if np.linalg.det(M[:3, :3]) < 0: idx = idx.reshape(-1, 3)[:, ::-1].ravel()
            uv = g.acc(at['TEXCOORD_0']) if 'TEXCOORD_0' in at else np.zeros((len(v), 2))
            if skinned and 'skin' in N[mi]:
                jo = remap[g.acc(at['JOINTS_0'])]; we = g.acc(at['WEIGHTS_0'])
                if 'JOINTS_1' in at: print('WARNING: >4 influences dropped in', N[mi].get('name'))
                jo[we <= 0] = 0; we = we / np.maximum(we.sum(1, keepdims=True), 1e-9)
            else:
                # rigid mesh hung on a joint (or nothing)
                x = mi
                while x in g.parent and x not in joints: x = g.parent[x]
                jo = np.zeros((len(v), 4), int); we = np.zeros((len(v), 4)); we[:, 0] = 1
                if x in joints: jo[:, 0] = joints.index(x)
            prims.setdefault(mat, []).append((v, n, uv, idx, jo, we))

    # similarity G: world -> output meters
    allv = np.concatenate([p[0] for L in prims.values() for p in L])
    R = euler([float(x) for x in a.rot.split(',')])
    rv = allv @ R.T; lo, hi = rv.min(0), rv.max(0)
    s = a.scale
    if a.height: s = a.height / (hi[1] - lo[1])
    if a.length: s = a.length / (hi - lo).max()
    c = (lo + hi) / 2 * s
    t = {'feet': np.array([-c[0], -lo[1]*s, -c[2]]), 'center': -c, 'keep': np.zeros(3)}.get(a.origin)
    if t is None: t = -np.array([float(x) for x in a.origin.split(',')])
    if a.origin == 'feet' and skinned: t[[0, 2]] = 0     # keep the character's own axis
    G = np.eye(4); G[:3, :3] = R * s; G[:3, 3] = t
    print('scale %.5g; bounds' % s, np.round(lo*s+t, 4).tolist(), np.round(hi*s+t, 4).tolist())

    w = Writer(); out = {'asset': {'version': '2.0', 'generator': 'bake_gltf.py'}, 'scene': 0}
    # materials (order kept: raylib index = glTF index + 1)
    colors = dict(x.split('=') for x in a.color)
    used = [m for m in sorted(prims, key=lambda x: -1 if x is None else x) if m is not None]
    mats, images, texs, img_of = [], [], [], {}
    for m in used:
        sm = j['materials'][m]; pb = sm.get('pbrMetallicRoughness', {}); col = pb.get('baseColorFactor', [1, 1, 1, 1])
        if sm.get('name') in colors:
            h = colors[sm['name']]; col = [(int(h[k:k+2], 16) + .5) / 255 for k in (0, 2, 4)] + [1]
        elif not a.linear_color and 'baseColorTexture' not in pb: col = srgb(col[:3]) + [col[3]]
        o = {'name': sm.get('name', 'mat%d' % m), 'pbrMetallicRoughness': {'baseColorFactor': [round(min(x, 1), 5) for x in col], 'metallicFactor': 0.0, 'roughnessFactor': 1.0}}
        if 'baseColorTexture' in pb:
            si = j['textures'][pb['baseColorTexture']['index']]['source']
            if si not in img_of:
                im = j['images'][si]
                data = open(a.texture, 'rb').read() if a.texture else (g.view(im['bufferView'])[0] if 'bufferView' in im else g.read(im['uri']))
                mime = 'image/png' if data[:4] == b'\x89PNG' else 'image/jpeg'
                if mime != 'image/png': print('WARNING: JPEG texture, raylib here cannot read it: use --texture x.png')
                images.append({'bufferView': w.view(data), 'mimeType': mime}); texs.append({'source': len(images)-1}); img_of[si] = len(texs)-1
            o['pbrMetallicRoughness']['baseColorTexture'] = {'index': img_of[si]}
        mats.append(o)
    prim_out = []
    for m in sorted(prims, key=lambda x: -1 if x is None else x):
        off = 0; V, No, UV, I, J, We = [], [], [], [], [], []
        for v, n, uv, idx, jo, we in prims[m]:
            V.append(v @ G[:3, :3].T + G[:3, 3]); No.append(n @ R.T); UV.append(uv); I.append(idx + off); J.append(jo); We.append(we); off += len(v)
        if off > 65535: sys.exit('more than 65535 vertices in one material (raylib indices are u16)')
        cat = np.concatenate
        at = {'POSITION': w.acc(cat(V), 'VEC3', 'f4', 34962, True), 'NORMAL': w.acc(cat(No), 'VEC3', 'f4', 34962)}
        if m is not None and 'baseColorTexture' in mats[used.index(m)]['pbrMetallicRoughness']:
            at['TEXCOORD_0'] = w.acc(cat(UV), 'VEC2', 'f4', 34962)
        if skinned:
            at['JOINTS_0'] = w.acc(cat(J), 'VEC4', 'u1', 34962); at['WEIGHTS_0'] = w.acc(cat(We), 'VEC4', 'f4', 34962)
        p = {'attributes': at, 'indices': w.acc(cat(I), 'SCALAR', 'u2', 34963), 'mode': 4}
        if m is not None: p['material'] = used.index(m)
        prim_out.append(p)
        print('mesh %d: material %s, %d verts, %d tris' % (len(prim_out)-1, p.get('material', -1) if m is None else mats[used.index(m)]['name'], off, len(cat(I))//3))
    out['meshes'] = [{'primitives': prim_out}]
    nodes = [{'name': 'mesh', 'mesh': 0}]; roots = [0]

    if skinned:
        nodes[0]['skin'] = 0
        par = [joints.index(g.parent[k]) if g.parent.get(k) in joints else -1 for k in joints]
        # a joint whose parent chain passes through a non-joint becomes a child of the nearest joint
        for i, k in enumerate(joints):
            x = g.parent.get(k)
            while x is not None and x not in joints: x = g.parent.get(x)
            par[i] = joints.index(x) if x is not None else -1
        B = [rigid(G @ bind[k])[0] for k in joints]
        def to_local(X): return [X[i] if par[i] < 0 else np.linalg.inv(X[par[i]]) @ X[i] for i in range(len(X))]
        L = to_local(B)
        for i, k in enumerate(joints):
            nodes.append({'name': N[k].get('name', 'j%d' % i), 'translation': [float(x) for x in L[i][:3, 3]], 'rotation': [float(x) for x in m2q(L[i][:3, :3])]})
        for i in range(len(joints)):
            if par[i] < 0: roots.append(1 + i)
            else: nodes[1 + par[i]].setdefault('children', []).append(1 + i)
        ibm = np.stack([np.linalg.inv(b).T for b in B]).reshape(-1, 16)
        ibm[:, [3, 7, 11]] = 0; ibm[:, 15] = 1
        out['skins'] = [{'joints': [1 + i for i in range(len(joints))], 'inverseBindMatrices': w.acc(ibm, 'MAT4', 'f4')}]

        want = None
        if a.clips is not None: want = dict((x.split('=') if '=' in x else (x, x)) for x in a.clips.split(',') if x)
        spec = json.load(open(a.retarget)) if a.retarget else None
        paths = dict(x.split('=', 1) for x in a.anim); gl = {k: Gltf(p) for k, p in paths.items()}
        todo = []          # (clip name, source gltf, animation, spec entry)
        for an in j.get('animations', []):
            short = an.get('name', 'clip').split('|')[-1]
            if want is None: todo.append((short, g, an, None))
            else: todo += [(k, g, an, None) for k in want if want[k] == short]
        for e in (spec or {}).get('clips', []):
            sg = gl[e['src']]
            hit = [x for x in sg.j['animations'] if x.get('name', '').split('|')[-1] == e['from']]
            if not hit: sys.exit('no clip %s in %s' % (e['from'], e['src']))
            todo.append((e['name'], sg, hit[0], e))
        anims = []
        for new, sg, an, entry in todo:
            short = new
            ch = [(c['target']['node'], c['target']['path'], sg.acc(an['samplers'][c['sampler']]['input']).ravel(), sg.acc(an['samplers'][c['sampler']]['output'])) for c in an['channels'] if c['target']['path'] != 'weights']
            for n, p, t_, v_ in ch:
                if p == 'scale' and np.abs(v_ - 1).max() > .01: print('  %s: scale channel on %s deviates from 1 by %.3f: DROPPED' % (short, sg.j['nodes'][n].get('name'), np.abs(v_ - 1).max()))
            t0 = min(c[2][0] for c in ch); dur = max(c[2][-1] for c in ch) - t0
            frames = max(2, int(round(dur * 1000 / 17)))           # raylib frame = 17 ms
            times = list(np.arange(0, frames, 2) * .017) + [(frames + .5) * .017]
            poses, maxdev = [], 0
            if entry:
                poses = retarget(g, sg, joints, par, B, spec['maps'][entry['src']], ch, [min(x, dur) + t0 for x in times], L)
                name = [N[k].get('name') for k in joints]
                Xs = []
                for loc in poses:
                    X = []
                    for i in range(len(joints)): X.append(loc[i] if par[i] < 0 else X[par[i]] @ loc[i])
                    if entry.get('inplace'): X = [np.array([[1,0,0,-X[0][0,3]+B[0][0,3]],[0,1,0,0],[0,0,1,-X[0][2,3]+B[0][2,3]],[0,0,0,1]]) @ x for x in X]
                    Xs.append(X)
                if entry.get('rifle'): Xs = [rifle_pose(X, B, L, par, name, spec['rifle'], entry['rifle'], x) for X, x in zip(Xs, times)]
                # same height correction for the whole clip: lowest sole touches y = 0
                if entry.get('ground', True):
                    soles = [i for i, n in enumerate(name) if n in spec['soles']]
                    low = min(X[i][1, 3] - B[i][1, 3] for X in Xs for i in soles)
                    for X in Xs:
                        for x in X: x[1, 3] -= low
                    print('  %s: height correction %.3f m' % (new, -low))
                poses = [to_local(X) for X in Xs]
            else:
                for x in times:
                    over = {}
                    for n, p, t_, v_ in ch:
                        if p != 'scale': over.setdefault(n, {})[p] = sample(p, t_, v_, min(x, dur) + t0)
                    cache = {}; X = []
                    for k in joints:
                        m, sc = rigid(G @ sg.world(k, over, cache)); X.append(m); maxdev = max(maxdev, np.ptp(sc) / sc.max())
                    poses.append(to_local(X))
            if maxdev > .02: print('  %s: non-uniform joint scale %.3f' % (short, maxdev))
            T = w.acc(np.array(times), 'SCALAR', 'f4', None, True); chans, sam = [], []
            T2 = w.acc(np.array([0, times[-1]]), 'SCALAR', 'f4', None, True)
            for i in range(len(joints)):
                tr = np.array([p[i][:3, 3] for p in poses]); qs = [m2q(p[i][:3, :3]) for p in poses]
                for q in range(1, len(qs)):
                    if qs[q] @ qs[q-1] < 0: qs[q] = -qs[q]
                qs = np.array(qs)
                q0 = np.array(nodes[1+i]['rotation']); t00 = np.array(nodes[1+i]['translation'])
                for path, v, ref, typ in (('translation', tr, t00, 'VEC3'), ('rotation', qs, q0, 'VEC4')):
                    const = np.abs(v - v[0]).max() < 1e-5
                    if const and np.abs(v[0] - ref).max() < 1e-5: continue
                    sam.append({'input': T2 if const else T, 'output': w.acc(v[[0, -1]] if const else v, typ, 'f4'), 'interpolation': 'LINEAR'})
                    chans.append({'sampler': len(sam)-1, 'target': {'node': 1+i, 'path': path}})
            # raylib reads the clip length from the channels, at least one must use T
            if chans:
                sam[0] = dict(sam[0]); anims.append({'name': new, 'channels': chans, 'samplers': sam})
                print('clip %-20s %.3f s, %d raylib frames, %d channels' % (new, dur, frames + 1, len(chans)))
        if anims: out['animations'] = anims
        if spec and 'attach' in spec.get('rifle', {}): print('rifle in hand joint: t %s q(xyzw) %s; arm reach (1 = fully stretched) %s' % (spec['rifle']['attach'] + (spec['rifle']['reach'],)))
        if want:
            miss = [k for k in want if k not in [x['name'] for x in anims]]
            if miss: sys.exit('clips not found: %s' % miss)
    out['nodes'] = nodes; out['scenes'] = [{'nodes': roots}]
    if mats: out['materials'] = mats
    if images: out['images'], out['textures'] = images, texs
    out['accessors'], out['bufferViews'] = w.accs, w.views
    while len(w.b) % 4: w.b += b'\0'
    out['buffers'] = [{'byteLength': len(w.b)}]
    js = json.dumps(out, separators=(',', ':')).encode(); js += b' ' * (-len(js) % 4)
    with open(a.dst, 'wb') as f:
        f.write(struct.pack('<4sII', b'glTF', 2, 28 + len(js) + len(w.b)) + struct.pack('<II', len(js), 0x4E4F534A) + js + struct.pack('<II', len(w.b), 0x004E4942) + w.b)
    print('->', a.dst, os.path.getsize(a.dst), 'bytes')

def align_rot(d, e):
    d = d / np.linalg.norm(d); e = e / np.linalg.norm(e); v = np.cross(d, e)
    K = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]])
    return np.eye(3) + K + K @ K / (1 + d @ e + 1e-9)

def axis_rot(a, deg):
    a = a / np.linalg.norm(a); t = np.radians(deg)
    K = np.array([[0, -a[2], a[1]], [a[2], 0, -a[0]], [-a[1], a[0], 0]])
    return np.eye(3) + np.sin(t) * K + (1 - np.cos(t)) * K @ K

def frame(f, palm):
    f = f / np.linalg.norm(f); palm = palm - f * (palm @ f); palm /= np.linalg.norm(palm)
    return np.stack([f, palm, np.cross(f, palm)], 1)

def rifle_pose(X, B, L, par, name, cfg, mode, time):
    """Replace the arms with a two-handed rifle hold (two-bone IK). X, B: world joint matrices, +Z forward, +X left."""
    X = [x.copy() for x in X]; m = cfg[mode]; J = {k: name.index(v) for k, v in cfg['joints'].items()}
    def sub(i):
        o = [i]
        for k in range(len(par)):
            if par[k] in o: o.append(k)      # parents first
        return o
    def turn(i, R):
        p = X[i][:3, 3].copy(); M = np.eye(4); M[:3, :3] = R; M[:3, 3] = p - R @ p
        for k in sub(i): X[k] = M @ X[k]
    if m.get('square'):          # cancel the source clip's own torso rotation
        D = X[J['chest']][:3, :3] @ B[J['chest']][:3, :3].T
        turn(J['chest'], axis_rot(np.array([1., 0, 0]), m.get('lean', 0)) @ D.T)
        D = X[J['neck']][:3, :3] @ B[J['neck']][:3, :3].T
        turn(J['neck'], D.T)
        D = X[J['head']][:3, :3] @ B[J['head']][:3, :3].T; turn(J['head'], D.T)
    for k, f in (('spine', .4), ('chest', .6)): turn(J[k], axis_rot(np.array([0, 1., 0]), m['blade'] * f))
    turn(J['neck'], axis_rot(np.array([0, 1., 0]), -m['blade']))
    if m.get('cheek'): turn(J['neck'], axis_rot(np.array([0, 0, 1.]), m['cheek']))
    C = X[J['chest']] @ np.linalg.inv(B[J['chest']])
    f = np.array(m['dir'], float); f /= np.linalg.norm(f)
    if m.get('local'): f = C[:3, :3] @ f
    up = np.array([0, 1., 0]); left = np.cross(up, f); left /= np.linalg.norm(left); up = np.cross(f, left)
    Rr = np.stack([left, up, f], 1)           # rifle axes: +X left, +Y up, +Z barrel
    if m.get('roll'): Rr = Rr @ axis_rot(np.array([0, 0, 1.]), m['roll'])
    for k in ('clavR', 'clavL'): X[J[k]] = C @ B[J[k]]
    for k in ('armR', 'armL'): X[J[k]] = X[par[J[k]]] @ L[J[k]]
    if m.get('local'): P = C[:3, :3] @ np.array(m['pos']) + C[:3, 3]
    else: P = X[J['chest']][:3, 3] + np.array(m['pos']) - B[J['chest']][:3, 3]
    if m.get('kick'): P = P - f * m['kick'] * np.exp(-time / .06) ; Rr = Rr @ axis_rot(np.array([1., 0, 0]), -m['kick'] * 60 * np.exp(-time / .08))
    for side in 'RL':
        h, e, s = J['hand' + side], J['fore' + side], J['arm' + side]
        fing = [k for k in sub(h) if k != h]; bases = [k for k in fing if par[k] == h]
        fd = np.mean([B[k][:3, 3] for k in bases], 0) - B[h][:3, 3]
        thumb = [k for k in bases if np.linalg.norm(B[k][:3, 3] - B[h][:3, 3]) < .75 * max(np.linalg.norm(B[q][:3, 3] - B[h][:3, 3]) for q in bases)]
        fd = np.mean([B[k][:3, 3] for k in bases if k not in thumb], 0) - B[h][:3, 3]
        hc = cfg['hold' + side]
        Hb = frame(fd, np.array([0, -1., 0])); Ht = frame(np.array(hc['fingers'], float), np.array(hc['palm'], float))
        Rh = Rr @ Ht @ Hb.T                   # delta from bind orientation
        W = P + Rr @ np.array(hc['wrist'], float)
        S = X[s][:3, 3]; l1 = np.linalg.norm(B[e][:3, 3] - B[s][:3, 3]); l2 = np.linalg.norm(B[h][:3, 3] - B[e][:3, 3])
        d = W - S; dist = np.linalg.norm(d)
        cfg.setdefault('reach', {}).setdefault(mode, {}); cfg['reach'][mode][side] = max(cfg['reach'][mode].get(side, 0), dist / (l1 + l2))
        dist = min(dist, (l1 + l2) * .999); u = d / np.linalg.norm(d)
        pole = C[:3, :3] @ np.array(m['pole' + side], float); pole -= u * (pole @ u); pole /= np.linalg.norm(pole)
        ca = (l1*l1 + dist*dist - l2*l2) / (2*l1*dist)
        E = S + l1 * (u * ca + pole * np.sqrt(max(0, 1 - ca*ca))); Wr = S + u * dist
        rot = C[:3, :3]
        X[s][:3, :3] = align_rot(rot @ (B[e][:3, 3] - B[s][:3, 3]), E - S) @ rot @ B[s][:3, :3]
        X[e][:3, :3] = align_rot(rot @ (B[h][:3, 3] - B[e][:3, 3]), Wr - E) @ rot @ B[e][:3, :3]; X[e][:3, 3] = E
        X[h][:3, :3] = Rh @ B[h][:3, :3]; X[h][:3, 3] = Wr
        ax = np.cross(Hb[:, 0], Hb[:, 1]); acc = {h: np.eye(3)}
        for k in fing:
            c = hc['thumb'] if (k in thumb or par[k] in thumb or par[par[k]] in thumb) else hc['curl']
            Q = acc[par[k]] @ axis_rot(ax, c); acc[k] = Q
            X[k][:3, :3] = Rh @ Q @ B[k][:3, :3]
            X[k][:3, 3] = (X[par[k]] @ L[k])[:3, 3]
        if side == 'R':
            Rm = np.eye(4); Rm[:3, :3] = Rr; Rm[:3, 3] = P; A = np.linalg.inv(X[h]) @ Rm
            cfg['attach'] = (np.round(A[:3, 3], 4).tolist(), np.round(m2q(A[:3, :3]), 4).tolist())
    return X

def retarget(g, sg, joints, par, B, mapping, ch, times, L):
    """Copy humanoid motion between different skeletons: per-joint world rotation delta from the bind
    pose, after aligning the target's bind bone directions with the source's. Root: scaled offset."""
    name = [g.j['nodes'][k].get('name') for k in joints]
    sidx = {n.get('name'): i for i, n in enumerate(sg.j['nodes'])}
    sk = sg.j['skins'][0]['joints']
    mn = [i for i, n in enumerate(sg.j['nodes']) if n.get('skin') is not None][0]
    ibm = sg.acc(sg.j['skins'][sg.j['nodes'][mn]['skin']]['inverseBindMatrices']).reshape(-1, 4, 4).transpose(0, 2, 1)
    Wm = sg.world(mn)
    sb = {n: rigid(Wm @ np.linalg.inv(ibm[i]))[0] for i, n in enumerate(sk)}
    smap = {i: sidx[mapping[n]] for i, n in enumerate(name) if n in mapping}
    child = {}
    for i in smap:
        x = par[i]
        while x >= 0 and x not in smap: x = par[x]
        if x >= 0: child.setdefault(x, []).append(i)
    align = {}
    for i in smap:
        R = np.eye(3); c = child.get(i, [])
        if len(c) == 1:
            d = B[c[0]][:3, 3] - B[i][:3, 3]; e = sb[smap[c[0]]][:3, 3] - sb[smap[i]][:3, 3]
            d /= np.linalg.norm(d); e /= np.linalg.norm(e)
            v = np.cross(d, e); cs = d @ e
            K = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]])
            R = np.eye(3) + K + K @ K / (1 + cs)
        align[i] = R
    for i in smap:            # leaves (hands, feet) follow the parent's alignment
        if not child.get(i):
            x = par[i]
            while x >= 0 and x not in smap: x = par[x]
            if x >= 0: align[i] = align[x]
    root = [i for i in smap if par[i] < 0][0]
    ratio = B[root][1, 3] / sb[smap[root]][1, 3]
    out = []
    for x in times:
        over = {}
        for n, p, t_, v_ in ch:
            if p != 'scale': over.setdefault(n, {})[p] = sample(p, t_, v_, x)
        cache = {}; X = []; loc = []
        for i in range(len(joints)):
            base = L[i] if par[i] < 0 else X[par[i]] @ L[i]
            m = base.copy()
            if i in smap:
                S = rigid(sg.world(smap[i], over, cache))[0]
                m[:3, :3] = S[:3, :3] @ sb[smap[i]][:3, :3].T @ align[i] @ B[i][:3, :3]
                if i == root: m[:3, 3] = B[i][:3, 3] + (S[:3, 3] - sb[smap[i]][:3, 3]) * ratio
            X.append(m); loc.append(m if par[i] < 0 else np.linalg.inv(X[par[i]]) @ m)
        out.append(loc)
    return out

if __name__ == '__main__': main()
