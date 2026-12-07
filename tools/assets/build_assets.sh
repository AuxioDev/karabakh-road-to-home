#!/bin/bash
# Rebuilds data/models/{characters,weapons,props} and data/textures/world from the downloaded originals.
# usage: build_assets.sh <downloads dir (models/ tex/ sky/ props/)> <ual.glb from ual.zip> <work dir>
set -e
DL=$1; UAL=$2; W=$3; H=$(cd "$(dirname "$0")" && pwd); D=$H/../../data
mkdir -p "$W" $D/models/characters $D/models/weapons $D/models/props $D/textures/world
bake() { python -I "$H/bake_gltf.py" "$@"; }
img() { powershell -NoProfile -ExecutionPolicy Bypass -File "$(cygpath -w "$H/convert_images.ps1")" -In "$(cygpath -wa "$1")" -Out "$(cygpath -wa "$2")" "${@:3}"; }
M=$DL/models

# the soldier's palette texture is embedded in his GLB
python -I - "$M/MilitaryMan_madtrollstudio.glb" "$W/mil.png" <<'P'
import sys, json, struct
b = open(sys.argv[1], 'rb').read(); n = struct.unpack('<I', b[12:16])[0]; j = json.loads(b[20:20+n].decode())
v = j['bufferViews'][j['images'][0]['bufferView']]; o = 28 + n + v.get('byteOffset', 0)
open(sys.argv[2], 'wb').write(b[o:o+v['byteLength']])
P
img "$W/mil.png" $D/models/characters/soldier_ally.png -Size 750 -Soldier ally
img "$W/mil.png" $D/models/characters/soldier_enemy.png -Size 750 -Soldier enemy
bake $M/MilitaryMan_madtrollstudio.glb $D/models/characters/soldier.glb --height 1.8 --texture $D/models/characters/soldier_enemy.png \
  --retarget "$H/soldier_clips.json" --anim "ual=$UAL" --anim "swat=$M/SWAT_Quaternius.glb"
bake $M/WomanCasual_Quaternius.glb $D/models/characters/mother.glb --height 1.65 --clips Idle=Female_Idle,Sit=Female_Sitting,StandUp=Female_Standing,Walk=Female_Walk \
  --color Skin=c89b7c --color Shirt=5d4a55 --color Pants=2f2d33 --color Hair=4b423c --color HairBase=4b423c --color Shoes=24201f --color Socks=2f2d33
# Leyla's 32x32 palette: skin, black, hair, top, jeans, shoes (rows)
python -I - "$W/leyla.png" "$H" <<'P'
import sys; sys.path.insert(0, sys.argv[2])
import numpy as np; from sky_hdr import write_png
rows = [('d2a688', 6), ('292929', 5), ('3a2a20', 6), ('7d4a50', 6), ('3e4c62', 5), ('3a3030', 4)]
a = np.concatenate([np.tile(np.array([int(c[k:k+2], 16) for k in (0, 2, 4)], np.uint8), (n, 32, 1)) for c, n in rows])
write_png(sys.argv[1], a)
P
bake $M/AnimatedWoman_Quaternius.glb $D/models/characters/leyla.glb --height 1.68 --texture "$W/leyla.png" --clips Idle,Sit=SitIdle,SitDown=Sitting,Walk=Walking,PickUp

GUN="--color Metal1=484a4d --color Metal2=525457 --color DarkPlastic=303030 --color Wood=7a4a2c --color BakeliteMag=8c4a2a --color Metal3=8a8a88 --color Black.002=101010"
bake $M/FpsRigAKM_JToastie.glb $D/models/weapons/akm_fp.glb --rot 0,-90,0 --scale 0.0389 --origin=-0.0661,0.112,0.05 $GUN --color Shirt=4f5f3e --color Skin=c99b7c --color Glove=2a2a2a
bake $M/FpsRigAKM_JToastie.glb $D/models/weapons/akm_world.glb --static --drop-node ArmModel --rot 0,-90,0 --scale 0.0389 --origin=-0.0662,-0.027,-0.14 $GUN

for p in ammo_box old_military_crate Television_01 WoodenTable_01 sofa_03; do
  MUL=1,1,1; [ $p = ammo_box ] && MUL=1.9,1.9,1.9
  img $DL/props/$p/textures/${p}_diff_1k.jpg "$W/$p.png" -Size 512 -Mul $MUL
  bake $DL/props/$p/$p.gltf $D/models/props/$p.glb --static --texture "$W/$p.png"
done
for t in sparse_grass rocky_terrain_02 brown_mud_dry rock_face_03 cracked_concrete_wall; do img $DL/tex/$t.jpg $D/textures/world/$t.png -Size 512; done
python -I "$H/sky_hdr.py" $DL/sky/overcast_soil_puresky_2k.hdr $D/textures/world/sky_overcast.png 2048
bake $D/models/M939Truck.glb $D/models/props/m939.glb --static --length 7.0 --color Body=4b5238 --color Body2=3c4230 --color BackCovering=6a6850
