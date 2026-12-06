#pragma once
#include "raylib.h"

// Small library of procedural set-dressing props for Game::DrawIndoorSet —
// built purely from raylib's immediate-mode primitives (DrawCube/DrawSphere/
// DrawCylinderEx, oriented with an rlPushMatrix/rlRotatef/rlPopMatrix block
// where a facing matters — same technique Weapon.cpp uses for the view-
// model), so nothing here needs loading, GPU upload, or unloading; these are
// meant to replace the flat DrawCube blockouts that stood in for furniture
// before real prop meshes existed (see karabakh_road_home_plan.md, section
// 4 "Промпт B"). `floorPos`/`basePos` is always the prop's floor-level
// contact point, not its visual centre; `yawDeg`, where present, follows the
// same plain-world-space convention DrawIndoorSet's own box() helper uses —
// it is NOT pre-rotated by the scene's originYawDeg.
namespace Props {
    // The Act I DOF focus object — an armudu (tulip-shaped) tea glass with a
    // visible tea fill, built from stacked tapered cylinder segments rather
    // than a plain box.
    void DrawArmuduGlass(Vector3 basePos, float scale = 1.f);

    void DrawTable(Vector3 floorPos, float w, float l, float legHeight, float topThickness, Color color);
    void DrawChair(Vector3 floorPos, float yawDeg, Color color);
    void DrawBench(Vector3 floorPos, float yawDeg, Color color);

    // Pole + lantern head + warm glow — replaces a bare post box plus a
    // separately-drawn glow sphere.
    void DrawStreetlamp(Vector3 basePos, float height, Color poleColor, Color glowColor);

    void DrawCrtTv(Vector3 floorPos, float yawDeg, Color bodyColor, Color screenGlow);
    void DrawHospitalBed(Vector3 floorPos, float yawDeg, Color frameColor, Color sheetColor);

    // Pole on a tripod foot + crossbar hook + hanging drip bag.
    void DrawIvStand(Vector3 basePos, float height);

    // The two Act V "anchor" props (see karabakh_road_home_plan.md, section
    // 4.3 / "Промпт C") — previously only spoken in subtitle text, never
    // physically present. Both are small close-up hero props, not
    // background dressing, so callers should only draw them during the
    // camera push that actually frames them (see Game::DrawCutscene's
    // togrul_death / act5_reunion branches).

    // Leyla's silver ring — a small torus built from short tube segments
    // around a circle, lying flat (its face normal is world +Y, as if
    // resting in an open palm). `center` is the ring's own centre, not a
    // floor contact point.
    void DrawRing(Vector3 center, float scale = 1.f, Color metalColor = { 200, 202, 206, 255 });

    // Toğrul's bloodied "Gəncə" chevron — a thin vertical patch. `pos` is
    // its centre; `yawDeg` picks which way the patch faces (world-space,
    // same convention as the rest of this file).
    void DrawChevron(Vector3 pos, float yawDeg, float scale = 1.f, Color patchColor = { 90, 40, 35, 255 });

    // ── Battlefield dressing ────────────────────────────────────────────
    // Level::PlaceProps' cover pieces used to be flat colour DrawCube
    // blockouts — the collider footprint (BoundingBox) is untouched by
    // these, only the visual; each cluster is built to roughly fill the
    // same w×d×h box it's replacing so cover still reads where the
    // (unchanged) collision box actually is. `seed` picks a deterministic
    // variant — same seed always draws the same cluster, so a prop doesn't
    // visibly "shuffle" between frames.
    void DrawRockCluster(Vector3 floorPos, float w, float d, float h, unsigned int seed);
    void DrawSandbagWall(Vector3 floorPos, float w, float d, float h, float yawDeg, unsigned int seed);
    void DrawRubblePile(Vector3 floorPos, float w, float d, float h, unsigned int seed);
    // Cracked, plaster-shedding wall; ragged top never lower than h.
    void DrawRuinWall(Vector3 floorPos, float w, float d, float h, unsigned int seed);
    // Cargo truck stand-in until M939Truck.glb is placed: 7 m along X, tilted
    // about X by rollDeg.
    void DrawTruckPlaceholder(Vector3 floorPos, float rollDeg);

    // Small non-collider scatter (Level::PlaceDecor) — pure ground clutter,
    // never checked against for movement/LOS, so density is free to be
    // generous. War-torn/arid rather than lush, matching the setting.
    void DrawBush(Vector3 basePos, float scale, unsigned int seed);
    void DrawDeadTree(Vector3 basePos, float scale, float yawDeg, unsigned int seed);
    void DrawRockSmall(Vector3 basePos, float scale, unsigned int seed);
}
