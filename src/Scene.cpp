#include "Scene.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <random>
#include <string>

#include <glm/gtc/matrix_transform.hpp>

#include "Easing.h"
#include "EscapeTuning.h"
#include "Primitives.h"
#include "ProceduralTexture.h"

namespace
{
    // Working copies of the Phase 4 material table, with Phase 5 texture maps
    // attached. Filled by initMaterials() before the tree is built, so every
    // add() call site below stays unchanged.
    Material kGold      = Materials::gold;
    Material kBrass     = Materials::brass;
    Material kStone     = Materials::stone;
    Material kDarkStone = Materials::darkStone;
    Material kSandstone = Materials::sandstone;
    Material kFloor     = Materials::floorStone;
    Material kSnake     = Materials::snakeScale;
    Material kFlesh     = Materials::flesh;
    Material kHeart     = Materials::heart;
    Material kDjinn     = Materials::djinnEnergy;
    Material kFlame     = Materials::flame;
    Material kCloth     = Materials::cloth;
    Material kFeather   = Materials::feather;
    Material kEye       = Materials::eye;
    Material kTreasure  = Materials::treasure;

    // --- the heart's journey ------------------------------------------------
    // The heart is a child of the left pan for its whole life, so it inherits
    // the tilt once placed without any reparenting. These are both expressed
    // in the pan's local space.
    //
    // That works because the pan's local space equals world space up to a
    // translation while the beam is level - the arm node divides out the
    // beam's scale, and Placing always runs with the beam at rest.
    const glm::vec3 kHeartHome{ 2.09f, -1.15f, 6.60f };   // in the traveller's hands
    const glm::vec3 kHeartRest{ 0.00f,  0.35f, 0.00f };   // seated on the pan
    constexpr float kHeartArcHeight = 1.7f;

    // The treasure's resting place: clear floor just in front of the scale.
    // NOT on the scale itself - its base is a cylinder of radius 1.3 and the
    // jewel would sit inside it.
    const glm::vec3 kTreasureSpot{ 0.0f, 0.0f, 0.8f };
    constexpr float kTreasureJewelY = 1.35f;
    constexpr float kTreasureSunkY  = -1.9f;   // far enough down to be hidden

    // Feet to the top of the head. The petrification front travels this far.
    constexpr float kTravellerHeight = 3.0f;

    SceneNode* add(SceneNode* parent, const char* name, const Mesh* mesh,
                   const glm::vec3& position, const glm::vec3& scale,
                   const Material& material)
    {
        SceneNode* node = parent->createChild(name);
        node->mesh     = mesh;
        node->position = position;
        node->scale    = scale;
        node->material = material;
        return node;
    }
}

void Scene::buildTextures()
{
    auto upload = [](Texture& texture, const Procedural::Image& image)
    {
        texture.createFromPixels(image.width, image.height, image.channels,
                                 image.pixels.data());
    };

    // Kept on the CPU so the normal maps can be derived from them.
    const Procedural::Image sandstoneImage = Procedural::sandstone(256);
    const Procedural::Image stoneImage     = Procedural::roughStone(256);
    const Procedural::Image snakeImage     = Procedural::snakeScales(256);

    upload(m_textures.sandstone,     sandstoneImage);
    upload(m_textures.floorTiles,    Procedural::floorTiles(256));
    upload(m_textures.gold,          Procedural::goldBrushed(256));
    upload(m_textures.brass,         Procedural::brassPatina(256));
    upload(m_textures.brassSpecular, Procedural::brassSpecular(256));
    upload(m_textures.stone,         stoneImage);
    upload(m_textures.stoneSpecular, Procedural::stoneSpecular(256));
    upload(m_textures.snake,         snakeImage);
    upload(m_textures.snakeSpecular, Procedural::snakeSpecular(256));

    // Relief derived from each diffuse map's own luminance, so the lighting
    // response lines up exactly with the pattern you can see.
    upload(m_textures.sandstoneNormal,
           Procedural::normalFromLuminance(sandstoneImage, 2.2f));
    upload(m_textures.stoneNormal,
           Procedural::normalFromLuminance(stoneImage, 2.0f));
    upload(m_textures.snakeNormal,
           Procedural::normalFromLuminance(snakeImage, 3.4f));

    // --- attach maps to the material palette --------------------------------
    kSandstone.diffuseMap = &m_textures.sandstone;
    kSandstone.normalMap  = &m_textures.sandstoneNormal;
    kSandstone.uvScale    = { 6.0f, 2.0f };   // walls are long and not tall

    kFloor.diffuseMap = &m_textures.floorTiles;
    kFloor.uvScale    = { 5.0f, 5.0f };

    kGold.diffuseMap = &m_textures.gold;

    // The brass pair is the clearest specular-map demo in the scene: the
    // diffuse turns green where verdigris sits, and the specular map kills
    // the highlight in exactly those patches.
    kBrass.diffuseMap  = &m_textures.brass;
    kBrass.specularMap = &m_textures.brassSpecular;

    kStone.diffuseMap  = &m_textures.stone;
    kStone.specularMap = &m_textures.stoneSpecular;
    kStone.normalMap   = &m_textures.stoneNormal;

    kDarkStone.diffuseMap  = &m_textures.stone;
    kDarkStone.specularMap = &m_textures.stoneSpecular;
    kDarkStone.normalMap   = &m_textures.stoneNormal;

    // The strongest relief in the scene: the scales are pure geometry
    // expressed entirely through the normal map.
    kSnake.diffuseMap  = &m_textures.snake;
    kSnake.specularMap = &m_textures.snakeSpecular;
    kSnake.normalMap   = &m_textures.snakeNormal;
    kSnake.uvScale     = { 1.0f, 1.0f };

    rubbleMaterial = kStone;
}

void Scene::build()
{
    buildTextures();

    // Unit meshes, scaled per node. Everything is centred on its own origin
    // and Y-up, so node scales read as real-world sizes.
    m_cube.upload(Primitives::cube(1.0f, 1.0f, 1.0f));
    m_sphere.upload(Primitives::sphere(0.5f, 24, 48));
    m_cylinder.upload(Primitives::cylinder(0.5f, 1.0f, 32));
    m_cone.upload(Primitives::cone(0.5f, 1.0f, 32));
    m_torus.upload(Primitives::torus(0.5f, 0.14f, 40, 20));
    m_thinTorus.upload(Primitives::torus(0.5f, 0.035f, 64, 10));
    m_plane.upload(Primitives::plane(1.0f, 1.0f, 12));

    m_root = std::make_unique<SceneNode>("Root");

    buildChamber();
    buildScale();
    buildLamp();
    buildMedusa();
    buildTraveller();
    buildTreasure();
    buildAnubisStatue();
    buildCharm();
    buildCorridor();
    buildGate();
    buildSanctuary();
    buildGarden();
    buildAscension();
    buildCeilingWork();

    m_root->updateWorld();
}

void Scene::buildChamber()
{
    SceneNode* chamber = m_root->createChild("Chamber");

    add(chamber, "Floor", &m_plane,
        { 0.0f, 0.0f, 0.0f }, { 26.0f, 1.0f, 24.0f }, kFloor);

    // Walls are thin boxes rather than planes so they read as solid from any
    // angle once back-face culling is on.
    add(chamber, "BackWall", &m_cube,
        { 0.0f, 4.0f, -11.0f }, { 26.0f, 8.0f, 0.6f }, kSandstone);
    add(chamber, "LeftWall", &m_cube,
        { -13.0f, 4.0f, 0.0f }, { 0.6f, 8.0f, 24.0f }, kSandstone);
    add(chamber, "RightWall", &m_cube,
        { 13.0f, 4.0f, 0.0f }, { 0.6f, 8.0f, 24.0f }, kSandstone);

    // Two torch brackets on the back wall. The flame spheres double as the
    // visible marker for the Phase 4 point lights.
    const float torchX[2] = { -7.0f, 7.0f };
    for (int i = 0; i < 2; ++i)
    {
        SceneNode* torch = chamber->createChild(i == 0 ? "TorchL" : "TorchR");
        torch->position = { torchX[i], 4.4f, -10.6f };

        add(torch, "Bracket", &m_cylinder,
            { 0.0f, -0.35f, 0.25f }, { 0.16f, 0.9f, 0.16f }, kDarkStone);
        add(torch, "Bowl", &m_cone,
            { 0.0f, 0.05f, 0.35f }, { 0.5f, 0.45f, 0.5f }, kBrass);
        add(torch, "Flame", &m_sphere,
            { 0.0f, 0.35f, 0.35f }, { 0.42f, 0.6f, 0.42f }, kFlame);

        if (i == 0) { torchLeft = torch; } else { torchRight = torch; }
    }
}

void Scene::buildScale()
{
    SceneNode* scale = m_root->createChild("AnubisScale");
    scale->position = { 0.0f, 0.0f, -2.0f };

    add(scale, "Base", &m_cylinder,
        { 0.0f, 0.25f, 0.0f }, { 2.6f, 0.5f, 2.6f }, kDarkStone);

    // Solid: the base is 2.6 across, so radius 1.3 with a little margin.
    propObstacles.push_back({ scale->position.x, scale->position.z, 1.45f });
    add(scale, "BaseTrim", &m_torus,
        { 0.0f, 0.5f, 0.0f }, { 2.4f, 0.6f, 2.4f }, kGold);

    SceneNode* pillar = add(scale, "Pillar", &m_cylinder,
        { 0.0f, 2.6f, 0.0f }, { 0.3f, 4.2f, 0.3f }, kGold);

    // Anubis's head crowning the pillar: muzzle forward, two upright ears.
    SceneNode* anubis = pillar->createChild("AnubisHead");
    anubis->position = { 0.0f, 0.62f, 0.0f };            // local to the pillar
    anubis->scale    = { 1.0f / 0.3f, 1.0f / 4.2f, 1.0f / 0.3f };  // undo pillar scale

    add(anubis, "Skull", &m_sphere,
        { 0.0f, 0.0f, 0.0f }, { 0.5f, 0.5f, 0.62f }, kGold);
    add(anubis, "Muzzle", &m_cone,
        { 0.0f, -0.06f, 0.34f }, { 0.24f, 0.42f, 0.24f }, kGold)
        ->rotation = { 90.0f, 0.0f, 0.0f };
    add(anubis, "EarL", &m_cone,
        { -0.17f, 0.34f, -0.02f }, { 0.16f, 0.4f, 0.16f }, kGold);
    add(anubis, "EarR", &m_cone,
        { 0.17f, 0.34f, -0.02f }, { 0.16f, 0.4f, 0.16f }, kGold);

    // --- the beam: the single node whose rotation decides the whole story ---
    beam = scale->createChild("Beam");
    beam->position = { 0.0f, 4.75f, 0.0f };
    beam->mesh     = &m_cube;
    beam->scale    = { 4.6f, 0.14f, 0.14f };
    beam->material    = kGold;

    // Children are declared in the beam's UNSCALED space, so undo the beam's
    // own scale on each child. (Phase 4 note: this is why uNormalMatrix has to
    // be an inverse-transpose - these scales are wildly non-uniform.)
    const glm::vec3 unbeam(1.0f / 4.6f, 1.0f / 0.14f, 1.0f / 0.14f);

    for (int side = 0; side < 2; ++side)
    {
        const float x = (side == 0) ? -0.455f : 0.455f;   // in beam-local units

        SceneNode* arm = beam->createChild(side == 0 ? "ArmL" : "ArmR");
        arm->position = { x, 0.0f, 0.0f };
        arm->scale    = unbeam;

        add(arm, "Chain", &m_cylinder,
            { 0.0f, -0.65f, 0.0f }, { 0.06f, 1.3f, 0.06f }, kDarkStone);

        // The pan hangs from the chain and counter-rotates in update() so it
        // stays level however far the beam tilts.
        SceneNode* pan = arm->createChild(side == 0 ? "PanL" : "PanR");
        pan->position = { 0.0f, -1.3f, 0.0f };

        add(pan, "Dish", &m_cylinder,
            { 0.0f, 0.0f, 0.0f }, { 1.5f, 0.08f, 1.5f }, kGold);
        add(pan, "Rim", &m_torus,
            { 0.0f, 0.02f, 0.0f }, { 1.6f, 0.5f, 1.6f }, kGold);

        if (side == 0) { panLeft = pan; } else { panRight = pan; }
    }

    // The heart starts beside the scale and translates onto the left pan in
    // Phase 7. Parented to the pan already so it inherits the tilt.
    heart = panLeft->createChild("Heart");
    heart->position = { 0.0f, 0.35f, 0.0f };
    heart->mesh     = &m_sphere;
    heart->scale    = { 0.6f, 0.6f, 0.6f };
    heart->material    = kHeart;

    // Counterweight: the Feather of Ma'at.
    add(panRight, "Feather", &m_cube,
        { 0.0f, 0.28f, 0.0f }, { 0.1f, 0.55f, 0.28f }, kFeather)
        ->rotation = { 0.0f, 0.0f, 12.0f };
}

void Scene::buildLamp()
{
    SceneNode* lamp = m_root->createChild("DjinnLamp");
    lamp->position = { -6.0f, 0.0f, 1.5f };

    add(lamp, "Pedestal", &m_cylinder,
        { 0.0f, 0.55f, 0.0f }, { 2.0f, 1.1f, 2.0f }, kDarkStone);

    // The pedestal is 2.0 across; the lamp body overhangs it, so 1.25.
    propObstacles.push_back({ lamp->position.x, lamp->position.z, 1.25f });

    // Squashed sphere for the lamp body - a clear non-uniform scale, which is
    // exactly the case a naive normal matrix gets wrong.
    add(lamp, "Body", &m_sphere,
        { 0.0f, 1.55f, 0.0f }, { 1.7f, 1.0f, 1.3f }, kBrass);

    add(lamp, "Spout", &m_cone,
        { -1.15f, 1.6f, 0.0f }, { 0.34f, 1.1f, 0.34f }, kBrass)
        ->rotation = { 0.0f, 0.0f, 78.0f };

    add(lamp, "Handle", &m_torus,
        { 1.05f, 1.7f, 0.0f }, { 1.0f, 1.0f, 1.0f }, kBrass)
        ->rotation = { 0.0f, 90.0f, 90.0f };

    add(lamp, "Collar", &m_cylinder,
        { 0.0f, 2.0f, 0.0f }, { 0.6f, 0.22f, 0.6f }, kBrass);

    // COMPOSITE TRANSFORM: the lid sits at the top of the lamp, but its pivot
    // is offset to the rim. Rotating about Z therefore swings it open on a
    // hinge instead of spinning it through the lamp body.
    lampLid = lamp->createChild("Lid");
    lampLid->position = { 0.0f, 2.12f, 0.0f };
    lampLid->pivot    = { -0.32f, 0.0f, 0.0f };
    lampLid->mesh     = &m_cone;
    lampLid->scale    = { 0.7f, 0.4f, 0.7f };
    lampLid->material    = kBrass;

    // Blessing effect, hidden until the verdict comes back balanced.
    energyColumn = lamp->createChild("EnergyColumn");
    energyColumn->position = { 0.0f, 2.2f, 0.0f };
    energyColumn->mesh     = &m_cylinder;
    energyColumn->scale    = { 0.55f, 3.2f, 0.55f };
    energyColumn->material    = kDjinn;
    energyColumn->visible  = false;

    // Rings ride the column, so they inherit its rise for free.
    for (int i = 0; i < 5; ++i)
    {
        SceneNode* ring = energyColumn->createChild("EnergyRing");
        ring->mesh  = &m_torus;
        ring->material = kDjinn;

        // Undo the column's scale so ring sizes are readable in world units.
        const float t = static_cast<float>(i) / 4.0f;
        ring->position = { 0.0f, -0.5f + t, 0.0f };
        ring->scale    = { 2.6f / 0.55f, 0.4f / 3.2f, 2.6f / 0.55f };

        energyRings.push_back(ring);
    }
}

void Scene::buildMedusa()
{
    SceneNode* medusa = m_root->createChild("Medusa");
    medusa->position = { 6.0f, 0.0f, -1.5f };
    medusa->rotation = { 0.0f, -35.0f, 0.0f };   // starts looking away
    medusaRoot = medusa;

    // --- her materials ----------------------------------------------------------
    // Pale jade skin, emerald scales, and Egyptian gold set with turquoise and
    // lapis - a gorgon dressed for this temple.
    Material skin;
    skin.ka = { 0.06f, 0.10f, 0.07f };  skin.kd = { 0.42f, 0.66f, 0.50f };
    skin.ks = { 0.35f, 0.40f, 0.35f };  skin.shininess = 32.0f;
    skin.emissive = { 0.02f, 0.05f, 0.03f };
    Material tail = kSnake;
    tail.kd *= glm::vec3(0.80f, 1.05f, 0.80f);
    Material belly = skin;
    belly.kd = { 0.78f, 0.74f, 0.52f };
    Material gold = kGold;
    gold.emissive = { 0.10f, 0.07f, 0.02f };
    Material turquoise;
    turquoise.ka = { 0.02f, 0.08f, 0.08f };  turquoise.kd = { 0.10f, 0.62f, 0.60f };
    turquoise.ks = { 0.80f, 0.90f, 0.90f };  turquoise.shininess = 64.0f;
    turquoise.emissive = { 0.02f, 0.12f, 0.12f };
    Material lapis = turquoise;
    lapis.kd = { 0.10f, 0.16f, 0.58f };  lapis.emissive = { 0.01f, 0.02f, 0.10f };
    Material gem = turquoise;
    gem.emissive = { 0.10f, 0.70f, 0.65f };
    Material lips = skin;
    lips.kd = { 0.50f, 0.10f, 0.14f };  lips.ks = { 0.6f, 0.4f, 0.4f };  lips.shininess = 48.0f;
    Material brow = skin;
    brow.kd = { 0.10f, 0.14f, 0.08f };
    Material claw = skin;
    claw.kd = { 0.20f, 0.24f, 0.16f };  claw.ks = { 0.6f, 0.6f, 0.6f };  claw.shininess = 64.0f;

    // --- the serpent tail ----------------------------------------------------------
    // A coil on the floor, tip at her back, winding inward and rising into her
    // waist. Overlapping ellipsoids laid along the curve, each stretched and
    // turned along it, so they read as one smooth scaled body.
    {
        constexpr int kCoil = 44;
        std::vector<glm::vec3> path(kCoil);
        std::vector<float> thick(kCoil);
        constexpr float kTwoPi = 6.2831853f;
        for (int i = 0; i < kCoil; ++i)
        {
            const float u = static_cast<float>(i) / static_cast<float>(kCoil - 1);   // tip -> waist
            thick[i] = 0.12f + 0.52f * std::pow(u, 0.8f);
            const float v = std::min(u / 0.72f, 1.0f);
            const float angle = -1.5708f + v * kTwoPi * 1.55f;
            if (u < 0.72f)
            {
                const float radius = 1.08f - 0.45f * v;
                path[i] = { radius * std::cos(angle), 0.5f * thick[i] + 0.03f + 0.22f * v, radius * std::sin(angle) };
            }
            else
            {
                const float w = (u - 0.72f) / 0.28f;
                const float radius = 0.63f * (1.0f - w);
                path[i] = { radius * std::cos(angle + 0.9f * w), 0.6f + 1.25f * w,
                            radius * std::sin(angle + 0.9f * w) };
            }
        }
        for (int i = 0; i < kCoil; ++i)
        {
            const glm::vec3 ahead  = path[std::min(i + 1, kCoil - 1)];
            const glm::vec3 behind = path[std::max(i - 1, 0)];
            const glm::vec3 along = glm::normalize(ahead - behind);
            const float step = 0.5f * glm::length(ahead - behind);
            SceneNode* body = add(medusa, "Tail", &m_sphere, path[i],
                                  { thick[i], thick[i] * 0.88f, std::max(step * 1.9f, thick[i]) }, tail);
            body->rotation = { -glm::degrees(std::asin(glm::clamp(along.y, -1.0f, 1.0f))),
                               glm::degrees(std::atan2(along.x, along.z)), 0.0f };
            // A paler belly on the floor-lying coils.
            if (path[i].y < 0.5f && i > 2)
            {
                SceneNode* under = add(medusa, "Belly", &m_sphere, path[i] - glm::vec3(0.0f, thick[i] * 0.18f, 0.0f),
                                       { thick[i] * 0.86f, thick[i] * 0.6f, std::max(step * 1.8f, thick[i]) }, belly);
                under->rotation = body->rotation;
            }
        }
        // The tail's tip: a fine point.
        const glm::vec3 tipDir = glm::normalize(path[0] - path[1]);
        SceneNode* tip = add(medusa, "TailTip", &m_cone, path[0] + tipDir * 0.12f,
                             { 0.11f, 0.3f, 0.11f }, tail);
        // The cone points up its +Y: lay it along the tail.
        tip->rotation = { 90.0f - glm::degrees(std::asin(glm::clamp(tipDir.y, -1.0f, 1.0f))),
                          glm::degrees(std::atan2(tipDir.x, tipDir.z)), 0.0f };
    }

    // --- the body --------------------------------------------------------------------
    add(medusa, "Hips",    &m_sphere,   { 0.0f, 1.90f, 0.0f },  { 0.95f, 0.55f, 0.78f }, tail);
    add(medusa, "Belt",    &m_thinTorus, { 0.0f, 2.08f, 0.0f },  { 0.96f, 3.0f, 0.80f }, gold);
    add(medusa, "BeltGem", &m_sphere,    { 0.0f, 2.08f, 0.41f }, { 0.14f, 0.14f, 0.08f }, gem);
    add(medusa, "Waist",   &m_sphere,    { 0.0f, 2.40f, 0.0f },  { 0.78f, 0.95f, 0.62f }, skin);
    add(medusa, "Chest",   &m_sphere,   { 0.0f, 2.92f, 0.02f }, { 1.12f, 0.92f, 0.78f }, skin);
    add(medusa, "Neck",    &m_cylinder, { 0.0f, 3.50f, 0.0f },  { 0.32f, 0.42f, 0.32f }, skin);

    // The broad collar - the Egyptian usekh: bands of gold, turquoise, lapis, gold.
    // Flattened domes laid over her chest, each a little smaller and higher
    // than the last, so their edges show as bands of colour round her neck.
    add(medusa, "Collar",  &m_sphere, { 0.0f, 3.24f, 0.05f }, { 1.30f, 0.34f, 1.04f }, gold);
    add(medusa, "CollarT", &m_sphere, { 0.0f, 3.27f, 0.05f }, { 1.10f, 0.32f, 0.90f }, turquoise);
    add(medusa, "CollarL", &m_sphere, { 0.0f, 3.30f, 0.05f }, { 0.90f, 0.30f, 0.76f }, lapis);
    add(medusa, "CollarG", &m_sphere, { 0.0f, 3.33f, 0.05f }, { 0.70f, 0.28f, 0.62f }, gold);

    // --- the arms: reaching for him, with claws ----------------------------------------
    for (int side = -1; side <= 1; side += 2)
    {
        const float sx = static_cast<float>(side);
        add(medusa, "Shoulder", &m_sphere, { 0.62f * sx, 3.22f, 0.0f }, { 0.44f, 0.42f, 0.42f }, skin);

        SceneNode* shoulder = medusa->createChild("ArmPivot");
        shoulder->position = { 0.68f * sx, 3.18f, 0.04f };
        shoulder->rotation = { -55.0f, 0.0f, 22.0f * sx };
        add(shoulder, "UpperArm", &m_sphere,    { 0.0f, -0.42f, 0.0f }, { 0.30f, 0.98f, 0.30f }, skin);
        add(shoulder, "ArmBand",  &m_thinTorus, { 0.0f, -0.28f, 0.0f }, { 0.31f, 3.0f, 0.31f }, gold);

        SceneNode* elbow = shoulder->createChild("ElbowPivot");
        elbow->position = { 0.0f, -0.84f, 0.0f };
        elbow->rotation = { -38.0f, 0.0f, 0.0f };
        add(elbow, "Elbow",    &m_sphere,    { 0.0f, 0.0f, 0.0f },   { 0.26f, 0.26f, 0.26f }, skin);
        add(elbow, "Forearm",  &m_sphere,    { 0.0f, -0.40f, 0.0f }, { 0.25f, 0.92f, 0.25f }, skin);
        add(elbow, "Bracelet", &m_thinTorus, { 0.0f, -0.70f, 0.0f }, { 0.27f, 5.0f, 0.27f }, gold);
        add(elbow, "Hand",     &m_sphere,    { 0.0f, -0.92f, 0.03f }, { 0.26f, 0.32f, 0.14f }, skin);
        for (int f = -1; f <= 1; ++f)
        {
            const float fx = static_cast<float>(f);
            add(elbow, "Claw", &m_cone, { 0.075f * fx, -1.12f, 0.05f }, { 0.05f, 0.16f, 0.05f }, claw)
                ->rotation = { 180.0f - 15.0f, 0.0f, 8.0f * fx };
        }

        m_medusaArms.push_back(shoulder);
        m_medusaArmSides.push_back(sx);
    }

    // --- the head: yaws toward the traveller in Phase 9 ---
    medusaHead = medusa->createChild("MedusaHead");
    medusaHead->position = { 0.0f, 3.85f, 0.0f };

    add(medusaHead, "Skull", &m_sphere, { 0.0f, 0.0f, 0.0f },    { 0.80f, 1.02f, 0.84f }, skin);
    add(medusaHead, "Chin",  &m_sphere, { 0.0f, -0.32f, 0.17f }, { 0.30f, 0.24f, 0.26f }, skin);
    add(medusaHead, "Nose",  &m_sphere, { 0.0f, -0.04f, 0.42f }, { 0.10f, 0.16f, 0.10f }, skin);
    add(medusaHead, "Lips",  &m_sphere, { 0.0f, -0.22f, 0.37f }, { 0.22f, 0.06f, 0.08f }, lips);
    for (int side = -1; side <= 1; side += 2)
    {
        const float sx = static_cast<float>(side);
        // Brows drawn down in a scowl.
        add(medusaHead, "Brow", &m_cube, { 0.21f * sx, 0.20f, 0.40f }, { 0.22f, 0.04f, 0.06f }, brow)
            ->rotation = { 0.0f, 0.0f, -18.0f * sx };
        // Gold hoop earrings.
        // Small gold hoops hanging below her ears, facing forward.
        add(medusaHead, "Earring", &m_torus, { 0.40f * sx, -0.30f, 0.02f }, { 0.18f, 0.18f, 0.18f }, gold)
            ->rotation = { 90.0f, 0.0f, 0.0f };
    }
    // A gold diadem with a glowing turquoise gem over her brow.
    add(medusaHead, "Diadem",    &m_thinTorus, { 0.0f, 0.24f, 0.0f }, { 0.86f, 3.0f, 0.90f }, gold);
    add(medusaHead, "DiademGem", &m_sphere, { 0.0f, 0.30f, 0.45f }, { 0.13f, 0.16f, 0.08f }, gem);

    // Eyes on the head's local +Z, which is what worldForward() reports and
    // what the Phase 9 spotlights will aim along.
    add(medusaHead, "EyeL", &m_sphere,
        { -0.21f, 0.08f, 0.4f }, { 0.16f, 0.16f, 0.1f }, kEye);
    add(medusaHead, "EyeR", &m_sphere,
        { 0.21f, 0.08f, 0.4f }, { 0.16f, 0.16f, 0.1f }, kEye);

    // The gaze made visible: a long translucent cone from between her eyes.
    // The cone mesh has its apex at +Y; rotating -90 degrees about X sends
    // +Y to -Z, so the apex sits at her eyes and the wide end points away
    // along the head's forward axis. Length and width are set every frame.
    {
        Material beam;
        beam.ka = { 0.0f, 0.0f, 0.0f };
        beam.kd = { 0.0f, 0.0f, 0.0f };
        beam.ks = { 0.0f, 0.0f, 0.0f };
        beam.emissive = { 0.35f, 0.95f, 0.25f };
        beam.opacity  = 0.2f;

        gazeBeam = add(medusaHead, "GazeBeam", &m_cone,
                       { 0.0f, 0.08f, 1.0f }, { 1.0f, 1.0f, 1.0f }, beam);
        gazeBeam->rotation = { -90.0f, 0.0f, 0.0f };
        gazeBeam->visible  = false;
    }

    // --- snakes: the deepest hierarchy in the scene ---
    // 12 snakes in two rings, each a chain of 5 segments. A segment is a child
    // of the one below it, so bending one bends everything above it, and the
    // whole head of snakes follows medusaHead's yaw automatically. None grow
    // over her face (local +Z is angle 90 here), so her eyes stay clear.
    constexpr int kSegments = 5;
    struct SnakeSpot { float angle, radius, height, lean; };
    const SnakeSpot spots[12] = {
        {  20.0f, 0.40f, 0.20f, 30.0f }, { 155.0f, 0.40f, 0.20f, 30.0f },
        { 200.0f, 0.42f, 0.18f, 26.0f }, { 240.0f, 0.42f, 0.16f, 24.0f },
        { 270.0f, 0.42f, 0.16f, 22.0f }, { 300.0f, 0.42f, 0.16f, 24.0f },
        { 340.0f, 0.42f, 0.18f, 26.0f }, {  50.0f, 0.30f, 0.38f, 14.0f },
        { 130.0f, 0.30f, 0.38f, 14.0f }, { 210.0f, 0.26f, 0.42f, 10.0f },
        { 270.0f, 0.24f, 0.44f,  8.0f }, { 330.0f, 0.26f, 0.42f, 10.0f },
    };
    const glm::vec3 greens[3] = { { 1.0f, 1.0f, 1.0f }, { 0.75f, 1.1f, 0.85f }, { 1.15f, 1.05f, 0.7f } };
    Material snakeEye;
    snakeEye.ka = { 0.0f, 0.0f, 0.0f };  snakeEye.kd = { 0.2f, 0.15f, 0.0f };  snakeEye.ks = { 0.0f, 0.0f, 0.0f };
    snakeEye.emissive = glm::vec3(1.0f, 0.75f, 0.10f) * 1.6f;
    Material tongue = lips;
    tongue.kd = { 0.75f, 0.08f, 0.12f };  tongue.emissive = { 0.15f, 0.0f, 0.02f };

    for (int s = 0; s < 12; ++s)
    {
        const SnakeSpot& spot = spots[s];
        const float rad = glm::radians(spot.angle);
        Material scales = kSnake;
        scales.kd *= greens[s % 3];

        SceneNode* root = medusaHead->createChild("SnakeRoot");
        root->position = { spot.radius * std::cos(rad), spot.height, spot.radius * std::sin(rad) };
        root->rotation = { spot.lean, spot.angle, 0.0f };

        SceneNode* parent = root;
        for (int seg = 0; seg < kSegments; ++seg)
        {
            SceneNode* segment = parent->createChild("SnakeSegment");
            segment->position = { 0.0f, (seg == 0) ? 0.14f : 0.27f, 0.0f };
            segment->rotation = { 12.0f, 0.0f, 0.0f };

            // Mesh child, so the segment node itself stays a clean pivot and
            // its scale does not cascade to the next segment.
            const float taper = 1.0f - 0.12f * static_cast<float>(seg);
            add(segment, "SnakeBody", &m_cylinder,
                { 0.0f, 0.14f, 0.0f }, { 0.15f * taper, 0.30f, 0.15f * taper }, scales);
            add(segment, "SnakeJoint", &m_sphere,
                { 0.0f, 0.0f, 0.0f }, { 0.15f * taper, 0.15f * taper, 0.15f * taper }, scales);

            if (seg == kSegments - 1)
            {
                add(segment, "SnakeHead", &m_sphere,
                    { 0.0f, 0.32f, 0.07f }, { 0.19f, 0.16f, 0.28f }, scales);
                for (int e = -1; e <= 1; e += 2)
                {
                    add(segment, "SnakeEye", &m_sphere, { 0.07f * static_cast<float>(e), 0.37f, 0.15f },
                        { 0.045f, 0.045f, 0.045f }, snakeEye);
                    // A forked tongue, flicking forward.
                    add(segment, "Tongue", &m_cone, { 0.018f * static_cast<float>(e), 0.30f, 0.28f },
                        { 0.018f, 0.16f, 0.018f }, tongue)
                        ->rotation = { 90.0f, 0.0f, 0.0f };
                }
            }

            snakeSegments.push_back(segment);
            m_snakePhases.push_back(static_cast<float>(s) * 0.9f +
                                    static_cast<float>(seg) * 0.55f);

            parent = segment;
        }
    }
}

void Scene::buildTraveller()
{
    traveller = m_root->createChild("Traveller");
    traveller->position = { 0.0f, 0.0f, 5.5f };
    traveller->rotation = { 0.0f, 180.0f, 0.0f };   // facing the scale

    // A limb must swing from its joint, not its middle. The pivot field does
    // exactly that: local = T(position) * T(pivot) * R * T(-pivot) * S, and
    // because the pivot is applied AFTER the scale it is measured in real
    // world units - half the limb's scaled length puts it at the joint.
    travellerLegL = add(traveller, "LegL", &m_cylinder,
        { -0.22f, 0.6f, 0.0f }, { 0.26f, 1.2f, 0.26f }, kFlesh);
    travellerLegL->pivot = { 0.0f, 0.6f, 0.0f };          // hip

    travellerLegR = add(traveller, "LegR", &m_cylinder,
        { 0.22f, 0.6f, 0.0f }, { 0.26f, 1.2f, 0.26f }, kFlesh);
    travellerLegR->pivot = { 0.0f, 0.6f, 0.0f };

    SceneNode* torso = add(traveller, "Torso", &m_cube,
        { 0.0f, 1.75f, 0.0f }, { 0.8f, 1.2f, 0.42f }, kCloth);

    // Leaning pivots at the waist, so the shoulders move and the hips do not.
    torso->pivot = { 0.0f, -0.6f, 0.0f };
    travellerTorso = torso;

    // Undo the torso's scale so the limbs and head can be placed in real units.
    const glm::vec3 untorso(1.0f / 0.8f, 1.0f / 1.2f, 1.0f / 0.42f);

    SceneNode* upper = torso->createChild("UpperBody");
    upper->scale = untorso;

    travellerHead = add(upper, "Head", &m_sphere,
        { 0.0f, 0.9f, 0.0f }, { 0.5f, 0.56f, 0.5f }, kFlesh);

    travellerArmL = add(upper, "ArmL", &m_cylinder,
        { -0.55f, 0.05f, 0.0f }, { 0.2f, 1.0f, 0.2f }, kFlesh);
    travellerArmL->rotation = { 0.0f, 0.0f, 10.0f };
    travellerArmL->pivot    = { 0.0f, 0.5f, 0.0f };       // shoulder

    travellerArmR = add(upper, "ArmR", &m_cylinder,
        { 0.55f, 0.05f, 0.0f }, { 0.2f, 1.0f, 0.2f }, kFlesh);
    travellerArmR->rotation = { 0.0f, 0.0f, -10.0f };
    travellerArmR->pivot    = { 0.0f, 0.5f, 0.0f };

    // Opt the whole body into the shader's petrification blend. Done before
    // the meter is created below, so the indicator itself stays unaffected.
    traveller->setPetrifiesRecursive(true);

    // Petrification indicator: grows from the floor as the curse takes hold.
    petrifyMeter = traveller->createChild("PetrifyMeter");
    petrifyMeter->position = { 1.2f, 0.05f, 0.0f };
    petrifyMeter->mesh     = &m_cylinder;
    petrifyMeter->scale    = { 0.18f, 0.1f, 0.18f };
    petrifyMeter->material    = kStone;
}

void Scene::applyTrial(const TrialController& trial)
{
    const TrialState state = trial.state();
    const float      t     = trial.progress();

    // Default every target to rest, then let the current state raise the ones
    // it owns. Stating the whole target set each frame means a state can never
    // leak a stale value into the next one.
    directDrive    = true;
    manualBeam     = true;
    beamTarget     = 0.0f;
    lidTarget      = 0.0f;
    headTarget     = 0.0f;
    columnTarget   = 0.0f;
    snakeAgitation = 0.0f;
    exitGlow       = 0.0f;
    petrifyTarget  = trial.petrification();
    treasureReveal = trial.treasureReveal();

    m_charmFlight = trial.charm();
    m_charmScale  = (m_charmFlight > 0.0f) ? 1.0f : 0.0f;
    m_charmPower  = 1.0f;

    if (state == TrialState::Reset && trial.isBalanced())
    {
        // It does not fly home - it fades out of the air where he stands.
        m_charmFlight = 1.0f;
        m_charmScale  = 1.0f - Easing::smoothstep01(Easing::clamp01(t / 0.35f));
    }
    else if (state == TrialState::Caught)
    {
        // It could not save him: the glow drains as the stone takes hold.
        m_charmPower = 1.0f - 0.85f * Easing::smoothstep01(t);
    }

    switch (state)
    {
        case TrialState::Waiting:
            // Hand the beam back to its idle sway while nothing is committed.
            manualBeam = false;
            heartPlace = 0.0f;
            break;

        case TrialState::Placing:
            // The beam stays level until the heart actually lands - the pan's
            // local space is only equal to world space while it does.
            beamTarget = 0.0f;
            heartPlace = t;
            break;

        case TrialState::Weighing:
            // Swing to the verdict angle with a decaying wobble, so the beam
            // reads as something with mass rather than a value being set.
            beamTarget = trial.verdictAngle() * Easing::dampedSettle(t);
            heartPlace = 1.0f;
            break;

        case TrialState::Balanced:
            beamTarget = trial.verdictAngle();
            heartPlace = 1.0f;

            // The lid pops open first, then the energy follows it out.
            lidTarget    = Easing::easeOutBack(Easing::clamp01(t / 0.35f));
            columnTarget = Easing::smoothstep01(Easing::clamp01((t - 0.2f) / 0.5f));
            break;

        case TrialState::Cursed:
            beamTarget = trial.verdictAngle();
            heartPlace = 1.0f;

            // She wakes and turns. She no longer petrifies anyone here - that
            // is now the Caught ending, if the escape goes badly.
            headTarget = Easing::smoothstep01(Easing::clamp01(t / 0.3f));

            // The snakes rouse just ahead of her head finishing its turn, so
            // the threat registers before the gaze lands.
            snakeAgitation = Easing::smoothstep01(Easing::clamp01(t / 0.22f));
            break;

        case TrialState::TreasureRevealed:
            // Only a balanced verdict reaches this state, so the lamp is
            // always open here - and it stays open, because its magic is
            // what is holding the treasure up.
            beamTarget   = trial.verdictAngle();
            heartPlace   = 1.0f;
            lidTarget    = 1.0f;
            columnTarget = 1.0f;
            break;

        case TrialState::Escape:
            // The scale is forgotten. She is awake, watching, and moving.
            beamTarget     = trial.verdictAngle();
            heartPlace     = 1.0f;
            headTarget     = 1.0f;
            snakeAgitation = 1.0f;
            break;

        case TrialState::Sanctuary:
            // Held at the dome, she glares and the snakes thrash - but her
            // gaze cannot cross it (see the beam below).
            beamTarget     = trial.verdictAngle();
            heartPlace     = 1.0f;
            headTarget     = 1.0f;
            snakeAgitation = 1.0f;
            break;

        case TrialState::Garden:
            // She turns away from the light; the garden's moonlight grows.
            beamTarget     = trial.verdictAngle();
            heartPlace     = 1.0f;
            snakeAgitation = 0.5f;
            exitGlow       = Easing::smoothstep01(Easing::clamp01(t * 10.0f));
            break;

        case TrialState::Escaped:
            // The lamp answers from back in the chamber, and daylight floods
            // the doorway he just came through.
            lidTarget    = 1.0f;
            columnTarget = Easing::smoothstep01(Easing::clamp01(t / 0.4f));
            exitGlow     = Easing::smoothstep01(Easing::clamp01(t / 0.35f));
            break;

        case TrialState::Caught:
            // Her gaze is locked on; the snakes settle as the work is done.
            headTarget     = 1.0f;
            snakeAgitation = 1.0f - 0.6f * Easing::smoothstep01(t);
            break;

        case TrialState::Reset:
            // The beam levels off first, then the heart flies home over the
            // back half, so the two motions read as separate beats.
            heartPlace = 1.0f - Easing::smoothstep01(Easing::clamp01((t - 0.35f) / 0.65f));

            // Settle back down rather than snapping to calm - but only if the
            // curse actually roused them. A blessing leaves them undisturbed.
            snakeAgitation = trial.isBalanced()
                           ? 0.0f
                           : (1.0f - Easing::smoothstep01(t));
            break;
    }
}

void Scene::buildAnubisStatue()
{
    // A monumental enthroned Anubis filling the back of the chamber, behind
    // the scale. Everything here is built from the same seven primitives as
    // the rest of the project - the silhouette does the work, not detail.
    SceneNode* statue = m_root->createChild("AnubisStatue");
    statue->position = { 0.0f, 0.0f, -8.5f };

    // Authored at a comfortable working size, then shrunk to fit under the
    // 8-unit walls. Scaling the root is safe because nothing under it is
    // animated, so the cascade costs nothing.
    statue->scale = glm::vec3(0.78f);

    Material obsidian = kDarkStone;
    obsidian.kd *= 0.75f;              // darker than the chamber's masonry

    Material eyeGlow = kGold;
    eyeGlow.emissive = { 0.85f, 0.62f, 0.18f };

    // --- stepped dais ---------------------------------------------------
    add(statue, "DaisLower",  &m_cube, { 0.0f, 0.25f, 0.0f }, { 9.0f, 0.5f, 5.0f }, kSandstone);
    add(statue, "DaisMiddle", &m_cube, { 0.0f, 0.75f, -0.3f }, { 7.6f, 0.5f, 4.2f }, kSandstone);
    add(statue, "DaisUpper",  &m_cube, { 0.0f, 1.25f, -0.6f }, { 6.4f, 0.5f, 3.4f }, kSandstone);

    // --- throne -----------------------------------------------------------
    add(statue, "Seat", &m_cube, { 0.0f, 2.65f, -0.4f }, { 4.4f, 0.7f, 3.2f }, obsidian);
    add(statue, "Backrest", &m_cube, { 0.0f, 5.4f, -1.75f }, { 4.4f, 5.0f, 0.55f }, obsidian);

    // Gold banding down the back, echoing the reference's inlay.
    add(statue, "BackInlay", &m_cube, { 0.0f, 5.4f, -1.42f }, { 0.5f, 4.4f, 0.12f }, kGold);

    for (int side = 0; side < 2; ++side)
    {
        const float x = (side == 0) ? -1.95f : 1.95f;
        add(statue, "Armrest", &m_cube, { x, 3.5f, -0.2f }, { 0.55f, 0.55f, 2.8f }, obsidian);
        add(statue, "ArmrestPost", &m_cube, { x, 3.0f, 1.0f }, { 0.5f, 0.6f, 0.5f }, obsidian);
    }

    // --- seated legs ------------------------------------------------------
    for (int side = 0; side < 2; ++side)
    {
        const float x = (side == 0) ? -1.0f : 1.0f;
        add(statue, "Thigh", &m_cube, { x, 3.35f, 0.8f }, { 1.05f, 0.9f, 2.6f }, obsidian);
        add(statue, "Shin",  &m_cube, { x, 2.42f, 2.0f }, { 0.95f, 1.85f, 1.0f }, obsidian);
        add(statue, "Foot",  &m_cube, { x, 1.68f, 2.6f }, { 1.1f, 0.4f, 1.5f }, obsidian);
    }

    // --- torso ------------------------------------------------------------
    add(statue, "Torso", &m_cube, { 0.0f, 4.6f, -0.5f }, { 3.4f, 2.6f, 1.9f }, obsidian);
    add(statue, "Chest", &m_sphere, { 0.0f, 5.75f, -0.45f }, { 3.5f, 1.3f, 2.0f }, obsidian);

    // The broad usekh collar: the one piece that reads as gold from anywhere.
    add(statue, "Collar", &m_cylinder, { 0.0f, 5.95f, -0.4f }, { 3.7f, 0.42f, 2.6f }, kGold);
    add(statue, "CollarTrim", &m_torus, { 0.0f, 5.72f, -0.4f }, { 3.5f, 0.6f, 2.4f }, kGold);

    // --- arms crossed over the chest --------------------------------------
    add(statue, "ArmUpper", &m_cube, { -0.1f, 5.15f, 0.75f }, { 3.0f, 0.72f, 0.75f }, obsidian)
        ->rotation = { 0.0f, 0.0f, 16.0f };
    add(statue, "ArmLower", &m_cube, { 0.1f, 4.55f, 0.85f }, { 3.0f, 0.72f, 0.75f }, obsidian)
        ->rotation = { 0.0f, 0.0f, -16.0f };

    // --- crook and flail ---------------------------------------------------
    SceneNode* crook = statue->createChild("Crook");
    crook->position = { -1.25f, 5.6f, 1.15f };
    crook->rotation = { 0.0f, 0.0f, 14.0f };
    add(crook, "Shaft", &m_cylinder, { 0.0f, 0.0f, 0.0f }, { 0.22f, 2.6f, 0.22f }, kGold);
    add(crook, "Hook",  &m_torus,    { -0.22f, 1.35f, 0.0f }, { 0.75f, 0.5f, 0.35f }, kGold);

    SceneNode* flail = statue->createChild("Flail");
    flail->position = { 1.25f, 5.55f, 1.15f };
    flail->rotation = { 0.0f, 0.0f, -14.0f };
    add(flail, "Shaft", &m_cylinder, { 0.0f, 0.0f, 0.0f }, { 0.22f, 2.4f, 0.22f }, kGold);
    for (int i = 0; i < 3; ++i)
    {
        const float x = (static_cast<float>(i) - 1.0f) * 0.26f;
        add(flail, "Strand", &m_cylinder, { x, 1.55f, 0.0f }, { 0.11f, 0.9f, 0.11f }, kGold);
    }

    // --- the jackal head ---------------------------------------------------
    SceneNode* head = statue->createChild("JackalHead");
    head->position = { 0.0f, 7.05f, -0.15f };

    // Nemes headdress: two flared panels either side of the face. These are
    // what make the silhouette read as Egyptian from across the room.
    for (int side = 0; side < 2; ++side)
    {
        const float x = (side == 0) ? -1.45f : 1.45f;
        const float tilt = (side == 0) ? 11.0f : -11.0f;

        add(head, "NemesPanel", &m_cube, { x, -0.35f, 0.15f },
            { 0.95f, 2.5f, 1.5f }, kGold)->rotation = { 0.0f, 0.0f, tilt };
        add(head, "NemesStripe", &m_cube, { x * 1.06f, -0.35f, 0.92f },
            { 0.55f, 2.3f, 0.12f }, obsidian)->rotation = { 0.0f, 0.0f, tilt };
    }

    add(head, "NemesCrown", &m_cube, { 0.0f, 0.85f, -0.1f }, { 3.1f, 0.7f, 2.2f }, kGold);

    add(head, "Skull",  &m_sphere, { 0.0f, 0.0f, -0.1f }, { 1.7f, 1.75f, 2.0f }, obsidian);
    add(head, "Brow",   &m_cube,   { 0.0f, 0.5f, 0.62f }, { 1.5f, 0.28f, 0.7f }, kGold);

    // Long tapered muzzle, pointing out over the scale.
    add(head, "Muzzle", &m_cone, { 0.0f, -0.32f, 1.35f }, { 0.85f, 2.3f, 0.85f }, obsidian)
        ->rotation = { 90.0f, 0.0f, 0.0f };
    add(head, "Nose", &m_sphere, { 0.0f, -0.32f, 2.35f }, { 0.4f, 0.36f, 0.4f }, obsidian);

    // Tall upright ears - the most recognisable part of the silhouette.
    for (int side = 0; side < 2; ++side)
    {
        const float x = (side == 0) ? -0.68f : 0.68f;
        const float tilt = (side == 0) ? -5.0f : 5.0f;

        add(head, "Ear", &m_cone, { x, 1.65f, -0.35f }, { 0.62f, 2.0f, 0.62f }, obsidian)
            ->rotation = { 0.0f, 0.0f, tilt };
        add(head, "EarInner", &m_cone, { x, 1.55f, -0.18f }, { 0.34f, 1.5f, 0.34f }, kGold)
            ->rotation = { 0.0f, 0.0f, tilt };
    }

    add(head, "EyeL", &m_sphere, { -0.48f, 0.12f, 1.02f }, { 0.3f, 0.22f, 0.22f }, eyeGlow);
    add(head, "EyeR", &m_sphere, {  0.48f, 0.12f, 1.02f }, { 0.3f, 0.22f, 0.22f }, eyeGlow);

    // --- flanking columns ---------------------------------------------------
    // They frame the statue and give the back of the room some depth.
    for (int side = 0; side < 2; ++side)
    {
        const float x = (side == 0) ? -7.4f : 7.4f;

        SceneNode* column = statue->createChild("Column");
        column->position = { x, 0.0f, -0.9f };

        add(column, "Base",    &m_cube,     { 0.0f, 0.35f, 0.0f }, { 2.6f, 0.7f, 2.6f }, kSandstone);
        add(column, "Shaft",   &m_cylinder, { 0.0f, 4.4f, 0.0f },  { 1.9f, 7.4f, 1.9f }, kSandstone);
        add(column, "Band",    &m_torus,    { 0.0f, 5.9f, 0.0f },  { 2.1f, 0.7f, 2.1f }, kGold);
        add(column, "Capital", &m_cube,     { 0.0f, 8.3f, 0.0f },  { 2.8f, 0.9f, 2.8f }, kSandstone);
    }
}

void Scene::buildCorridor()
{
    SceneNode* corridor = m_root->createChild("Corridor");

    // Long surfaces need far more tiling than the chamber's. Local copies, so
    // the shared palette entry is untouched.
    Material wallMaterial = kSandstone;
    wallMaterial.uvScale = { 18.0f, 2.0f };

    Material floorMaterial = kFloor;
    floorMaterial.uvScale = { 3.0f, 22.0f };

    const float gateZ  = Tuning::kGateZ;
    const float halfW  = Tuning::kCorridorHalfWidth;
    const float farZ   = Tuning::kExitZ + 4.0f;
    const float length = farZ - gateZ;
    const float midZ   = (gateZ + farZ) * 0.5f;

    constexpr float kDoorHalfWidth = 3.5f;
    constexpr float kDoorHeight    = 5.0f;
    constexpr float kWallHeight    = 8.0f;

    // --- the front wall of the chamber, with a doorway punched in it --------
    // Three pieces rather than one: left of the door, right of it, and a
    // lintel across the top. A single box would have no opening.
    const float sideWidth = 13.0f - kDoorHalfWidth;
    const float sideCentre = kDoorHalfWidth + sideWidth * 0.5f;

    add(corridor, "FrontWallL", &m_cube,
        { -sideCentre, kWallHeight * 0.5f, gateZ },
        { sideWidth, kWallHeight, 0.6f }, kSandstone);
    add(corridor, "FrontWallR", &m_cube,
        { sideCentre, kWallHeight * 0.5f, gateZ },
        { sideWidth, kWallHeight, 0.6f }, kSandstone);
    add(corridor, "Lintel", &m_cube,
        { 0.0f, (kDoorHeight + kWallHeight) * 0.5f, gateZ },
        { kDoorHalfWidth * 2.0f, kWallHeight - kDoorHeight, 0.6f }, kSandstone);

    // --- the gate slab -------------------------------------------------------
    gate = corridor->createChild("Gate");
    gate->position = { 0.0f, kDoorHeight * 0.5f, gateZ };
    gate->mesh     = &m_cube;
    gate->scale    = { kDoorHalfWidth * 2.0f - 0.1f, kDoorHeight - 0.05f, 0.45f };
    gate->material = kDarkStone;

    // --- the corridor itself -------------------------------------------------
    // A box whose top face sits exactly at y = 0, flush with the chamber floor.
    add(corridor, "CorridorFloor", &m_cube,
        { 0.0f, -0.15f, midZ }, { halfW * 2.0f, 0.3f, length }, floorMaterial);

    add(corridor, "CorridorWallL", &m_cube,
        { -(halfW + 0.3f), 3.5f, midZ }, { 0.6f, 7.0f, length }, wallMaterial);
    add(corridor, "CorridorWallR", &m_cube,
        { halfW + 0.3f, 3.5f, midZ }, { 0.6f, 7.0f, length }, wallMaterial);

    add(corridor, "CorridorCeiling", &m_cube,
        { 0.0f, 7.2f, midZ }, { halfW * 2.0f + 1.2f, 0.4f, length }, wallMaterial);

    // --- torches down its length ---------------------------------------------
    // Only the nearest couple are ever uploaded - see updateLights().
    for (int i = 0; i < 5; ++i)
    {
        const float z    = gateZ + 7.0f + static_cast<float>(i) * 12.0f;
        const float side = (i % 2 == 0) ? -1.0f : 1.0f;

        SceneNode* torch = corridor->createChild("CorridorTorch");
        torch->position = { side * (halfW - 0.25f), 4.2f, z };

        add(torch, "Bracket", &m_cylinder,
            { -side * 0.18f, -0.3f, 0.0f }, { 0.14f, 0.8f, 0.14f }, kDarkStone);
        add(torch, "Bowl", &m_cone,
            { -side * 0.32f, 0.05f, 0.0f }, { 0.42f, 0.4f, 0.42f }, kBrass);
        add(torch, "Flame", &m_sphere,
            { -side * 0.32f, 0.32f, 0.0f }, { 0.36f, 0.52f, 0.36f }, kFlame);

        corridorTorches.push_back(torch);
    }

    // --- cover pillars -------------------------------------------------------
    // Tall enough to break Medusa's line of sight, and solid. The collision
    // circle is the BASE radius - the widest part - while the gaze only cares
    // about the shaft, so the two are recorded separately.
    {
        Material shaftMaterial = kSandstone;
        shaftMaterial.uvScale = { 3.0f, 3.0f };

        const float height = Tuning::kPillarHeight;
        const float shaftD = Tuning::kPillarShaftRadius * 2.0f;
        const float baseD  = Tuning::kPillarBaseRadius  * 2.0f;

        for (int i = 0; i < Tuning::kPillarCount; ++i)
        {
            const float px = Tuning::kPillarX[i];
            const float pz = Tuning::kPillarZ[i];

            SceneNode* pillar = corridor->createChild("CoverPillar");
            pillar->position = { px, 0.0f, pz };

            // Every part is remembered, so the whole pillar can fade as one.
            std::vector<SceneNode*> parts;
            parts.push_back(add(pillar, "Shaft", &m_cylinder,
                { 0.0f, height * 0.5f, 0.0f }, { shaftD, height, shaftD }, shaftMaterial));
            parts.push_back(add(pillar, "Plinth", &m_cylinder,
                { 0.0f, 0.3f, 0.0f }, { baseD, 0.6f, baseD }, kDarkStone));
            parts.push_back(add(pillar, "BandLow", &m_torus,
                { 0.0f, 0.95f, 0.0f }, { shaftD, 0.8f, shaftD }, kGold));
            parts.push_back(add(pillar, "BandHigh", &m_torus,
                { 0.0f, height - 1.4f, 0.0f }, { shaftD, 0.8f, shaftD }, kGold));
            parts.push_back(add(pillar, "Capital", &m_cylinder,
                { 0.0f, height - 0.3f, 0.0f }, { baseD, 0.6f, baseD }, kDarkStone));

            m_pillarParts.push_back(parts);
            m_pillarFade.push_back(1.0f);

            coverPillars.push_back({ px, pz, Tuning::kPillarShaftRadius, height });
            propObstacles.push_back({ px, pz, Tuning::kPillarBaseRadius + 0.02f });
        }
    }

    // --- shine stones --------------------------------------------------------
    // Crystal clusters bedded into the walls and floor. Between the torches
    // the corridor was simply dark; these pick out its length and give the
    // eye something to follow while running.
    Material crystal;
    crystal.ka        = { 0.05f, 0.14f, 0.16f };
    crystal.kd        = { 0.14f, 0.52f, 0.58f };
    crystal.ks        = { 0.75f, 0.95f, 1.00f };
    crystal.shininess = 96.0f;
    crystal.emissive  = { 0.22f, 0.78f, 0.86f };
    crystal.opacity   = 0.88f;

    auto addShineCluster = [&](const glm::vec3& position, float tiltZ, float size)
    {
        SceneNode* cluster = corridor->createChild("ShineStone");
        cluster->position = position;
        cluster->rotation = { 0.0f, 0.0f, tiltZ };
        cluster->scale    = glm::vec3(size);

        // A dull socket of rock, so the shards look grown out of the wall
        // rather than stuck onto it.
        add(cluster, "Socket", &m_sphere,
            { 0.0f, 0.04f, 0.0f }, { 0.62f, 0.3f, 0.62f }, kDarkStone);

        // Three shards of different heights leaning apart. One cone reads as
        // a traffic cone; three read as a crystal.
        SceneNode* a = add(cluster, "Shard", &m_cone,
            { 0.0f, 0.52f, 0.0f }, { 0.34f, 1.15f, 0.34f }, crystal);

        SceneNode* b = add(cluster, "Shard", &m_cone,
            { -0.24f, 0.34f, 0.13f }, { 0.22f, 0.78f, 0.22f }, crystal);
        b->rotation = { 0.0f, 0.0f, -24.0f };

        SceneNode* c = add(cluster, "Shard", &m_cone,
            { 0.21f, 0.28f, -0.12f }, { 0.18f, 0.62f, 0.18f }, crystal);
        c->rotation = { 0.0f, 0.0f, 27.0f };

        shineClusters.push_back(cluster);

        for (SceneNode* shard : { a, b, c })
        {
            shineShards.push_back(shard);
            // Spread the twinkle out so they never pulse in unison.
            m_shinePhases.push_back(
                static_cast<float>(shineShards.size()) * 1.37f);
        }
    };

    int shineIndex = 0;
    for (float z = gateZ + 3.0f; z < Tuning::kExitZ - 1.0f; z += 5.0f)
    {
        const float side = (shineIndex % 2 == 0) ? -1.0f : 1.0f;

        // Set into the wall at chest height, leaning out into the corridor.
        addShineCluster({ side * (halfW - 0.12f), 1.9f, z },
                        side * -62.0f, 1.0f);

        // A smaller one low on the opposite side, so both walls carry light.
        addShineCluster({ -side * (halfW - 0.25f), 0.18f, z + 2.4f },
                        -side * 18.0f, 0.62f);

        ++shineIndex;
    }

    // --- the way out ----------------------------------------------------------
    // An archway and a bright doorway, so the goal is visible from the moment
    // the gate opens. A chase needs somewhere to run TO.
    // Now a gold strip along the top of the constellation gate. As a deep
    // arch in front of the gate it hid the top of the outer ring.
    add(corridor, "ExitArch", &m_cube,
        { 0.0f, 6.85f, Tuning::kGateSlabZ - 0.45f },
        { halfW * 2.0f + 0.6f, 0.3f, 0.3f }, kGold);
}

void Scene::buildTreasure()
{
    treasure = m_root->createChild("Treasure");
    treasure->position = kTreasureSpot;
    treasure->visible  = false;          // sunk until the verdict reveals it

    add(treasure, "Pedestal", &m_cylinder,
        { 0.0f, 0.35f, 0.0f }, { 1.5f, 0.7f, 1.5f }, kDarkStone);
    add(treasure, "PedestalTrim", &m_torus,
        { 0.0f, 0.68f, 0.0f }, { 1.45f, 0.5f, 1.45f }, kGold);

    // The jewel spins and bobs inside the assembly, so it keeps moving while
    // the assembly as a whole rises.
    treasureJewel = treasure->createChild("Jewel");
    treasureJewel->position = { 0.0f, kTreasureJewelY, 0.0f };

    // A gem shape from two cones meeting base to base - the cone generator
    // already gives a correct slanted normal, so the facets catch light
    // properly with no new geometry code.
    add(treasureJewel, "GemTop", &m_cone,
        { 0.0f, 0.16f, 0.0f }, { 0.62f, 0.55f, 0.62f }, kTreasure);
    add(treasureJewel, "GemBottom", &m_cone,
        { 0.0f, -0.16f, 0.0f }, { 0.62f, 0.55f, 0.62f }, kTreasure)
        ->rotation = { 180.0f, 0.0f, 0.0f };

    // A halo that counter-rotates, so the silhouette is never static.
    add(treasureJewel, "Halo", &m_torus,
        { 0.0f, 0.0f, 0.0f }, { 1.5f, 0.6f, 1.5f }, kGold);
}

void Scene::update(float time, float deltaTime)
{
    // Exponential ease toward each target. Frame-rate independent, and the
    // same curve the state machine will drive in Phases 7-9.
    auto ease = [deltaTime](float current, float target, float speed)
    {
        const float t = std::min(1.0f, deltaTime * speed);
        return current + (target - current) * t;
    };

    if (directDrive)
    {
        m_lid     = lidTarget;
        m_head    = headTarget;
        m_column  = columnTarget;
        m_petrify = petrifyTarget;
    }
    else
    {
        m_lid     = ease(m_lid,     lidTarget,     3.0f);
        m_head    = ease(m_head,    headTarget,    2.2f);
        m_column  = ease(m_column,  columnTarget,  2.5f);
        m_petrify = ease(m_petrify, petrifyTarget, 1.6f);
    }

    // --- Phase 3 demonstration ---------------------------------------------
    // A slow idle sway on the beam, purely so the hierarchy is visible before
    // the state machine exists. Phase 7 replaces this with the real verdict
    // angle driven by the heart's weight.
    if (beam != nullptr)
    {
        beam->rotation.z = manualBeam ? beamTarget
                                      : 14.0f * std::sin(time * 0.6f);

        // The pans hang from the beam, so without this they would tilt with
        // it. Cancelling the parent's rotation in the child is the clearest
        // demonstration of composed transforms in the whole scene.
        if (panLeft  != nullptr) { panLeft->rotation.z  = -beam->rotation.z; }
        if (panRight != nullptr) { panRight->rotation.z = -beam->rotation.z; }
    }

    // --- the heart -----------------------------------------------------------
    if (heart != nullptr)
    {
        const float t = Easing::clamp01(heartPlace);

        // Ease the horizontal travel, then add a vertical hump. A straight
        // lerp would slide the heart through the pan's rim on the way in.
        const float travel = Easing::smoothstep01(t);

        // Where the heart starts: the traveller's hands. Computed from his
        // CURRENT position rather than a constant, because he is now
        // player-controlled and can be standing anywhere when the trial
        // begins. Converting into the pan's local space is valid for the same
        // reason it always was - that space equals world space up to a
        // translation while the beam is level, and Placing always runs level.
        // In first person the camera is in his head, and the heart held at
        // his chest sat a hand's width from the eye, filling the screen. So
        // there it is held lower, further out and smaller - at the bottom of
        // the view, like something carried.
        const bool firstPerson = (travellerHead != nullptr && !travellerHead->visible);

        glm::vec3 home = kHeartHome;
        if (traveller != nullptr && panLeft != nullptr)
        {
            const float yaw = glm::radians(traveller->rotation.y);
            const glm::vec3 forward(std::sin(yaw), 0.0f, std::cos(yaw));

            const glm::vec3 right(-std::cos(yaw), 0.0f, std::sin(yaw));
            const glm::vec3 handsWorld = traveller->worldPosition()
                                       + glm::vec3(0.0f, firstPerson ? 2.0f : 2.10f, 0.0f)
                                       + forward * (firstPerson ? 1.15f : 0.55f)
                                       + right * (firstPerson ? 0.35f : 0.0f);   // in his right hand

            home = glm::vec3(glm::inverse(panLeft->world()) *
                             glm::vec4(handsWorld, 1.0f));
        }

        glm::vec3 position = glm::mix(home, kHeartRest, travel);

        constexpr float kPi = 3.14159265358979323846f;
        position.y += kHeartArcHeight * std::sin(travel * kPi);

        // A slow bob while it waits to be committed, fading out as it leaves.
        position.y += 0.09f * std::sin(time * 1.6f) * (1.0f - travel);

        heart->position = position;

        // Turns over once during the flight, settling square on the pan.
        heart->rotation.y = 360.0f * Easing::easeOutCubic(t);

        // Beats faster while it is being judged.
        const float rate  = 5.0f + 3.5f * travel;
        const float pulse = 1.0f + 0.07f * std::sin(time * rate);

        // Deliberately non-uniform - wider as it flattens - which is exactly
        // the case that needs the inverse-transpose normal matrix.
        // Back to full size as it flies to the pan.
        const float held = firstPerson ? glm::mix(0.38f, 1.0f, travel) : 1.0f;
        heart->scale = glm::vec3(0.6f * pulse, 0.6f / pulse, 0.6f * pulse) * held;
    }

    // Snakes sway, each segment offset in phase so the chain whips rather
    // than swinging rigidly.
    const float agitation = Easing::clamp01(snakeAgitation);

    for (std::size_t i = 0; i < snakeSegments.size(); ++i)
    {
        const float phase = m_snakePhases[i];

        // Roused, the snakes both whip wider and move faster. Amplitude alone
        // reads as slow motion; frequency alone reads as a nervous twitch.
        const float amplitudeX = 7.0f + 15.0f * agitation;
        const float amplitudeZ = 5.0f + 11.0f * agitation;
        const float speed      = 1.8f + 3.4f * agitation;

        snakeSegments[i]->rotation.x =
            12.0f + amplitudeX * std::sin(time * speed + phase);
        snakeSegments[i]->rotation.z =
            amplitudeZ * std::sin(time * speed * 0.72f + phase * 1.4f);
    }

    // Her arms sway as she hunts, and reach further for him when roused.
    for (std::size_t i = 0; i < m_medusaArms.size(); ++i)
    {
        const float side = m_medusaArmSides[i];
        m_medusaArms[i]->rotation.x = -55.0f - 20.0f * agitation
                                    + (6.0f + 6.0f * agitation) * std::sin(time * (1.3f + 1.5f * agitation) + side);
        m_medusaArms[i]->rotation.z = (22.0f + 4.0f * std::sin(time * 0.9f + side * 1.7f)) * side;
    }

    // --- composite hinge: the lid swings on its rim, not its centre --------
    if (lampLid != nullptr)
    {
        lampLid->rotation.z = 82.0f * m_lid;
    }

    // --- Djinn energy column and its rings ---------------------------------
    if (energyColumn != nullptr)
    {
        energyColumn->visible = m_column > 0.01f;

        const float columnWidth  = 0.55f;
        const float columnHeight = std::max(0.05f, 3.2f * m_column);

        energyColumn->scale = { columnWidth, columnHeight, columnWidth };

        // Rising out of the lamp mouth as it grows.
        energyColumn->position.y = 2.2f + 1.4f * m_column;

        // Translucent so the lamp and the rings read through it - and almost
        // gone while the Djinn stands over the lamp, or it hides his body.
        const float columnShow = 1.0f - 0.9f * Easing::clamp01(djinnPresence);
        energyColumn->material.opacity = 0.42f * m_column * columnShow;

        constexpr float kPi = 3.14159265358979323846f;

        for (std::size_t i = 0; i < energyRings.size(); ++i)
        {
            // Each ring runs the same 0..1 cycle, offset in phase, so they
            // read as a sequence travelling up the column rather than one
            // pulsing blob. fmod keeps each ring looping independently.
            const float offset = static_cast<float>(i) / static_cast<float>(energyRings.size());
            const float cycle  = std::fmod(time * 0.55f + offset, 1.0f);

            // Expands as it rises: small and tight at the lamp mouth, wide
            // and faint by the time it leaves the top.
            const float radius = 0.7f + 2.9f * Easing::easeOutQuad(cycle);

            // The column's own scale is divided out so the rings keep their
            // real-world proportions however tall the column currently is.
            energyRings[i]->scale = {
                radius / columnWidth,
                0.35f  / columnHeight,
                radius / columnWidth
            };

            energyRings[i]->position.y = (-1.4f + 3.4f * cycle) / columnHeight;

            // sin gives a fade in AND out, so rings neither pop into
            // existence at the lamp mouth nor vanish abruptly at the top.
            energyRings[i]->material.opacity =
                m_column * std::sin(cycle * kPi) * 0.9f * columnShow;

            // Cool as they expand and lose energy.
            energyRings[i]->material.emissive =
                glm::mix(glm::vec3(0.45f, 0.95f, 1.0f),
                         glm::vec3(0.10f, 0.35f, 0.65f),
                         cycle);
        }
    }

    // --- Medusa's gaze ------------------------------------------------------
    if (medusaHead != nullptr && medusaRoot != nullptr && traveller != nullptr)
    {
        // Aim at the traveller's head, not their feet.
        const glm::vec3 targetWorld = gazeDriven
            ? gazeAim
            : traveller->worldPosition() + glm::vec3(0.0f, 2.35f, 0.0f);

        // Solve the aim in Medusa's own space. Her body is turned -35 degrees,
        // so a world-space angle would be wrong by exactly that much; pulling
        // the target into her local frame makes the body's pose irrelevant.
        const glm::vec3 targetLocal =
            glm::vec3(glm::inverse(medusaRoot->world()) * glm::vec4(targetWorld, 1.0f));

        const glm::vec3 d = targetLocal - medusaHead->position;

        // localMatrix composes R = Ry * Rx * Rz, so the head's forward is
        //   (sinY*cosX, -sinX, cosY*cosX)
        // and these two are its exact inverse.
        const float aimYaw   = glm::degrees(std::atan2(d.x, d.z));
        const float aimPitch = glm::degrees(
            std::atan2(-d.y, std::sqrt(d.x * d.x + d.z * d.z)));

#ifdef TRIAL_DEBUG_AIM
        // Force a full turn so the aim can be checked against the true
        // direction; see the comparison print below.
        m_head = 1.0f;
#endif

#ifdef TRIAL_DEBUG_AIM
        const float follow = 1.0f;
#else
        const float follow = std::min(1.0f, deltaTime * 20.0f);
#endif
        m_headYaw   += Easing::shortestAngleDelta(m_headYaw, aimYaw * m_head) * follow;
        m_headPitch += (aimPitch * m_head - m_headPitch) * follow;

        medusaHead->rotation.y = m_headYaw;
        medusaHead->rotation.x = m_headPitch;
    }

    // --- the gaze made visible -----------------------------------------------
    if (medusaHead != nullptr)
    {
        // Her eyes flare as an attack is charged - the first thing the player
        // should notice - and smoulder the rest of the time.
        const float eyeLevel = gazeDriven
            ? gazeEye
            : (m_head > 0.01f ? 0.3f + 0.7f * m_head : 0.3f);

        for (const char* eyeName : { "EyeL", "EyeR" })
        {
            if (SceneNode* eye = medusaHead->find(eyeName))
            {
                eye->material.emissive = Materials::eye.emissive * (0.8f + 3.6f * eyeLevel);
            }
        }

        if (gazeBeam != nullptr)
        {
            float width  = 0.0f;
            float length = 0.0f;

            if (gazeDriven)
            {
                width  = gazeBeamWidth;
                length = gazeBeamLength;
            }
            else if (m_head > 0.01f && traveller != nullptr && sanctuaryLevel < 0.05f)
            {
                // The cursed ending: the gaze simply rests on him.
                width  = Easing::smoothstep01(m_head);
                length = glm::length(traveller->worldPosition()
                                     + glm::vec3(0.0f, 2.35f, 0.0f)
                                     - medusaHead->worldPosition()) + 0.6f;
            }

            gazeBeam->visible = (width > 0.02f && length > 0.8f);

            if (gazeBeam->visible)
            {
                // The full cone matches the angle the gameplay test uses, so
                // what is lit is what hurts.
                const float full = 2.0f * length
                                 * std::tan(glm::radians(Tuning::kGazeConeHalf));
                const float w = full * width;

                gazeBeam->scale    = { w, length, w };
                gazeBeam->position = { 0.0f, 0.08f, 0.35f + length * 0.5f };

                // Strong enough to read through dust and falling stone.
                gazeBeam->material.opacity  = 0.12f + 0.30f * width;
                gazeBeam->material.emissive =
                    glm::vec3(0.35f, 0.95f, 0.25f) * (0.8f + 1.5f * width);
            }
        }
    }

    // --- petrification indicator -------------------------------------------
    if (petrifyMeter != nullptr)
    {
        const float height = 0.1f + 2.6f * m_petrify;
        petrifyMeter->scale    = { 0.18f, height, 0.18f };
        petrifyMeter->position = { 1.2f, height * 0.5f, 0.0f };
    }

    // --- the gate ------------------------------------------------------------
    // Always eased, never direct-driven: it is a heavy stone slab and should
    // grind upward regardless of what the state machine is doing.
    m_gate = ease(m_gate, Easing::clamp01(gateTarget), 1.1f);

    if (gate != nullptr)
    {
        constexpr float kDoorHeight = 5.0f;
        gate->position.y = kDoorHeight * 0.5f
                         + kDoorHeight * Easing::smoothstep01(m_gate) * 1.02f;
    }

    // --- shine stones --------------------------------------------------------
    // Emissive only, so this is the whole of their animation.
    for (std::size_t i = 0; i < shineShards.size(); ++i)
    {
        const float pulse = 0.62f + 0.38f * std::sin(time * 1.7f + m_shinePhases[i]);

        shineShards[i]->material.emissive =
            glm::vec3(0.22f, 0.78f, 0.86f) * pulse;
    }

    // --- the treasure --------------------------------------------------------
    if (treasure != nullptr)
    {
        const float reveal = Easing::clamp01(treasureReveal);

        treasure->visible = (reveal > 0.005f) && !treasureTaken;

        // easeOutBack overshoots past 1, so it breaks the floor, rises a
        // little too far and settles - the same curve as the lamp lid, and
        // the reason the arrival reads as an event rather than a slide.
        const float rise = Easing::easeOutBack(reveal);
        treasure->position.y = Easing::mix(kTreasureSunkY, 0.0f, rise);

        if (treasureJewel != nullptr)
        {
            // Turns steadily. Not eased: a constant spin is what makes an
            // object read as "an item", and it never has to stop.
            treasureJewel->rotation.y = std::fmod(time * 52.0f, 360.0f);
            treasureJewel->position.y = kTreasureJewelY
                                      + 0.14f * std::sin(time * 1.7f);

            // A slow tumble on X as well, so the facets catch the torches.
            treasureJewel->rotation.x = 9.0f * std::sin(time * 0.9f);
        }
    }

    // --- the traveller's walk cycle -----------------------------------------
    {
        const float pace = Easing::clamp01(travellerSpeed01);

        // Advance the phase in proportion to speed. Driving it from raw time
        // instead would make the legs cycle at a fixed rate while he slides
        // along at whatever speed he happens to be going - the "moonwalk"
        // that gives away a walk cycle bolted on as an afterthought.
        m_walkPhase += deltaTime * (7.4f * pace);

        // Wrap, or the float loses precision after a long session.
        constexpr float kTwoPi = 6.28318530718f;
        if (m_walkPhase > kTwoPi) { m_walkPhase -= kTwoPi; }

        const float swing = std::sin(m_walkPhase);

        // Amplitude fades with speed, so slowing to a halt eases the limbs
        // back to rest wherever the phase happens to be.
        const float legAmplitude = 36.0f * pace;
        const float armAmplitude = 26.0f * pace;

        if (travellerLegL != nullptr) { travellerLegL->rotation.x =  legAmplitude * swing; }
        if (travellerLegR != nullptr) { travellerLegR->rotation.x = -legAmplitude * swing; }

        // Arms oppose the legs - the left arm goes forward with the right leg.
        if (travellerArmL != nullptr) { travellerArmL->rotation.x = -armAmplitude * swing; }
        if (travellerArmR != nullptr) { travellerArmR->rotation.x =  armAmplitude * swing; }

        if (travellerTorso != nullptr)
        {
            // Bob at twice the stride frequency: the body rises once per step,
            // and there are two steps per full cycle.
            travellerTorso->position.y = 1.75f + 0.05f * pace * std::sin(m_walkPhase * 2.0f);

            // Lean into the run. Positive X rotation tips the top toward local
            // +Z, which is the direction he faces.
            travellerTorso->rotation.x = 7.0f * pace;
        }
    }

    // Torch flames flicker in size; Phase 4 ties light intensity to this.
    // The collapse's torchPower shrinks and dims them on top, down to
    // nothing once a torch has been put out.
    auto powerOf = [this](int id)
    {
        return (id >= 0 && id < static_cast<int>(torchPower.size())) ? torchPower[id] : 1.0f;
    };
    auto dressFlame = [&](SceneNode* flame, const glm::vec3& baseScale, float power)
    {
        flame->scale    = baseScale * (0.35f + 0.65f * power);
        flame->visible  = power > 0.03f;
        flame->material.emissive = kFlame.emissive * (0.25f + 0.75f * power);
    };

    {
        int id = 0;
        for (SceneNode* torch : { torchLeft, torchRight })
        {
            if (torch != nullptr)
            {
                if (SceneNode* flame = torch->find("Flame"))
                {
                    const float f = 1.0f + 0.10f * std::sin(time * 9.0f + torch->position.x);
                    dressFlame(flame, glm::vec3(0.42f, 0.6f, 0.42f) * f, powerOf(id));
                }
            }
            ++id;
        }

        for (std::size_t i = 0; i < corridorTorches.size(); ++i)
        {
            if (SceneNode* flame = corridorTorches[i]->find("Flame"))
            {
                dressFlame(flame, { 0.36f, 0.52f, 0.36f },
                           powerOf(Collapse::kChamberTorches + static_cast<int>(i)));
            }
        }
    }

    // --- the gate opening, and the garden's relics --------------------------------
    if (m_gateRoot != nullptr)
    {
        // Straight down into the floor, which hides it as it goes.
        m_gateRoot->position.y = -7.4f * Easing::smoothstep01(gardenOpen);
        m_gateRoot->visible = gardenOpen < 0.999f;
    }
    // --- dawn ---------------------------------------------------------------------
    if (m_sun != nullptr)
    {
        const float d = Easing::clamp01(dawn);
        const float rise = Easing::smoothstep01(d);

        // The sun climbs over the back wall, deep orange turning to gold.
        m_sun->position = sunPosition();
        m_sun->visible  = d > 0.01f;
        // Strong enough to stay bright through the tone mapping, which
        // turned a weaker one into a pale grey disc.
        m_sun->material.emissive = glm::mix(glm::vec3(1.0f, 0.45f, 0.15f) * 3.0f,
                                            glm::vec3(1.0f, 0.90f, 0.65f) * 3.5f, d);

        // The moon sinks and fades; the stars go out.
        if (m_moon != nullptr)
        {
            m_moon->position.y = 32.0f - 14.0f * rise;
            m_moon->material.emissive = glm::vec3(0.85f, 0.88f, 0.95f) * (1.0f - rise);
            m_moon->visible = rise < 0.98f;
        }
        const float starsLeft = 1.0f - Easing::smoothstep01(d * 1.6f);
        for (std::size_t i = 0; i < m_stars.size(); ++i)
        {
            m_stars[i]->material.emissive = glm::vec3(m_starBrightness[i] * starsLeft);
            m_stars[i]->visible = starsLeft > 0.01f;
        }

        // Clouds: barely there at night, lit pink-orange from below at
        // sunrise, white by morning.
        const glm::vec3 night(0.07f, 0.05f, 0.10f), sunrise(1.0f, 0.55f, 0.45f), day(0.92f, 0.94f, 0.98f);
        const glm::vec3 cloudColour = (d < 0.5f)
            ? glm::mix(night, sunrise, Easing::smoothstep01(d / 0.5f))
            : glm::mix(sunrise, day, Easing::smoothstep01((d - 0.5f) / 0.5f));
        for (std::size_t i = 0; i < m_clouds.size(); ++i)
        {
            m_clouds[i]->material.emissive = cloudColour * 0.8f;
            m_clouds[i]->material.opacity  = 0.85f * Easing::smoothstep01(d * 2.0f);
            m_clouds[i]->visible = d > 0.01f;
            m_clouds[i]->position.x += deltaTime * 0.4f;     // drifting
            if (m_clouds[i]->position.x > 30.0f) { m_clouds[i]->position.x -= 60.0f; }
        }
    }

    // --- the statues: glow, crumble into light, free a soul -------------------
    for (std::size_t i = 0; i < m_statues.size(); ++i)
    {
        Statue& s = m_statues[i];

        // The garden died again (a new run): every statue whole and grey.
        if (gardenWaveRadius <= 0.0f)
        {
            if (s.freed >= 0.0f)
            {
                s.freed = -1.0f;
                s.body->visible = true;
                for (SceneNode* part : s.parts)
                {
                    part->material.emissive = glm::vec3(0.0f);
                    part->material.kd = kStone.kd;
                    part->material.opacity = 1.0f;
                }
            }
            continue;
        }

        if (s.freed < 0.0f)
        {
            if (gardenLifeAt(s.position) > 0.5f)
            {
                s.freed = 0.0f;
                m_freedEvents.push_back(static_cast<int>(i));
            }
            continue;
        }
        s.freed += deltaTime;

        // Gold from within, brightening; the stone warming toward gold.
        const float glow = Easing::smoothstep01(s.freed / Tuning::kSoulGlowTime);
        const float crumble = Easing::clamp01((s.freed - Tuning::kSoulGlowTime)
                                              / Tuning::kSoulCrumbleTime);
        for (SceneNode* part : s.parts)
        {
            part->material.emissive = glm::vec3(1.0f, 0.78f, 0.38f) * 1.3f * glow * (1.0f - crumble);
            part->material.kd = glm::mix(kStone.kd, glm::vec3(0.9f, 0.78f, 0.5f), glow);
            // Fading away as it crumbles - see-through parts go to the
            // sorted transparent pass by themselves.
            part->material.opacity = 1.0f - crumble;
        }
        s.body->visible = crumble < 0.999f;
    }

    // --- the offering ---------------------------------------------------------
    if (m_offering != nullptr)
    {
        m_offering->visible = offeringFlight >= 0.0f;
        if (m_offering->visible)
        {
            m_offeringSpin += deltaTime * 90.0f;
            m_offering->position = offeringPosition();
            m_offering->rotation = { 0.0f, m_offeringSpin, 0.0f };

            // Small in his hands, full size in the ankh, and breathing there.
            const float rest = (offeringFlight >= 1.0f) ? 1.0f + 0.08f * std::sin(time * 3.0f) : 1.0f;
            m_offering->scale = glm::vec3((0.6f + 0.4f * offeringFlight) * rest);
        }
    }

    // The ankh only turns once life has reached it.
    m_relicSpin += deltaTime * 20.0f * gardenLifeAt(gardenAltar);
    for (std::size_t i = 0; i < m_relicSpinners.size(); ++i)
    {
        m_relicSpinners[i]->rotation.y = m_relicSpin + 120.0f * static_cast<float>(i);
    }

    // Each plant's shape follows the wave: fronds lift, flowers open.
    for (Living& l : m_living)
    {
        const float life = Easing::smoothstep01(gardenLifeAt(l.where));
        l.node->position = glm::mix(l.deadPosition, l.alivePosition, life);
        l.node->scale    = glm::mix(l.deadScale,    l.aliveScale,    life);
        l.node->rotation = glm::mix(l.deadRotation, l.aliveRotation, life);
    }
    if (m_relicOrb != nullptr)
    {
        m_relicOrb->material.emissive = glm::vec3(0.2f, 0.7f, 0.8f)
                                      * (0.7f + 0.3f * std::sin(time * 1.6f));
    }

    // --- the traveller as a ghost, while he stands between camera and gate ----
    m_ghost += (Easing::clamp01(travellerGhost) - m_ghost) * std::min(1.0f, deltaTime * 4.0f);
    for (SceneNode* part : { travellerLegL, travellerLegR, travellerTorso,
                             travellerHead, travellerArmL, travellerArmR })
    {
        if (part == nullptr) { continue; }
        // Back to exactly opaque when it is over, so he returns to the
        // opaque pass and casts his shadow again.
        part->material.opacity = ((m_ghost < 0.01f) ? 1.0f : 1.0f - 0.7f * m_ghost)
                               * (1.0f - m_ascendFade);
        if (m_ascendFade >= 1.0f) { part->material.opacity = 1.0f; }
        part->visible = m_ascendFade < 0.999f;
    }

    // --- the gate's rings --------------------------------------------------------
    // Each turns about its centre by the puzzle's angle. The selected one's
    // rim glows gold and its notch brightens; once all three lock, every rim
    // and notch turns the charm's cyan.
    for (int k = 0; k < static_cast<int>(gateRings.size()) && k < 3; ++k)
    {
        SceneNode* ring = gateRings[k];
        // As the gate sinks the rings spin, alternately, one last time.
        const float spin = 360.0f * Easing::smoothstep01(gardenOpen)
                         * ((k % 2 == 0) ? 1.0f : -1.0f);
        ring->rotation = { 0.0f, 0.0f, gateRingAngle[k] + spin };

        const bool  chosen = (k == gateSelected);
        const float pulse  = 0.5f + 0.5f * std::sin(time * 6.0f);

        glm::vec3 rimGlow = chosen ? glm::vec3(0.9f, 0.65f, 0.15f) * (0.45f + 0.35f * pulse)
                                   : glm::vec3(0.0f);
        glm::vec3 notchGlow = glm::vec3(0.55f, 0.42f, 0.12f) * (chosen ? 1.8f : 1.0f);

        const float lock = Easing::clamp01(gateLock);
        rimGlow   = glm::mix(rimGlow,   glm::vec3(0.35f, 0.95f, 1.1f) * 1.2f, lock);
        notchGlow = glm::mix(notchGlow, glm::vec3(0.40f, 1.0f, 1.2f) * 1.6f, lock);

        if (SceneNode* rim = ring->find("Rim"))     { rim->material.emissive = rimGlow; }
        if (SceneNode* notch = ring->find("Notch")) { notch->material.emissive = notchGlow; }
    }

    // --- the sanctuary ----------------------------------------------------------
    if (sanctuaryDome != nullptr)
    {
        const float level = Easing::clamp01(sanctuaryLevel);
        const float radius = Tuning::kSanctuaryRadius * level;

        sanctuaryDome->visible = level > 0.01f;
        sanctuaryDome->scale   = { 2.0f * radius, 1.7f * radius, 2.0f * radius };

        // A slow shimmer; a flare where she presses on it; a stutter in its
        // last seconds, so the player knows it is about to give.
        const float shimmer = 0.85f + 0.15f * std::sin(time * 3.1f);
        const float flicker = 1.0f - 0.65f * sanctuaryWarning
                                   * (0.5f + 0.5f * std::sin(time * 18.0f));

        sanctuaryDome->material.emissive =
            glm::vec3(0.25f, 0.75f, 0.90f) * (shimmer + 1.4f * sanctuaryFlash) * flicker;
        sanctuaryDome->material.opacity =
            (0.10f + 0.10f * sanctuaryFlash) * flicker;

        for (std::size_t i = 0; i < m_runes.size(); ++i)
        {
            m_runes[i]->visible  = level > 0.01f;
            m_runes[i]->position = glm::vec3(0.0f, 0.0f, Tuning::kSanctuaryCentreZ)
                                 + m_runeOffsets[i] * level;
            m_runes[i]->material.emissive = glm::vec3(0.35f, 0.9f, 1.0f)
                * (0.6f + 0.4f * std::sin(time * 2.0f + static_cast<float>(i))) * flicker;
        }
    }

    // --- the charm --------------------------------------------------------------
    if (charm != nullptr && traveller != nullptr)
    {
        m_charmOrbit += deltaTime * 75.0f;
        m_charmSpin  += deltaTime * 140.0f;

        // Its place beside him: a slow circle at shoulder height, bobbing.
        const float a = glm::radians(m_charmOrbit);
        const glm::vec3 orbit = traveller->position + glm::vec3(
            std::cos(a) * 0.95f, 2.3f + 0.12f * std::sin(time * 2.3f), std::sin(a) * 0.95f);

        glm::vec3 place = orbit;
        if (m_charmFlight < 1.0f)
        {
            // Out of the top of the column and over in an arc, like the
            // heart's - a quadratic Bezier with its apex lifted.
            // From the Djinn's own hand when he is there to give it.
            const glm::vec3 from = (djinnPresence > 0.3f)
                ? djinnHand
                : djinnEmitterPosition() + glm::vec3(0.0f, 2.6f, 0.0f);
            const glm::vec3 apex = (from + orbit) * 0.5f + glm::vec3(0.0f, 2.2f, 0.0f);
            const float u = m_charmFlight;
            place = glm::mix(glm::mix(from, apex, u), glm::mix(apex, orbit, u), u);
        }

        // When the sanctuary rises the charm leaves him and hangs at the top
        // of the dome, holding it up.
        // High under the ceiling, above the dome's crown: lower down, it hung
        // right in front of both sanctuary camera shots.
        const float holding = Easing::smoothstep01(sanctuaryLevel);
        if (holding > 0.0f)
        {
            // It guards the edge she presses against, up under the ceiling:
            // between her and him, and behind or above both sanctuary camera
            // shots, so it never covers the gate's rings.
            const glm::vec3 hover(0.0f, 5.5f + 0.1f * std::sin(time * 1.7f),
                                  Tuning::kSanctuaryCentreZ - Tuning::kSanctuaryRadius + 0.3f);
            place = glm::mix(place, hover, holding);
        }

        charm->position = place;
        charm->rotation = { 0.0f, m_charmSpin, 18.0f };
        charm->scale    = glm::vec3((0.35f + 0.65f * m_charmFlight) * m_charmScale
                                    * (1.0f - 0.3f * holding));

        // Hidden in first person: it would sweep past the lens.
        const bool firstPerson = (travellerHead != nullptr && !travellerHead->visible);
        charm->visible = m_charmFlight > 0.001f && m_charmScale > 0.01f && !firstPerson
                      && !charmShattered;

        if (charmGem != nullptr)
        {
            const float pulse = 0.85f + 0.15f * std::sin(time * 5.0f);
            charmGem->material.emissive =
                glm::vec3(0.35f, 0.95f, 1.0f) * (0.35f + 0.65f * m_charmPower) * pulse;
        }
    }

    m_root->updateWorld();

// Build with -DTRIAL_DEBUG_PLACEMENT to dump the world-space frame the heart's
// arc is defined against. The basis vectors must come back as identity: the
// arc is authored in the pan's local space and only equals world space while
// the beam is level.
#ifdef TRIAL_DEBUG_PLACEMENT
    {
        static bool once = false;
        if (!once)
        {
            once = true;
            const glm::mat4& panWorld = panLeft->world();
            printf("[dbg] pan world   = %.3f %.3f %.3f\n",
                   panWorld[3][0], panWorld[3][1], panWorld[3][2]);
            printf("[dbg] pan basis X = %.3f %.3f %.3f\n",
                   panWorld[0][0], panWorld[0][1], panWorld[0][2]);
            printf("[dbg] pan basis Y = %.3f %.3f %.3f\n",
                   panWorld[1][0], panWorld[1][1], panWorld[1][2]);
            const glm::vec3 h = heart->worldPosition();
            printf("[dbg] heart@home  = %.3f %.3f %.3f\n", h.x, h.y, h.z);
            const glm::vec3 t = traveller->worldPosition();
            printf("[dbg] traveller   = %.3f %.3f %.3f\n", t.x, t.y, t.z);
            fflush(stdout);
        }
    }
#endif

#ifdef TRIAL_DEBUG_AIM
    {
        static bool onceAim = false;
        if (!onceAim && medusaHead != nullptr && traveller != nullptr)
        {
            onceAim = true;

            const glm::vec3 eye  = medusaHead->worldPosition();
            const glm::vec3 want = glm::normalize(
                (traveller->worldPosition() + glm::vec3(0.0f, 2.35f, 0.0f)) - eye);
            const glm::vec3 got  = medusaHead->worldForward();

            printf("[aim] head at   = %.3f %.3f %.3f\n", eye.x, eye.y, eye.z);
            printf("[aim] want dir  = %.3f %.3f %.3f\n", want.x, want.y, want.z);
            printf("[aim] got  dir  = %.3f %.3f %.3f\n", got.x, got.y, got.z);
            printf("[aim] dot       = %.5f  (1.000 = pointing exactly at target)\n",
                   glm::dot(want, got));
            fflush(stdout);
        }
    }
#endif

    // Lights read world positions, so they must be rebuilt only after the
    // transforms above have been flushed through the tree.
    updateLights(time);
}

void Scene::updateLights(float time)
{
    lights.clear();

    // --- two warm torch point lights ---------------------------------------
    // Anchored to the flame nodes, so they inherit any movement for free.
    m_shadowLight = -1;

    // In the garden the chamber's and corridor's torches are far behind him
    // and light nothing he can see: the budget goes to the garden instead.
    const bool inGarden = traveller != nullptr
                       && traveller->position.z > Tuning::kGardenFrontZ;

    int chamberTorchId = -1;
    for (SceneNode* torch : { torchLeft, torchRight })
    {
        ++chamberTorchId;
        if (torch == nullptr || inGarden) { continue; }

        SceneNode* flame = torch->find("Flame");
        if (flame == nullptr) { continue; }

        const float power = torchPower[chamberTorchId];
        if (power < 0.02f) { continue; }

        // The left torch casts the shadow map; remember where it lands in
        // the list, rather than assuming it is first.
        if (chamberTorchId == 0) { m_shadowLight = static_cast<int>(lights.size()); }

        Light torchLight;
        torchLight.type      = LightType::Point;
        torchLight.position  = flame->worldPosition();
        torchLight.color     = { 1.0f, 0.58f, 0.24f };

        // Two summed sines at unrelated frequencies read as an irregular
        // flicker; a single sine reads as a mechanical pulse.
        const float seed = torch->position.x;
        torchLight.intensity = (2.5f
                                + 0.30f * std::sin(time * 8.3f + seed)
                                + 0.16f * std::sin(time * 19.7f + seed * 2.0f))
                             * power;

        torchLight.constant  = 1.0f;
        torchLight.linear    = 0.07f;
        torchLight.quadratic = 0.012f;

        lights.push_back(torchLight);
    }

    // --- the glowing heart carries its own light ----------------------------
    // Anchored to the heart node, so it rides the arc and then the pan tilt
    // for free. Brightest in flight, when it is the focus of the shot.
    if (heart != nullptr && heart->visible)
    {
        Light heartLight;
        heartLight.type      = LightType::Point;
        heartLight.position  = heart->worldPosition();
        heartLight.color     = { 1.0f, 0.22f, 0.26f };
        heartLight.intensity = 1.5f + 1.6f * Easing::smoothstep01(heartPlace);

        // Tight falloff: it should pool on the pan, not light the room.
        heartLight.constant  = 1.0f;
        heartLight.linear    = 0.22f;
        heartLight.quadratic = 0.14f;

        lights.push_back(heartLight);
    }

    // --- the souls: the brightest few light the garden as they go -------------
    {
        int lit = 0;
        for (int i = 0; i < soulCount() && lit < 3; ++i)
        {
            if (static_cast<int>(lights.size()) >= kMaxLights) { break; }
            const Statue& s = m_statues[i];
            if (s.freed < 0.0f) { continue; }

            // While the statue glows, its chest; after, the soul - until it
            // is high enough to light nothing.
            const bool rising = s.freed >= Tuning::kSoulGlowTime;
            const glm::vec3 at = rising ? soulPosition(i) : statueChest(i);
            const float strength = rising ? soulGlow(i) * Easing::clamp01(1.0f - (at.y - 2.0f) / 10.0f)
                                          : Easing::smoothstep01(s.freed / Tuning::kSoulGlowTime);
            if (strength < 0.05f) { continue; }

            Light soul;
            soul.type      = LightType::Point;
            soul.position  = at;
            soul.color     = { 1.0f, 0.85f, 0.5f };
            soul.intensity = 2.2f * strength;
            soul.constant  = 1.0f;
            soul.linear    = 0.2f;
            soul.quadratic = 0.12f;
            lights.push_back(soul);
            ++lit;
        }
    }

    // --- Ra's boat: a warm light over the clouds -----------------------------
    if (m_boat != nullptr && m_boatLevel > 0.01f && static_cast<int>(lights.size()) < kMaxLights)
    {
        Light boat;
        boat.type      = LightType::Point;
        boat.position  = m_boat->position + glm::vec3(0.0f, 4.0f, 0.0f);
        boat.color     = { 1.0f, 0.82f, 0.5f };
        boat.intensity = 3.5f * m_boatLevel;
        boat.constant  = 1.0f;
        boat.linear    = 0.05f;
        boat.quadratic = 0.008f;
        lights.push_back(boat);
    }

    // --- the offering on the altar: the garden's warm heart -------------------
    if (m_offering != nullptr && offeringFlight >= 0.0f
        && static_cast<int>(lights.size()) < kMaxLights)
    {
        Light heart;
        heart.type      = LightType::Point;
        heart.position  = offeringPosition();
        heart.color     = { 1.0f, 0.80f, 0.45f };
        heart.intensity = (2.0f + 2.5f * offeringFlight) * (1.0f + 0.15f * std::sin(time * 3.0f));
        heart.constant  = 1.0f;
        heart.linear    = 0.09f;
        heart.quadratic = 0.02f;
        lights.push_back(heart);
    }

    // --- the treasure's own glow ---------------------------------------------
    if (treasure != nullptr && treasure->visible && treasureJewel != nullptr)
    {
        Light glow;
        glow.type      = LightType::Point;
        glow.position  = treasureJewel->worldPosition();
        glow.color     = { 1.0f, 0.82f, 0.36f };

        // Pulses, so it draws the eye across the room the moment it appears.
        glow.intensity = (3.0f + 0.7f * std::sin(time * 3.1f))
                       * Easing::clamp01(treasureReveal);

        glow.constant  = 1.0f;
        glow.linear    = 0.10f;
        glow.quadratic = 0.028f;

        lights.push_back(glow);
    }

    // --- Djinn energy: a cold point light with sharp falloff ----------------
    if (energyColumn != nullptr && m_column > 0.01f)
    {
        Light djinn;
        djinn.type      = LightType::Point;
        // Up into his chest while he stands over the lamp.
        djinn.position  = glm::mix(energyColumn->worldPosition() + glm::vec3(0.0f, 1.2f, 0.0f),
                                   djinnChest, Easing::clamp01(djinnPresence));
        djinn.color     = { 0.22f, 0.85f, 1.0f };
        djinn.intensity = 5.0f * m_column;

        // Much tighter attenuation than the torches, so it reads as a local
        // magical glow rather than room lighting.
        djinn.constant  = 1.0f;
        djinn.linear    = 0.14f;
        djinn.quadratic = 0.06f;

        lights.push_back(djinn);
    }

    // --- Medusa's eyes: two narrow spotlights -------------------------------
    const float spotLevel = gazeDriven ? gazeEye : m_head;
    if (medusaHead != nullptr && spotLevel > 0.01f)
    {
        const glm::vec3 gaze = medusaHead->worldForward();

        for (const char* eyeName : { "EyeL", "EyeR" })
        {
            SceneNode* eye = medusaHead->find(eyeName);
            if (eye == nullptr) { continue; }

            Light spot;
            spot.type      = LightType::Spot;
            spot.position  = eye->worldPosition();
            spot.direction = gaze;
            spot.color     = { 0.55f, 1.0f, 0.35f };
            // Fiercer as the stone takes hold, so the gaze is visibly doing
            // the work rather than merely pointing at him.
            spot.intensity = 8.0f * spotLevel * (1.0f + 1.1f * m_petrify);

            spot.constant  = 1.0f;
            spot.linear    = 0.05f;
            spot.quadratic = 0.010f;

            // Narrow cone with a soft edge, per PROJECT_PLAN section 5.
            spot.innerAngle = 12.0f;
            spot.outerAngle = 18.0f;

            lights.push_back(spot);
        }
    }

    // --- corridor torches, nearest few only ---------------------------------
    // There are five down the corridor and a hard cap on how many lights the
    // shader can take. Uploading only the closest keeps the count bounded
    // however long the corridor gets, and the far ones contribute almost
    // nothing anyway once attenuation has had its way with them.
    if (!corridorTorches.empty() && traveller != nullptr && !inGarden)
    {
        constexpr int kCorridorTorchBudget = 2;

        const glm::vec3 listener = traveller->worldPosition();

        // Small fixed-size selection rather than a sort: with five candidates
        // and a budget of two, repeatedly taking the nearest is cheaper and
        // allocates nothing.
        std::vector<const SceneNode*> chosen;
        std::vector<float> chosenPower;
        std::vector<bool> used(corridorTorches.size(), false);

        for (int pick = 0; pick < kCorridorTorchBudget; ++pick)
        {
            int   best = -1;
            float bestDistance = 0.0f;

            for (std::size_t i = 0; i < corridorTorches.size(); ++i)
            {
                if (used[i]) { continue; }

                // A torch that has been put out lights nothing; spend the
                // budget on the next lit one instead.
                if (torchPower[Collapse::kChamberTorches + i] < 0.05f) { continue; }

                const glm::vec3 d = corridorTorches[i]->worldPosition() - listener;
                const float d2 = glm::dot(d, d);

                if (best < 0 || d2 < bestDistance)
                {
                    best = static_cast<int>(i);
                    bestDistance = d2;
                }
            }

            if (best < 0) { break; }
            used[best] = true;
            chosen.push_back(corridorTorches[best]);
            chosenPower.push_back(torchPower[Collapse::kChamberTorches + best]);
        }

        for (std::size_t c = 0; c < chosen.size(); ++c)
        {
            const SceneNode* torch = chosen[c];
            const SceneNode* flame = const_cast<SceneNode*>(torch)->find("Flame");
            if (flame == nullptr) { continue; }

            Light light;
            light.type     = LightType::Point;
            light.position = flame->worldPosition();
            light.color    = { 1.0f, 0.55f, 0.22f };

            const float seed = torch->position.z;
            light.intensity = (2.2f
                               + 0.28f * std::sin(time * 7.9f + seed)
                               + 0.14f * std::sin(time * 17.3f + seed * 2.0f))
                            * chosenPower[c];

            light.constant  = 1.0f;
            light.linear    = 0.08f;
            light.quadratic = 0.015f;

            lights.push_back(light);
        }
    }

    // --- the nearest shine stone casts for real ------------------------------
    // Just one. Emissive geometry glows but lights nothing, so without this
    // the crystals would float in a black corridor. One is enough to pool
    // colour on the floor, and keeps the light count comfortably inside the
    // shader's twelve.
    if (!shineClusters.empty() && traveller != nullptr)
    {
        const glm::vec3 listener = traveller->worldPosition();

        const SceneNode* best = nullptr;
        float bestDistance = 0.0f;

        for (const SceneNode* cluster : shineClusters)
        {
            const glm::vec3 d = cluster->worldPosition() - listener;
            const float d2 = glm::dot(d, d);

            if (best == nullptr || d2 < bestDistance)
            {
                best = cluster;
                bestDistance = d2;
            }
        }

        if (best != nullptr)
        {
            Light shine;
            shine.type      = LightType::Point;
            shine.position  = best->worldPosition() + glm::vec3(0.0f, 0.4f, 0.0f);
            shine.color     = { 0.28f, 0.82f, 0.92f };
            shine.intensity = 2.0f + 0.5f * std::sin(time * 1.7f);
            shine.constant  = 1.0f;
            shine.linear    = 0.14f;
            shine.quadratic = 0.05f;

            lights.push_back(shine);
        }
    }

    // --- the way out ----------------------------------------------------------
    // A cool, bright pool at the exit, so the goal reads from far down the
    // corridor. It is the only thing in the chamber lit like daylight.
    {
        Light exitLight;
        exitLight.type      = LightType::Point;
        exitLight.position  = { 0.0f, 4.2f, Tuning::kGateSlabZ - 1.1f };   // lights the gate's face
        exitLight.color     = { 0.80f, 0.90f, 1.0f };
        exitLight.intensity = 5.5f + 14.0f * Easing::clamp01(exitGlow);

        // Once the gate is down it becomes the garden's moonlight: high over
        // the relics, cool, reaching every wall.
        if (gardenOpen > 0.01f)
        {
            // ...turning to warm sunlight from the sun's side at dawn.
            const float d = Easing::smoothstep01(dawn);
            exitLight.position  = glm::mix(glm::vec3(0.0f, 8.0f, 82.0f), glm::vec3(4.0f, 14.0f, 94.0f), d);
            exitLight.color     = glm::mix(glm::vec3(0.72f, 0.82f, 1.0f), glm::vec3(1.0f, 0.84f, 0.60f), d);
            exitLight.intensity = (2.5f + 3.5f * Easing::smoothstep01(gardenOpen)) * (1.0f + 0.8f * d);
            exitLight.linear    = glm::mix(0.04f, 0.02f, d);
            exitLight.quadratic = glm::mix(0.004f, 0.0015f, d);
        }
        exitLight.constant  = 1.0f;
        exitLight.linear    = 0.05f;
        exitLight.quadratic = 0.006f;
        lights.push_back(exitLight);
    }

    // --- dim blue directional fill ------------------------------------------
    // Stops the far walls reading as pure black without flattening the scene.
    Light fill;
    fill.type      = LightType::Directional;
    fill.direction = { -0.3f, -1.0f, -0.45f };
    fill.color     = { 0.30f, 0.36f, 0.62f };
    fill.intensity = 0.22f;
    if (dawn > 0.0f)
    {
        // Morning: warm, stronger, coming from the sun behind the back wall.
        const float d = Easing::smoothstep01(dawn);
        fill.color     = glm::mix(fill.color, glm::vec3(1.0f, 0.84f, 0.64f), d);
        fill.intensity = 0.22f + 0.45f * d;
        fill.direction = glm::normalize(glm::mix(fill.direction, glm::vec3(-0.15f, -0.5f, -1.0f), d));
    }
    if (m_ascendNight > 0.0f)
    {
        // Night over the clouds: a cool, dim moonlit fill for the stars.
        fill.color     = glm::mix(fill.color, glm::vec3(0.30f, 0.36f, 0.70f), m_ascendNight);
        fill.intensity *= 1.0f - 0.6f * m_ascendNight;
    }
    lights.push_back(fill);

    // --- the charm protecting him ----------------------------------------------
    // A small cold glow that travels with him down the dark corridor.
    if (charm != nullptr && m_charmFlight > 0.01f && m_charmScale > 0.01f && !charmShattered
        && static_cast<int>(lights.size()) < kMaxLights)
    {
        Light glow;
        glow.type      = LightType::Point;
        glow.position  = charm->position;
        glow.color     = { 0.35f, 0.90f, 1.0f };
        // Much brighter and wider while it holds the sanctuary up: it is the
        // dome's light source.
        const float holding = Easing::clamp01(sanctuaryLevel);
        glow.intensity = (1.6f + 2.6f * holding) * m_charmFlight * m_charmScale * m_charmPower;
        glow.constant  = 1.0f;
        glow.linear    = Easing::mix(0.30f, 0.10f, holding);
        glow.quadratic = Easing::mix(0.45f, 0.04f, holding);
        lights.push_back(glow);
    }

    // --- a firefly mid-flash ----------------------------------------------------
    // The one light in the scene that wanders. Very tight falloff, so it
    // pools on whatever it drifts past and lights nothing across the room.
    // Added last and only if there is room: the room's own lights come first.
    if (fireflyLightLevel > 0.01f && static_cast<int>(lights.size()) < kMaxLights)
    {
        Light firefly;
        firefly.type      = LightType::Point;
        firefly.position  = fireflyLightPosition;
        firefly.color     = { 0.65f, 1.0f, 0.30f };
        firefly.intensity = 1.8f * fireflyLightLevel;
        firefly.constant  = 1.0f;
        firefly.linear    = 0.4f;
        firefly.quadratic = 0.9f;
        lights.push_back(firefly);
    }
}

void Scene::buildGate()
{
    // The constellation gate: a slab right across the end of the corridor with
    // three concentric stone rings on its face. Each ring is a disc; the
    // smaller ones sit in front of the bigger, so what shows of each is a
    // band. Each hangs from its own pivot at the shared centre, so turning
    // one is a single rotation about Z - the rings, their rims, their gold
    // notches and carved marks all turn together.
    SceneNode* gateRoot = m_root->createChild("ConstellationGate");
    m_gateRoot = gateRoot;

    const float z      = Tuning::kGateSlabZ;
    const float face   = z - 0.3f;
    const float centreY = 3.3f;

    Material slab = kSandstone;
    slab.uvScale = { 3.0f, 2.5f };
    add(gateRoot, "Slab", &m_cube, { 0.0f, 3.5f, z },
        { Tuning::kCorridorHalfWidth * 2.0f + 0.6f, 7.0f, 0.6f }, slab);

    Material notchGlow = kGold;
    notchGlow.emissive = { 0.55f, 0.42f, 0.12f };

    Material carving;
    carving.ka = { 0.02f, 0.02f, 0.02f };
    carving.kd = { 0.06f, 0.05f, 0.04f };
    carving.ks = { 0.0f, 0.0f, 0.0f };

    const float radius[3]    = { 2.5f, 1.8f, 1.1f };   // outer, middle, inner
    const float bandMiddle[3] = { 2.15f, 1.45f, 0.8f }; // where each band shows

    gateCentre = { 0.0f, centreY, face };
    for (int k = 0; k < 3; ++k) { gateBand[k] = bandMiddle[k]; }
    gateSocketRadius = 2.9f;
    const Material* stone[3] = { &kStone, &kSandstone, &kDarkStone };

    for (int k = 0; k < 3; ++k)
    {
        SceneNode* pivot = gateRoot->createChild("GateRing");
        pivot->position = { 0.0f, centreY, face - 0.1f * static_cast<float>(k + 1) };

        SceneNode* disc = add(pivot, "Disc", &m_cylinder, { 0.0f, 0.0f, 0.0f },
                              { 2.0f * radius[k], 0.16f, 2.0f * radius[k] }, *stone[k]);
        disc->rotation = { 90.0f, 0.0f, 0.0f };   // its axis now along Z

        SceneNode* rim = add(pivot, "Rim", &m_thinTorus, { 0.0f, 0.0f, -0.08f },
                             { 2.0f * radius[k], 2.0f * radius[k], 2.0f * radius[k] }, kGold);
        rim->rotation = { 90.0f, 0.0f, 0.0f };

        // The notch: the one gold arrow on the band, pointing outward. Part 3
        // turns the rings until each notch matches the fireflies' pattern.
        add(pivot, "Notch", &m_cone, { 0.0f, bandMiddle[k], -0.12f },
            { 0.36f, 0.42f, 0.16f }, notchGlow);

        // Carved marks round the rest of the band, so its turning shows.
        for (int m = 1; m < 6; ++m)
        {
            const float a = glm::radians(60.0f * static_cast<float>(m));
            SceneNode* mark = add(pivot, "Mark", &m_cube,
                                  { std::sin(a) * bandMiddle[k], std::cos(a) * bandMiddle[k], -0.09f },
                                  { 0.08f, 0.32f, 0.03f }, carving);
            mark->rotation = { 0.0f, 0.0f, -60.0f * static_cast<float>(m) };
        }

        gateRings.push_back(pivot);
    }

    // The boss at the centre, and six sockets round the outside where the
    // fireflies will settle to show the pattern.
    add(gateRoot, "Boss", &m_sphere, { 0.0f, centreY, face - 0.42f },
        { 0.9f, 0.9f, 0.45f }, kGold);

    for (int i = 0; i < 6; ++i)
    {
        const float a = glm::radians(60.0f * static_cast<float>(i));
        add(gateRoot, "Socket", &m_sphere,
            { std::sin(a) * 2.9f, centreY + std::cos(a) * 2.9f, face - 0.04f },
            { 0.32f, 0.32f, 0.12f }, kDarkStone);
    }
}

void Scene::buildSanctuary()
{
    // A half-sphere of cold light (the floor hides the lower half), drawn in
    // the transparent pass, which does not cull - so it shows from inside too.
    sanctuaryDome = m_root->createChild("SanctuaryDome");
    sanctuaryDome->mesh = &m_sphere;
    sanctuaryDome->position = { 0.0f, 0.0f, Tuning::kSanctuaryCentreZ };
    sanctuaryDome->visible = false;

    Material dome;
    dome.ka = { 0.0f, 0.0f, 0.0f };
    dome.kd = { 0.0f, 0.0f, 0.0f };
    dome.ks = { 0.3f, 0.5f, 0.6f };
    dome.shininess = 48.0f;
    dome.emissive = { 0.25f, 0.75f, 0.90f };
    dome.opacity  = 0.12f;
    sanctuaryDome->material = dome;

    // Rune stones round its foot, wherever the circle crosses open floor.
    Material rune;
    rune.ka = { 0.02f, 0.05f, 0.06f };
    rune.kd = { 0.10f, 0.30f, 0.35f };
    rune.ks = { 0.6f, 0.9f, 1.0f };
    rune.emissive = { 0.35f, 0.9f, 1.0f };

    for (int i = 0; i < 32; ++i)
    {
        const float a = glm::radians(360.0f * static_cast<float>(i) / 32.0f);
        const glm::vec3 offset(std::sin(a) * Tuning::kSanctuaryRadius * 0.97f, 0.03f,
                               std::cos(a) * Tuning::kSanctuaryRadius * 0.97f);
        if (std::fabs(offset.x) > Tuning::kCorridorHalfWidth - 0.2f) { continue; }
        if (Tuning::kSanctuaryCentreZ + offset.z > Tuning::kGateSlabZ - 0.35f) { continue; }

        SceneNode* stone = add(m_root.get(), "Rune", &m_sphere, offset,
                               { 0.3f, 0.06f, 0.3f }, rune);
        stone->visible = false;
        m_runes.push_back(stone);
        m_runeOffsets.push_back(offset);
    }
}

void Scene::buildGarden()
{
    // A small walled garden open to the night sky, beyond the constellation
    // gate - dead when he finds it. Every plant has a living look and a dead
    // one: its colours are swapped in the shader (Material::living) as the
    // wave of life passes each pixel, and its shape - fronds lifting, flowers
    // opening - is swapped per node through m_living.
    SceneNode* garden = m_root->createChild("HiddenGarden");
    m_gardenRoot = garden;

    const float front = Tuning::kGardenFrontZ;
    const float back  = Tuning::kGardenBackZ;
    const float half  = Tuning::kGardenHalfWidth;
    const float midZ  = (front + back) * 0.5f;
    const float depth = back - front;

    std::mt19937 rng(424242u);
    auto random = [&rng](float low, float high)
    {
        std::uniform_real_distribution<float> dist(low, high);
        return dist(rng);
    };

    // A living material: the alive colours as given, and what it looks like
    // dead - dry, grey-brown, no glow.
    auto living = [](Material alive, const glm::vec3& deadKd)
    {
        alive.living       = true;
        alive.deadKd       = deadKd;
        alive.deadKa       = deadKd * 0.18f;
        alive.deadKs       = { 0.03f, 0.03f, 0.03f };
        alive.deadEmissive = { 0.0f, 0.0f, 0.0f };
        return alive;
    };

    // Registers a node whose SHAPE changes with life.
    auto shaped = [this](SceneNode* node, const glm::vec3& where) -> Living&
    {
        Living l;
        l.node = node;
        l.where = where;
        l.alivePosition = l.deadPosition = node->position;
        l.aliveScale    = l.deadScale    = node->scale;
        l.aliveRotation = l.deadRotation = node->rotation;
        m_living.push_back(l);
        return m_living.back();
    };

    // --- materials ---------------------------------------------------------------
    Material grassAlive;
    // A deep, natural green: brighter than this read as flat lime under the
    // moon, the jewel's light and the wave's glow together.
    grassAlive.ka = { 0.02f, 0.05f, 0.015f };  grassAlive.kd = { 0.045f, 0.19f, 0.035f };
    grassAlive.ks = { 0.02f, 0.04f, 0.02f };  grassAlive.shininess = 6.0f;
    const Material grass = living(grassAlive, { 0.13f, 0.10f, 0.06f });   // dry dead earth; lighter washed out to white

    Material leafAlive = grassAlive;
    leafAlive.ka = { 0.06f, 0.16f, 0.05f };  leafAlive.kd = { 0.20f, 0.55f, 0.16f };
    // Leaves glow faintly green of their own accord: lit only from above,
    // fronds and bushes otherwise read as black even when alive.
    leafAlive.ks = { 0.15f, 0.25f, 0.15f };  leafAlive.emissive = { 0.05f, 0.17f, 0.04f };
    const Material leaf = living(leafAlive, { 0.28f, 0.22f, 0.14f });

    Material darkLeafAlive = leafAlive;
    darkLeafAlive.kd = { 0.12f, 0.40f, 0.12f };  darkLeafAlive.emissive = { 0.035f, 0.12f, 0.03f };
    const Material darkLeaf = living(darkLeafAlive, { 0.22f, 0.17f, 0.11f });

    Material trunk;
    trunk.ka = { 0.05f, 0.04f, 0.03f };  trunk.kd = { 0.36f, 0.25f, 0.15f };
    trunk.ks = { 0.05f, 0.05f, 0.05f };  trunk.shininess = 6.0f;

    Material waterAlive;
    waterAlive.ka = { 0.02f, 0.05f, 0.08f };  waterAlive.kd = { 0.08f, 0.25f, 0.38f };
    waterAlive.ks = { 0.9f, 0.95f, 1.0f };    waterAlive.shininess = 96.0f;
    waterAlive.emissive = { 0.05f, 0.18f, 0.26f };   // it glows once alive
    waterAlive.opacity = 0.75f;
    Material water = living(waterAlive, { 0.05f, 0.06f, 0.07f });
    water.deadKs = { 0.3f, 0.3f, 0.3f };          // still water still shines
    water.rayTraced = true;                       // a ray-traced mirror

    Material relicGoldAlive = kGold;
    relicGoldAlive.emissive = { 0.35f, 0.26f, 0.08f };
    const Material relicGold = living(relicGoldAlive, kGold.kd * 0.42f);

    Material crystalAlive;
    crystalAlive.ka = { 0.05f, 0.14f, 0.16f };  crystalAlive.kd = { 0.14f, 0.52f, 0.58f };
    crystalAlive.ks = { 0.75f, 0.95f, 1.0f };   crystalAlive.shininess = 96.0f;
    crystalAlive.emissive = { 0.2f, 0.7f, 0.8f };
    crystalAlive.opacity = 0.88f;
    Material crystal = living(crystalAlive, { 0.12f, 0.16f, 0.18f });
    crystal.deadEmissive = { 0.01f, 0.03f, 0.035f };

    Material sky;
    sky.ka = { 0.0f, 0.0f, 0.0f };  sky.kd = { 0.0f, 0.0f, 0.0f };  sky.ks = { 0.0f, 0.0f, 0.0f };

    Material wallMat = kSandstone;
    wallMat.uvScale = { 6.0f, 2.0f };

    // --- ground and walls ----------------------------------------------------------
    add(garden, "Lawn", &m_plane, { 0.0f, 0.001f, midZ }, { 2.0f * half, 1.0f, depth }, grass);

    add(garden, "WallL", &m_cube, { -(half + 0.3f), 3.0f, midZ }, { 0.6f, 6.0f, depth + 0.6f }, wallMat);
    add(garden, "WallR", &m_cube, {  (half + 0.3f), 3.0f, midZ }, { 0.6f, 6.0f, depth + 0.6f }, wallMat);
    // The back wall is low, so the garden looks out over the desert to the
    // horizon - where the sun will rise.
    add(garden, "WallBack", &m_cube, { 0.0f, 1.2f, back + 0.3f }, { 2.0f * half + 1.2f, 2.4f, 0.6f }, wallMat);
    {
        Material sand;
        sand.ka = { 0.12f, 0.09f, 0.06f };  sand.kd = { 0.78f, 0.60f, 0.40f };
        sand.ks = { 0.05f, 0.05f, 0.04f };  sand.shininess = 4.0f;
        const glm::vec4 dunes[7] = {
            { -45.0f, 120.0f, 46.0f,  9.0f }, {  10.0f, 128.0f, 52.0f, 11.0f },
            {  55.0f, 118.0f, 40.0f,  8.0f }, { -20.0f, 150.0f, 60.0f, 15.0f },
            {  40.0f, 160.0f, 70.0f, 17.0f }, { -70.0f, 140.0f, 50.0f, 12.0f },
            {   0.0f, 104.0f, 34.0f,  5.0f },
        };
        for (const glm::vec4& d : dunes)
        {
            add(garden, "Dune", &m_sphere, { d.x, -d.w * 0.35f, d.y }, { d.z, d.w, d.z * 0.5f }, sand);
        }
    }
    const float sideW = half - Tuning::kCorridorHalfWidth;
    for (float side : { -1.0f, 1.0f })
    {
        add(garden, "WallFront", &m_cube,
            { side * (Tuning::kCorridorHalfWidth + sideW * 0.5f + 0.3f), 3.0f, front },
            { sideW + 0.6f, 6.0f, 0.6f }, wallMat);
    }

    // Ivy down the walls: withered and shrunk up when dead.
    for (int i = 0; i < 18; ++i)
    {
        const float len = random(1.2f, 3.6f);
        const float side = (i % 2 == 0) ? -1.0f : 1.0f;
        const float z = front + 1.0f + random(0.0f, depth - 2.0f);
        SceneNode* ivy = add(garden, "Ivy", &m_cube, { side * (half - 0.02f), 6.0f - len * 0.5f, z },
                             { 0.08f, len, random(0.25f, 0.6f) }, (i % 3 == 0) ? leaf : darkLeaf);
        Living& l = shaped(ivy, ivy->position);
        l.deadScale.y = len * 0.45f;
        l.deadPosition.y = 6.0f - len * 0.225f;
    }

    // --- a path of stepping stones to the relics ---------------------------------------
    for (int i = 0; i < 4; ++i)
    {
        add(garden, "SteppingStone", &m_cylinder,
            { random(-0.2f, 0.2f), 0.04f, front + 1.0f + 1.4f * static_cast<float>(i) },
            { 0.95f, 0.08f, 0.95f }, kStone);
    }

    // --- the three relics ----------------------------------------------------------------
    // The ankh, on a stepped pedestal at the heart of the garden: the altar.
    {
        const glm::vec3 at(0.0f, 0.0f, front + 7.5f);
        SceneNode* relic = garden->createChild("RelicAnkh");
        relic->position = at;
        add(relic, "Step1", &m_cube, { 0.0f, 0.2f, 0.0f }, { 2.0f, 0.4f, 2.0f }, kSandstone);
        add(relic, "Step2", &m_cube, { 0.0f, 0.6f, 0.0f }, { 1.5f, 0.4f, 1.5f }, kSandstone);
        add(relic, "Plinth", &m_cube, { 0.0f, 1.25f, 0.0f }, { 1.0f, 0.9f, 1.0f }, kDarkStone);

        SceneNode* ankh = relic->createChild("Ankh");
        ankh->position = { 0.0f, 1.7f, 0.0f };
        add(ankh, "Stem", &m_cube, { 0.0f, 0.55f, 0.0f }, { 0.22f, 1.1f, 0.15f }, relicGold);
        add(ankh, "Arms", &m_cube, { 0.0f, 0.95f, 0.0f }, { 0.95f, 0.2f, 0.15f }, relicGold);
        add(ankh, "Loop", &m_torus, { 0.0f, 1.45f, 0.0f }, { 0.75f, 0.9f, 0.75f }, relicGold)
            ->rotation = { 90.0f, 0.0f, 0.0f };
        m_relicSpinners.push_back(ankh);

        gardenRelics.push_back(at + glm::vec3(0.0f, 2.6f, 0.0f));
        gardenObstacles.push_back({ at.x, at.z, 1.05f });
        gardenAltar = at;

        // The offering: the treasure's own jewel, hidden until he lays it here.
        m_offering = m_root->createChild("Offering");
        m_offering->visible = false;
        add(m_offering, "GemTop", &m_cone, { 0.0f, 0.16f, 0.0f }, { 0.62f, 0.55f, 0.62f }, kTreasure);
        add(m_offering, "GemBottom", &m_cone, { 0.0f, -0.16f, 0.0f }, { 0.62f, 0.55f, 0.62f }, kTreasure)
            ->rotation = { 180.0f, 0.0f, 0.0f };
    }
    // A crystal orb on a column, to the left. It breathes light - once alive.
    {
        const glm::vec3 at(-5.0f, 0.0f, front + 5.5f);
        SceneNode* relic = garden->createChild("RelicOrb");
        relic->position = at;
        add(relic, "Column", &m_cylinder, { 0.0f, 1.0f, 0.0f }, { 0.7f, 2.0f, 0.7f }, kSandstone);
        add(relic, "Cap", &m_cube, { 0.0f, 2.08f, 0.0f }, { 0.95f, 0.16f, 0.95f }, kDarkStone);
        m_relicOrb = add(relic, "Orb", &m_sphere, { 0.0f, 2.55f, 0.0f }, { 0.75f, 0.75f, 0.75f }, crystal);

        gardenRelics.push_back(at + glm::vec3(0.0f, 2.5f, 0.0f));
        gardenObstacles.push_back({ at.x, at.z, 0.55f });
    }
    // A gold-capped obelisk, to the right.
    {
        const glm::vec3 at(5.0f, 0.0f, front + 5.5f);
        SceneNode* relic = garden->createChild("RelicObelisk");
        relic->position = at;
        add(relic, "Base", &m_cube, { 0.0f, 0.15f, 0.0f }, { 1.15f, 0.3f, 1.15f }, kSandstone);
        add(relic, "Shaft", &m_cube, { 0.0f, 1.9f, 0.0f }, { 0.6f, 3.2f, 0.6f }, kDarkStone);
        add(relic, "Pyramidion", &m_cone, { 0.0f, 3.8f, 0.0f }, { 0.62f, 0.6f, 0.62f }, relicGold);
        add(relic, "Band", &m_torus, { 0.0f, 3.2f, 0.0f }, { 0.75f, 0.4f, 0.75f }, relicGold);

        gardenRelics.push_back(at + glm::vec3(0.0f, 2.4f, 0.0f));
        gardenObstacles.push_back({ at.x, at.z, 0.65f });
    }

    // --- a pool behind the ankh: dark and still, its lotus flowers closed -----------
    {
        const glm::vec3 at(0.0f, 0.0f, front + 12.0f);
        add(garden, "PoolRim", &m_thinTorus, at + glm::vec3(0.0f, 0.08f, 0.0f),
            { 4.95f, 3.0f, 4.95f }, kStone);
        m_poolWater = add(garden, "Water", &m_cylinder, at + glm::vec3(0.0f, 0.04f, 0.0f),
                          { 4.7f, 0.06f, 4.7f }, water);
        m_poolCentre = at;

        Material lotusAlive = kFlesh;
        lotusAlive.kd = { 0.95f, 0.55f, 0.7f };  lotusAlive.emissive = { 0.12f, 0.05f, 0.08f };
        const Material lotus = living(lotusAlive, { 0.33f, 0.30f, 0.28f });
        const Material pad = living(leafAlive, { 0.24f, 0.20f, 0.14f });
        for (int i = 0; i < 3; ++i)
        {
            const float a = glm::radians(120.0f * static_cast<float>(i) + 20.0f);
            const glm::vec3 p = at + glm::vec3(std::cos(a) * 1.4f, 0.1f, std::sin(a) * 1.4f);
            add(garden, "LotusPad", &m_cylinder, p, { 0.55f, 0.02f, 0.55f }, pad);
            SceneNode* flower = add(garden, "Lotus", &m_cone, p + glm::vec3(0.0f, 0.12f, 0.0f),
                                    { 0.3f, 0.22f, 0.3f }, lotus);
            shaped(flower, p).deadScale = { 0.12f, 0.12f, 0.12f };   // closed bud
        }
        gardenObstacles.push_back({ at.x, at.z, 2.5f });
    }

    // --- palm trees in the corners: their fronds hang dead until life returns ------
    const glm::vec2 palms[4] = { { -7.0f, front + 1.8f }, { 7.0f, front + 1.8f },
                                 { -7.0f, back - 2.0f },  { 7.0f, back - 2.0f } };
    for (int t = 0; t < 4; ++t)
    {
        SceneNode* palm = garden->createChild("Palm");
        palm->position = { palms[t].x, 0.0f, palms[t].y };
        palm->rotation = { 0.0f, random(0.0f, 360.0f), 0.0f };
        const glm::vec3 where(palms[t].x, 0.0f, palms[t].y);

        // A trunk of four segments, each leaning a little more: a gentle curve.
        glm::vec3 top(0.0f);
        for (int s = 0; s < 4; ++s)
        {
            const float lean = 4.0f + 4.0f * static_cast<float>(s);
            SceneNode* seg = add(palm, "Trunk", &m_cylinder,
                                 top + glm::vec3(0.0f, 0.6f, 0.0f),
                                 { 0.34f - 0.04f * s, 1.2f, 0.34f - 0.04f * s }, trunk);
            seg->rotation = { 0.0f, 0.0f, -lean };
            top += glm::vec3(std::sin(glm::radians(lean)) * 1.2f, std::cos(glm::radians(lean)) * 1.15f, 0.0f);
        }

        // The crown: seven fronds, each on its own pivot at the top of the
        // trunk. Rotating the pivot about Z swings a frond from hanging limp
        // (dead) up to spread out (alive) - a hinge, like the lamp's lid.
        for (int f = 0; f < 7; ++f)
        {
            const float yaw = 360.0f * static_cast<float>(f) / 7.0f;
            SceneNode* pivot = palm->createChild("FrondPivot");
            pivot->position = top;
            pivot->rotation = { 0.0f, yaw, 105.0f };
            SceneNode* frond = add(pivot, "Frond", &m_cone, { 0.0f, 1.1f, 0.0f },
                                   { 0.45f, 2.3f, 0.12f }, leaf);

            shaped(pivot, where).deadRotation = { 0.0f, yaw, 155.0f };
            Living& l = shaped(frond, where);
            l.deadScale = { 0.32f, 1.9f, 0.09f };
            l.deadPosition = { 0.0f, 0.95f, 0.0f };
        }
        for (int c = 0; c < 3; ++c)
        {
            const float a = glm::radians(120.0f * static_cast<float>(c));
            add(palm, "Coconut", &m_sphere,
                top + glm::vec3(std::cos(a) * 0.22f, -0.25f, std::sin(a) * 0.22f),
                { 0.22f, 0.22f, 0.22f }, trunk);
        }
        gardenObstacles.push_back({ palms[t].x, palms[t].y, 0.45f });
    }

    // --- the statues: travellers Medusa caught long ago ----------------------------
    // Each in the pose it was frozen in. Built like the traveller - legs that
    // swing from the hip, a torso, arms from the shoulder - so the poses are
    // just joint rotations.
    {
        Material stone = kStone;
        stone.uvScale = { 1.5f, 1.5f };

        struct Pose
        {
            float legL, legR;      // hip swing, degrees (negative: forward)
            float armL, armR;      // shoulder swing (negative: forward / up)
            float armSpread;       // out to the sides
            float lean;            // torso, forward positive
            float lower;           // body dropped toward the ground (kneeling)
            float head;            // nod
        };
        struct Placed { glm::vec2 at; float yaw; Pose pose; float size; bool faceAltar; };

        const Placed statues[7] = {
            // reaching for the altar
            { { -2.9f, front + 2.8f },  0.0f,  { -10.0f,  10.0f,  -20.0f, -85.0f, 10.0f, 10.0f, 0.0f,  10.0f }, 1.0f, true },
            // shielding his eyes, turned back toward the gate - she came from there
            { {  2.9f, front + 3.3f }, 180.0f, {  -8.0f,   8.0f,   15.0f, -150.0f, 25.0f, -8.0f, 0.0f, -12.0f }, 1.0f, false },
            // kneeling in prayer before the altar
            { { -5.4f, front + 9.6f },  0.0f,  {  -5.0f,  10.0f,  -60.0f, -60.0f, -15.0f, 12.0f, 0.65f, 18.0f }, 1.0f, true },
            // running for the back wall
            { {  5.5f, front + 9.2f },  20.0f, { -35.0f,  30.0f,   35.0f, -40.0f, 10.0f, 14.0f, 0.0f,   0.0f }, 1.0f, false },
            // fallen to one knee, looking back
            { { -2.9f, back - 1.3f },  180.0f, {  -8.0f,  12.0f,  -45.0f,  20.0f, 20.0f, -10.0f, 0.6f, -20.0f }, 1.0f, false },
            // turning away, arm up against the light
            { {  3.1f, back - 1.5f },  200.0f, {  10.0f, -15.0f, -120.0f,  10.0f, 15.0f, -5.0f, 0.0f, -15.0f }, 1.0f, false },
            // a child, reaching for the pool
            { {  2.7f, front + 10.1f }, 0.0f,  {  -5.0f,   5.0f,  -70.0f, -70.0f, 10.0f, 12.0f, 0.0f,  15.0f }, 0.72f, false },
        };

        for (const Placed& s : statues)
        {
            const glm::vec3 at(s.at.x, 0.0f, s.at.y);
            float yaw = s.yaw;
            if (s.faceAltar)
            {
                yaw = glm::degrees(std::atan2(gardenAltar.x - at.x, gardenAltar.z - at.z));
            }
            else if (s.size < 1.0f)   // the child faces the pool
            {
                const glm::vec3 pool(0.0f, 0.0f, front + 12.0f);
                yaw = glm::degrees(std::atan2(pool.x - at.x, pool.z - at.z));
            }

            SceneNode* root = garden->createChild("Statue");
            root->position = at;
            root->rotation = { 0.0f, yaw, 0.0f };
            root->scale = glm::vec3(s.size);

            add(root, "Plinth", &m_cylinder, { 0.0f, 0.12f, 0.0f }, { 1.15f, 0.24f, 1.15f }, kDarkStone);

            SceneNode* body = root->createChild("Body");
            body->position = { 0.0f, 0.24f - s.pose.lower, 0.0f };

            const Pose& p = s.pose;
            SceneNode* legL = add(body, "LegL", &m_cylinder, { -0.22f, 0.6f, 0.0f }, { 0.26f, 1.2f, 0.26f }, stone);
            legL->pivot = { 0.0f, 0.6f, 0.0f };
            legL->rotation = { p.legL, 0.0f, 0.0f };
            SceneNode* legR = add(body, "LegR", &m_cylinder, { 0.22f, 0.6f, 0.0f }, { 0.26f, 1.2f, 0.26f }, stone);
            legR->pivot = { 0.0f, 0.6f, 0.0f };
            legR->rotation = { p.legR, 0.0f, 0.0f };

            SceneNode* torso = add(body, "Torso", &m_cube, { 0.0f, 1.75f, 0.0f }, { 0.8f, 1.2f, 0.42f }, stone);
            torso->pivot = { 0.0f, -0.6f, 0.0f };
            torso->rotation = { p.lean, 0.0f, 0.0f };

            SceneNode* upper = torso->createChild("UpperBody");
            upper->scale = { 1.0f / 0.8f, 1.0f / 1.2f, 1.0f / 0.42f };

            SceneNode* head = add(upper, "Head", &m_sphere, { 0.0f, 0.9f, 0.0f }, { 0.5f, 0.56f, 0.5f }, stone);
            head->rotation = { p.head, 0.0f, 0.0f };

            SceneNode* armL = add(upper, "ArmL", &m_cylinder, { -0.55f, 0.05f, 0.0f }, { 0.2f, 1.0f, 0.2f }, stone);
            armL->pivot = { 0.0f, 0.5f, 0.0f };
            armL->rotation = { p.armL, 0.0f, p.armSpread };
            SceneNode* armR = add(upper, "ArmR", &m_cylinder, { 0.55f, 0.05f, 0.0f }, { 0.2f, 1.0f, 0.2f }, stone);
            armR->pivot = { 0.0f, 0.5f, 0.0f };
            armR->rotation = { p.armR, 0.0f, -p.armSpread };

            Statue statue;
            statue.root = root;
            statue.body = body;
            statue.parts = { legL, legR, torso, head, armL, armR };
            statue.phase = static_cast<float>(m_statues.size()) * 0.9f;
            statue.position = at;
            statue.size = s.size;
            m_statues.push_back(statue);

            gardenObstacles.push_back({ at.x, at.z, 0.6f * s.size });
        }
    }

    // --- bushes along the walls, and flowers everywhere -------------------------------
    for (int i = 0; i < 10; ++i)
    {
        const float side = (i % 2 == 0) ? -1.0f : 1.0f;
        const glm::vec3 at(side * random(7.4f, 8.2f), 0.0f, front + 3.8f + 1.1f * static_cast<float>(i));
        for (int b = 0; b < 3; ++b)
        {
            const float r = random(0.7f, 1.1f);
            SceneNode* bush = add(garden, "Bush", &m_sphere,
                                  at + glm::vec3(random(-0.4f, 0.4f), r * 0.4f, random(-0.4f, 0.4f)),
                                  { r, r * 0.85f, r }, (b == 0) ? darkLeaf : leaf);
            Living& l = shaped(bush, at);
            l.deadScale = l.aliveScale * glm::vec3(0.75f, 0.6f, 0.75f);
            l.deadPosition.y = r * 0.25f;
        }
    }

    const glm::vec3 petals[3] = { { 0.92f, 0.22f, 0.28f }, { 0.95f, 0.80f, 0.20f }, { 0.95f, 0.95f, 0.90f } };
    for (int i = 0; i < 36; ++i)
    {
        glm::vec3 at(random(-half + 1.0f, half - 1.0f), 0.0f, random(front + 1.0f, back - 1.0f));

        // Not on the path, the relics, the statues or in the pool.
        if (std::fabs(at.x) < 1.2f && at.z < front + 8.8f) { continue; }
        bool clear = true;
        for (const PropObstacle& o : gardenObstacles)
        {
            if (glm::length(glm::vec2(at.x - o.x, at.z - o.z)) < o.radius + 0.4f) { clear = false; }
        }
        if (!clear) { continue; }

        Material petalAlive = kFlesh;
        petalAlive.kd = petals[i % 3];
        petalAlive.emissive = petals[i % 3] * 0.2f;    // a bloom you can see from the camera
        const Material petal = living(petalAlive, { 0.34f, 0.31f, 0.28f });

        // Dead: a short shrivelled stem and a small closed bud.
        SceneNode* stem = add(garden, "Stem", &m_cylinder, at + glm::vec3(0.0f, 0.25f, 0.0f),
                              { 0.04f, 0.5f, 0.04f }, leaf);
        Living& ls = shaped(stem, at);
        ls.deadScale.y = 0.3f;
        ls.deadPosition.y = 0.15f;

        SceneNode* head = add(garden, "Flower", &m_sphere, at + glm::vec3(0.0f, 0.58f, 0.0f),
                              { 0.34f, 0.2f, 0.34f }, petal);
        Living& lh = shaped(head, at);
        lh.deadScale = { 0.09f, 0.11f, 0.09f };
        lh.deadPosition.y = 0.33f;
    }

    // --- the night sky: a moon and stars ---------------------------------------------
    Material moon = sky;
    moon.emissive = { 0.85f, 0.88f, 0.95f };
    m_moon = add(garden, "Moon", &m_sphere, { -16.0f, 32.0f, back + 26.0f }, { 4.0f, 4.0f, 4.0f }, moon);

    Material star = sky;
    for (int i = 0; i < 60; ++i)
    {
        const float b = random(0.6f, 1.0f);
        star.emissive = glm::vec3(b);
        const float size = random(0.10f, 0.22f);
        m_stars.push_back(add(garden, "Star", &m_sphere,
            { random(-30.0f, 30.0f), random(16.0f, 34.0f), random(front - 5.0f, back + 35.0f) },
            { size, size, size }, star));
        m_starBrightness.push_back(b);
    }

    // --- dawn: a sun behind the back wall, its glow, and clouds ------------------
    // All below the wall and unlit until dawn moves them.
    Material sun = sky;
    sun.emissive = { 1.0f, 0.5f, 0.2f };
    m_sun = add(garden, "Sun", &m_sphere, { 6.0f, -12.0f, back + 85.0f }, { 10.0f, 10.0f, 10.0f }, sun);


    Material cloud = sky;
    cloud.opacity = 0.0f;           // they arrive with the dawn
    for (int i = 0; i < 7; ++i)
    {
        const float w = random(6.0f, 11.0f);
        m_clouds.push_back(add(garden, "Cloud", &m_sphere,
            { random(-26.0f, 26.0f), random(17.0f, 25.0f), random(back + 8.0f, back + 40.0f) },
            { w, w * 0.18f, w * 0.45f }, cloud));
    }
}

void Scene::buildAscension()
{
    // --- the desert, all round the temple ---------------------------------------
    // Under every floor, so it is only ever seen from outside: from the garden
    // over the low wall, and from the sky as he rises.
    Material sand;
    sand.ka = { 0.12f, 0.09f, 0.06f };  sand.kd = { 0.78f, 0.60f, 0.40f };
    sand.ks = { 0.04f, 0.04f, 0.03f };  sand.shininess = 4.0f;
    add(m_root.get(), "Desert", &m_plane, { 0.0f, -0.05f, 60.0f }, { 2400.0f, 1.0f, 2400.0f }, sand);

    const float f = gardenAltar.z - 1.9f;      // where he will stand
    std::mt19937 rng(8080u);
    auto random = [&rng](float low, float high)
    {
        std::uniform_real_distribution<float> dist(low, high);
        return dist(rng);
    };

    // --- the sea of clouds --------------------------------------------------------
    // Mostly their own colour (set each frame from the sky), only a little lit.
    Material cloud;
    cloud.ka = { 0.05f, 0.05f, 0.06f };  cloud.kd = { 0.14f, 0.14f, 0.15f };
    cloud.ks = { 0.02f, 0.02f, 0.02f };  cloud.shininess = 4.0f;
    auto puffAt = [&](const glm::vec3& p, const glm::vec3& size, float shade)
    {
        SceneNode* puff = add(m_root.get(), "CloudSea", &m_sphere, p, size, cloud);
        puff->visible = false;
        m_cloudSea.push_back(puff);
        m_cloudShade.push_back(shade);
    };

    // Billowing towers: a wide shadowed base with smaller, sunlit puffs
    // stacked on it. Low near his path, so they never hide him or the boat.
    for (int i = 0; i < 48; ++i)
    {
        const glm::vec3 base(random(-190.0f, 190.0f), random(79.0f, 82.0f), random(f - 120.0f, f + 330.0f));
        const bool nearPath = base.x > -100.0f && base.x < 30.0f && base.z > f - 50.0f && base.z < f + 120.0f;
        const int layers = nearPath ? 2 : 2 + static_cast<int>(random(0.0f, 2.99f));
        float w = random(26.0f, 44.0f);
        float y = base.y;
        for (int k = 0; k < layers; ++k)
        {
            const float h = (k == 0) ? random(5.0f, 7.0f)
                                     : w * (nearPath ? random(0.15f, 0.2f) : random(0.3f, 0.42f));
            puffAt({ base.x + random(-0.15f, 0.15f) * w, y, base.z + random(-0.15f, 0.15f) * w },
                   { w, h, w * random(0.6f, 0.85f) },
                   0.3f + 0.7f * static_cast<float>(k) / static_cast<float>(layers - 1));
            y += h * 0.45f;
            w *= random(0.55f, 0.72f);
        }
    }
    // Low drifts filling between the towers.
    for (int i = 0; i < 40; ++i)
    {
        const float w = random(26.0f, 44.0f);
        puffAt({ random(-170.0f, 170.0f), random(78.0f, 82.0f), random(f - 120.0f, f + 300.0f) },
               { w, random(4.0f, 6.0f), w * random(0.5f, 0.8f) }, 0.55f);
    }
    m_cloudFloor = add(m_root.get(), "CloudFloor", &m_sphere, { 0.0f, 75.5f, f + 90.0f },
                       { 1200.0f, 4.0f, 1200.0f }, cloud);
    m_cloudFloor->visible = false;
    m_cloudSea.push_back(m_cloudFloor);
    m_cloudShade.push_back(0.4f);

    // ---- 2. the sky dome ---------------------------------------------------------
    // Seen from inside, so it is drawn without face culling.
    Material dome;
    dome.sky = true;
    m_skyDome = add(m_root.get(), "SkyDome", &m_sphere, { 0.0f, 0.0f, 0.0f },
                    { 1500.0f, 1500.0f, 1500.0f }, dome);
    m_skyDome->visible = false;

    // --- the sun above the clouds ----------------------------------------------------
    Material sky;
    sky.ka = { 0.0f, 0.0f, 0.0f };  sky.kd = { 0.0f, 0.0f, 0.0f };  sky.ks = { 0.0f, 0.0f, 0.0f };
    Material sun = sky;
    sun.emissive = glm::vec3(1.0f, 0.78f, 0.42f) * 3.2f;
    m_skySun = add(m_root.get(), "SkySun", &m_sphere, { 0.0f, 104.0f, f + 250.0f },
                   { 26.0f, 26.0f, 26.0f }, sun);
    m_skySun->visible = false;

    // --- Ra's sun boat -----------------------------------------------------------------
    // A long golden hull with curled papyrus ends, a cabin, the sun disc on
    // its prow, and four oars a side on pivots at the hull's edge - so rowing
    // is one rotation of each pivot, and the oar blades follow.
    Material gold = kGold;
    gold.emissive = { 0.62f, 0.44f, 0.12f };
    gold.ks = { 1.0f, 0.9f, 0.6f };  gold.shininess = 96.0f;
    Material trim = sky;
    trim.emissive = glm::vec3(1.0f, 0.78f, 0.35f) * 2.2f;
    Material lamp = sky;
    lamp.emissive = glm::vec3(1.0f, 0.85f, 0.55f) * 3.0f;
    Material darkGold = kGold;
    darkGold.kd *= 0.6f;  darkGold.emissive = { 0.25f, 0.18f, 0.05f };
    Material disc = sky;
    disc.emissive = glm::vec3(1.0f, 0.45f, 0.15f) * 2.2f;

    m_boat = m_root->createChild("SunBoat");
    m_boat->visible = false;
    add(m_boat, "Hull", &m_cube, { 0.0f, 0.0f, 0.0f }, { 2.4f, 0.8f, 9.0f }, gold);
    add(m_boat, "Keel", &m_cube, { 0.0f, -0.5f, 0.0f }, { 1.4f, 0.4f, 7.5f }, darkGold);
    add(m_boat, "Prow", &m_cone, { 0.0f, 1.4f, 5.0f }, { 0.9f, 3.2f, 0.9f }, gold)->rotation = { 35.0f, 0.0f, 0.0f };
    add(m_boat, "Stern", &m_cone, { 0.0f, 1.4f, -5.0f }, { 0.9f, 3.2f, 0.9f }, gold)->rotation = { -35.0f, 0.0f, 0.0f };
    add(m_boat, "ProwTip", &m_sphere, { 0.0f, 2.8f, 6.0f }, { 0.5f, 0.5f, 0.5f }, gold);
    add(m_boat, "SternTip", &m_sphere, { 0.0f, 2.8f, -6.0f }, { 0.5f, 0.5f, 0.5f }, gold);
    add(m_boat, "Cabin", &m_cube, { 0.0f, 1.15f, -0.8f }, { 1.8f, 1.5f, 2.4f }, darkGold);
    add(m_boat, "Canopy", &m_cube, { 0.0f, 2.0f, -0.8f }, { 2.4f, 0.15f, 3.0f }, gold);
    add(m_boat, "RaDisc", &m_sphere, { 0.0f, 3.3f, 2.6f }, { 1.8f, 1.8f, 1.8f }, disc);
    add(m_boat, "DiscRing", &m_torus, { 0.0f, 3.3f, 2.6f }, { 2.4f, 2.4f, 2.4f }, gold)->rotation = { 90.0f, 0.0f, 0.0f };

    // Bright rails along the hull's edges, and four lamps on posts.
    for (int side = -1; side <= 1; side += 2)
    {
        const float sx = static_cast<float>(side);
        add(m_boat, "Rail", &m_cube, { 1.22f * sx, 0.45f, 0.0f }, { 0.14f, 0.14f, 9.0f }, trim);
        add(m_boat, "KeelLine", &m_cube, { 0.72f * sx, -0.72f, 0.0f }, { 0.1f, 0.1f, 7.4f }, trim);
        for (int end = -1; end <= 1; end += 2)
        {
            const float z = 3.6f * static_cast<float>(end);
            add(m_boat, "LampPost", &m_cylinder, { 1.1f * sx, 0.9f, z }, { 0.08f, 1.0f, 0.08f }, gold);
            m_boatLampNodes.push_back(add(m_boat, "Lamp", &m_sphere, { 1.1f * sx, 1.5f, z },
                                          { 0.35f, 0.35f, 0.35f }, lamp));
        }
    }

    for (int side = -1; side <= 1; side += 2)
    {
        for (int k = 0; k < 4; ++k)
        {
            SceneNode* pivot = m_boat->createChild("OarPivot");
            pivot->position = { 1.25f * static_cast<float>(side), 0.3f, -2.4f + 1.6f * static_cast<float>(k) };
            SceneNode* oar = add(pivot, "Oar", &m_cylinder,
                                 { 1.5f * static_cast<float>(side), -1.0f, 0.0f }, { 0.12f, 4.0f, 0.12f }, gold);
            oar->rotation = { 0.0f, 0.0f, 55.0f * static_cast<float>(side) };
            SceneNode* blade = add(pivot, "Blade", &m_cube, { 2.9f * static_cast<float>(side), -2.0f, 0.0f },
                                   { 0.1f, 0.9f, 0.5f }, gold);
            blade->rotation = { 0.0f, 0.0f, 55.0f * static_cast<float>(side) };
            m_oarBlades.push_back(blade);
            m_oars.push_back(pivot);
        }
    }
    SceneNode* rudder = add(m_boat, "SteeringOar", &m_cylinder, { 0.9f, 0.6f, -4.6f }, { 0.14f, 4.5f, 0.14f }, gold);
    rudder->rotation = { -40.0f, 0.0f, 20.0f };

    // --- the Ba birds ------------------------------------------------------------------
    // The soul as the Egyptians drew it: a bird with a human face. A gold
    // body and tail, a pale face under a dark blue headdress, and wings on
    // pivots at the shoulders - so flapping is one roll of each pivot.
    Material face = kGold;
    face.diffuseMap = nullptr;
    face.kd = { 0.95f, 0.80f, 0.60f };  face.emissive = { 0.40f, 0.30f, 0.18f };
    Material headdress = sky;
    headdress.kd = { 0.10f, 0.16f, 0.45f };  headdress.ka = { 0.05f, 0.07f, 0.2f };
    headdress.ks = { 0.4f, 0.4f, 0.5f };  headdress.emissive = { 0.05f, 0.08f, 0.25f };
    Material feather = gold;
    Material featherTip = sky;
    featherTip.kd = { 0.15f, 0.65f, 0.70f };  featherTip.emissive = { 0.08f, 0.45f, 0.50f };

    const glm::vec3 offsets[5] = {
        { -6.0f, 6.0f,  8.0f }, {  8.0f, 4.5f, -1.0f }, { -3.0f, 10.0f,  2.0f },
        { 11.0f, 2.5f,  5.0f }, {  5.0f, 8.0f,  8.0f } };
    for (int i = 0; i < 5; ++i)
    {
        BaBird bird;
        bird.offset = offsets[i];
        bird.phase  = 1.3f * static_cast<float>(i);
        bird.root = m_root->createChild("BaBird");
        bird.root->visible = false;
        add(bird.root, "Body", &m_sphere, { 0.0f, 0.0f, 0.0f }, { 0.95f, 0.8f, 1.9f }, feather);
        add(bird.root, "Tail", &m_cube, { 0.0f, 0.05f, -1.1f }, { 0.7f, 0.1f, 0.9f }, feather)->rotation = { -12.0f, 0.0f, 0.0f };
        add(bird.root, "TailTip", &m_cube, { 0.0f, 0.15f, -1.6f }, { 0.75f, 0.08f, 0.35f }, featherTip)->rotation = { -12.0f, 0.0f, 0.0f };
        add(bird.root, "Headdress", &m_sphere, { 0.0f, 0.65f, 0.9f }, { 0.75f, 0.72f, 0.72f }, headdress);
        add(bird.root, "Face", &m_sphere, { 0.0f, 0.6f, 1.12f }, { 0.55f, 0.6f, 0.5f }, face);
        for (int side = -1; side <= 1; side += 2)
        {
            const float sx = static_cast<float>(side);
            SceneNode* pivot = bird.root->createChild("WingPivot");
            pivot->position = { 0.3f * sx, 0.2f, 0.1f };
            add(pivot, "Wing", &m_cube, { 1.1f * sx, 0.0f, 0.0f }, { 2.0f, 0.1f, 1.15f }, feather);
            add(pivot, "WingTip", &m_cube, { 2.45f * sx, 0.0f, -0.2f }, { 0.9f, 0.08f, 0.8f }, featherTip)
                ->rotation = { 0.0f, -15.0f * sx, 0.0f };
            if (side < 0) { bird.leftWing = pivot; } else { bird.rightWing = pivot; }
        }
        m_baBirds.push_back(bird);
    }
}

void Scene::applyAscension(const Ascension& a)
{
    m_ascendGlow  = a.bodyGlow();
    m_ascendFade  = a.bodyFade();
    m_ascendNight = a.skyNight();
    m_boatLevel   = a.boat();

    const float c = a.clouds();
    // The colour each cloud should look on screen, turned back into the
    // emissive that gives it through the shader's tone map.
    auto shown = [](glm::vec3 d)
    {
        d = glm::clamp(d, glm::vec3(0.0f), glm::vec3(0.94f));
        const glm::vec3 x = glm::pow(d, glm::vec3(1.6f));
        return x / (glm::vec3(1.0f) - x);
    };
    const glm::vec3 sunAt = a.skySunPosition();
    const float g = a.skyGold();
    for (std::size_t i = 0; i < m_cloudSea.size(); ++i)
    {
        SceneNode* puff = m_cloudSea[i];
        puff->visible = c > 0.01f;
        puff->material.opacity = (c < 0.99f) ? c : 1.0f;

        // Sunlit tops, shadowed bases; pink and lilac at sunset, gold near
        // the sun; blue-grey at night.
        const float lit = m_cloudShade[i];
        const glm::vec2 off(puff->position.x - sunAt.x, puff->position.z - sunAt.z);
        const float warm = Easing::clamp01(1.0f - glm::length(off) / 260.0f);
        const glm::vec3 day = glm::mix(glm::vec3(0.70f, 0.73f, 0.82f), glm::vec3(0.94f, 0.94f, 0.96f), lit);
        const glm::vec3 sunset = glm::mix(glm::vec3(0.60f, 0.47f, 0.72f),
                                          glm::mix(glm::vec3(0.97f, 0.70f, 0.72f), glm::vec3(0.99f, 0.84f, 0.56f), warm),
                                          Easing::clamp01(lit * 0.8f + warm * 0.4f));
        const glm::vec3 night = glm::mix(glm::vec3(0.08f, 0.08f, 0.17f), glm::vec3(0.17f, 0.18f, 0.32f), lit);
        puff->material.emissive = shown(glm::mix(glm::mix(day, sunset, g), night, m_ascendNight));
    }
    if (m_skyDome != nullptr)
    {
        m_skyDome->visible = g > 0.01f || m_ascendNight > 0.01f;
    }

    if (m_skySun != nullptr)
    {
        m_skySun->visible = a.skySun() > 0.01f;
        m_skySun->position = a.skySunPosition();
        m_skySun->material.emissive = glm::vec3(1.0f, 0.78f, 0.42f) * 3.2f * a.skySun();
    }

    if (m_boat != nullptr)
    {
        m_boat->visible = m_boatLevel > 0.01f;
        m_boat->position = a.boatPosition();
        m_boat->scale = glm::vec3(0.2f + 0.8f * m_boatLevel);   // it grows out of the light
        for (std::size_t i = 0; i < m_oars.size(); ++i)
        {
            m_oars[i]->rotation = { a.oarAngle(static_cast<int>(i)), 0.0f, 0.0f };
        }
    }

    // The Ba birds fly with the boat, weaving and flapping, and leave as night falls.
    const float t = a.time();
    const float birds = m_boatLevel * (1.0f - Easing::clamp01(m_ascendNight * 2.0f));
    for (BaBird& bird : m_baBirds)
    {
        bird.root->visible = birds > 0.01f;
        if (!bird.root->visible) { continue; }
        const float p = bird.phase;
        bird.root->position = a.boatPosition() + bird.offset * (0.4f + 0.6f * m_boatLevel)
                            + glm::vec3(1.2f * std::sin(t * 0.7f + p), 0.8f * std::sin(t * 1.3f + p),
                                        1.5f * std::sin(t * 0.5f + p));
        bird.root->scale = glm::vec3(birds);
        // Gliding a little, then a few strong beats.
        const float beat = std::sin(t * 7.0f + p);
        const float flap = 10.0f + 32.0f * beat;
        bird.leftWing->rotation  = { 0.0f, 0.0f, -flap };
        bird.rightWing->rotation = { 0.0f, 0.0f,  flap };
        // Banking as it weaves, nose up on the down-stroke.
        bird.root->rotation = { -6.0f * beat, 0.0f, 12.0f * std::cos(t * 0.7f + p) };
    }
}

void Scene::uploadRayTracing(const Shader& shader) const
{
    const bool on = rayTracing && m_gardenRoot != nullptr && m_gardenRoot->visible && m_poolWater != nullptr;
    shader.setInt("uRtEnabled", on ? 1 : 0);
    if (!on) { m_rtShapes = 0; return; }

    // Every visible shape in the garden goes to the shader exactly as it is
    // drawn: which unit shape it is, the inverse of its world matrix, and its
    // current colour - alive or dead.
    struct Shape { glm::mat4 inverse; glm::vec4 kd, glow; float key; };
    std::vector<Shape> shapes;

    std::function<void(const SceneNode&)> walk = [&](const SceneNode& n)
    {
        if (!n.visible) { return; }

        int type = -1;
        float tube = 0.0f;
        if      (n.mesh == &m_cube)      { type = 0; }
        else if (n.mesh == &m_sphere)    { type = 1; }
        else if (n.mesh == &m_cylinder)  { type = 2; }
        else if (n.mesh == &m_cone)      { type = 3; }
        else if (n.mesh == &m_torus)     { type = 4; tube = 0.14f; }
        else if (n.mesh == &m_thinTorus) { type = 4; tube = 0.035f; }

        if (type >= 0 && &n != m_poolWater && !n.material.sky && n.material.opacity > 0.3f
            && std::fabs(glm::determinant(glm::mat3(n.world()))) > 1e-9f)
        {
            glm::vec3 lo(1e9f), hi(-1e9f);
            for (int c = 0; c < 8; ++c)
            {
                const glm::vec4 corner((c & 1) ? 0.5f : -0.5f, (c & 2) ? 0.5f : -0.5f, (c & 4) ? 0.5f : -0.5f, 1.0f);
                const glm::vec3 w = glm::vec3(n.world() * corner);
                lo = glm::min(lo, w);
                hi = glm::max(hi, w);
            }
            const glm::vec3 size = hi - lo;
            const float biggest = std::max(size.x, std::max(size.y, size.z));
            // Not the flat things on the ground (paths, pads, the rim), nor
            // specks, nor the endless desert.
            if (hi.y > 0.35f && biggest > 0.12f && std::max(size.x, size.z) < 150.0f)
            {
                const glm::vec3 centre = 0.5f * (lo + hi);
                glm::vec3 kd = n.material.kd, glow = n.material.emissive;
                if (n.material.living)
                {
                    const float life = gardenLifeAt(centre);
                    kd   = glm::mix(n.material.deadKd, kd, life);
                    glow = glm::mix(n.material.deadEmissive, glow, life);
                }
                // A ray cannot sample the texture, so use its mean colour.
                if (n.material.diffuseMap != nullptr) { kd *= n.material.diffuseMap->average(); }
                const glm::vec2 off(centre.x - m_poolCentre.x, centre.z - m_poolCentre.z);
                float key = glm::length(off) - 0.5f * biggest;
                // The moon, the sun and the dunes: far, but always in the mirror.
                if (biggest > 3.0f && (glow.x + glow.y + glow.z > 0.5f || size.x > 20.0f)) { key = -1000.0f; }
                shapes.push_back({ glm::inverse(n.world()), glm::vec4(kd, static_cast<float>(type)),
                                   glm::vec4(glow, tube), key });
            }
        }
        for (const std::unique_ptr<SceneNode>& child : n.children()) { walk(*child); }
    };
    walk(*m_gardenRoot);
    if (traveller != nullptr) { walk(*traveller); }

    // The nearest 56 to the pool: the ones its mirror can actually show.
    std::sort(shapes.begin(), shapes.end(), [](const Shape& x, const Shape& y) { return x.key < y.key; });
    if (shapes.size() > 56) { shapes.resize(56); }

    m_rtShapes = static_cast<int>(shapes.size());
    shader.setInt("uRtCount", m_rtShapes);
    for (int i = 0; i < m_rtShapes; ++i)
    {
        const std::string k = "[" + std::to_string(i) + "]";
        shader.setMat4("uRtInverse" + k, shapes[i].inverse);
        shader.setVec4("uRtKd" + k, shapes[i].kd);
        shader.setVec4("uRtGlow" + k, shapes[i].glow);
    }
    shader.setVec3("uRtSunPos", sunPosition());

    // The light the traced surfaces see: the same garden light the rest of
    // the scene is lit by - moonlight, turning to warm sunlight at dawn.
    const float d = Easing::smoothstep01(dawn);
    shader.setVec3("uRtLightPos", glm::mix(glm::vec3(0.0f, 8.0f, 82.0f), glm::vec3(4.0f, 14.0f, 94.0f), d));
    shader.setVec3("uRtLightColor", glm::mix(glm::vec3(0.72f, 0.82f, 1.0f) * 0.8f, glm::vec3(1.0f, 0.84f, 0.60f) * 1.3f, d));
}

void Scene::placeSkyDome(const glm::vec3& eye)
{
    if (m_skyDome != nullptr) { m_skyDome->position = eye; }
}

std::vector<glm::vec3> Scene::boatLamps() const
{
    std::vector<glm::vec3> out;
    for (const SceneNode* n : m_boatLampNodes) { out.push_back(n->worldPosition()); }
    return out;
}

std::vector<glm::vec3> Scene::baBirds() const
{
    std::vector<glm::vec3> out;
    for (const BaBird& bird : m_baBirds)
    {
        if (bird.root->visible) { out.push_back(bird.root->worldPosition()); }
    }
    return out;
}

std::vector<glm::vec3> Scene::oarBlades() const
{
    std::vector<glm::vec3> out;
    for (const SceneNode* n : m_oarBlades) { out.push_back(n->worldPosition()); }
    return out;
}

glm::vec3 Scene::sunPosition() const
{
    // Out of the dunes on the horizon, beyond the low back wall.
    const float rise = Easing::smoothstep01(Easing::clamp01(dawn));
    return glm::mix(glm::vec3(6.0f, -12.0f, Tuning::kGardenBackZ + 85.0f),
                    glm::vec3(4.0f, 16.0f, Tuning::kGardenBackZ + 85.0f), rise);
}

glm::vec3 Scene::statueChest(int i) const
{
    const Statue& s = m_statues[i];
    return s.position + glm::vec3(0.0f, 2.0f * s.size, 0.0f);
}

bool Scene::soulVisible(int i) const
{
    const Statue& s = m_statues[i];
    return s.freed >= Tuning::kSoulGlowTime && soulPosition(i).y < Tuning::kSoulSkyHeight;
}

glm::vec3 Scene::soulPosition(int i) const
{
    const Statue& s = m_statues[i];
    const float t = std::max(0.0f, s.freed - Tuning::kSoulGlowTime);

    // Up in a slow, widening spiral, gathering speed as it goes.
    const float r = 0.6f * std::min(1.0f, t * 0.6f);
    const float a = t * 1.8f + s.phase;
    return statueChest(i) + glm::vec3(std::cos(a) * r,
                                      Tuning::kSoulRiseSpeed * t + 0.06f * t * t,
                                      std::sin(a) * r);
}

float Scene::soulGlow(int i) const
{
    const Statue& s = m_statues[i];
    if (s.freed < Tuning::kSoulGlowTime) { return 0.0f; }
    const float t = s.freed - Tuning::kSoulGlowTime;
    const float appear = Easing::smoothstep01(t / 0.5f);
    const float h = soulPosition(i).y;
    const float fade = 1.0f - Easing::smoothstep01((h - (Tuning::kSoulSkyHeight - 6.0f)) / 6.0f);

    // A firefly's flash, but slower and never fully dark: it is a soul.
    const float flash = 0.75f + 0.25f * std::sin(t * 4.0f + s.phase);
    return appear * fade * flash;
}

bool Scene::popFreedStatue(int& index)
{
    if (m_freedEvents.empty()) { return false; }
    index = m_freedEvents.front();
    m_freedEvents.erase(m_freedEvents.begin());
    return true;
}

glm::vec3 Scene::offeringPosition() const
{
    // Inside the ankh's loop, which sits 3.15 above the pedestal's foot.
    const glm::vec3 rest = gardenAltar + glm::vec3(0.0f, 3.15f, 0.0f);
    const float u = Easing::clamp01(offeringFlight);
    if (u >= 1.0f) { return rest; }

    // Out of his hands and up in an arc, like the heart onto the scale.
    const glm::vec3 apex = (offeringFrom + rest) * 0.5f + glm::vec3(0.0f, 1.6f, 0.0f);
    const float e = Easing::smoothstep01(u);
    return glm::mix(glm::mix(offeringFrom, apex, e), glm::mix(apex, rest, e), e);
}

float Scene::gardenLifeAt(const glm::vec3& where) const
{
    if (gardenWaveRadius <= 0.0f) { return 0.0f; }
    const float d = glm::length(glm::vec2(where.x - gardenWaveCentre.x, where.z - gardenWaveCentre.z));
    return Easing::clamp01((gardenWaveRadius - d) / 1.2f);
}

void Scene::buildCharm()
{
    // A gold band set with a glowing gem, hung from a small bail. Built at
    // full size around its own origin; the scene scales the whole charm as
    // it flies, so the parts never need touching.
    charm = m_root->createChild("Charm");
    charm->visible = false;

    Material gem;
    gem.ka = { 0.05f, 0.12f, 0.14f };
    gem.kd = { 0.20f, 0.60f, 0.70f };
    gem.ks = { 0.9f, 1.0f, 1.0f };
    gem.shininess = 96.0f;
    gem.emissive  = { 0.35f, 0.95f, 1.0f };

    SceneNode* band = add(charm, "Band", &m_torus,
                          { 0.0f, 0.0f, 0.0f }, { 0.55f, 0.55f, 0.55f }, kGold);
    band->rotation = { 90.0f, 0.0f, 0.0f };      // stands upright, like a medallion

    charmGem = add(charm, "Gem", &m_sphere,
                   { 0.0f, 0.0f, 0.0f }, { 0.24f, 0.24f, 0.24f }, gem);

    add(charm, "Bail", &m_torus,
        { 0.0f, 0.38f, 0.0f }, { 0.16f, 0.16f, 0.16f }, kGold);
}

glm::vec3 Scene::charmWorldPosition() const
{
    return (charm != nullptr) ? charm->position : glm::vec3(0.0f);
}

void Scene::buildCeilingWork()
{
    // --- what can fall ---------------------------------------------------------
    // The same list main and the tests use, so the blocks that are drawn are
    // exactly the blocks that are simulated.
    const std::vector<Collapse::Spec> layout = Collapse::standardLayout();

    Material blockMaterial = kStone;
    blockMaterial.uvScale = { 2.0f, 0.6f };

    // Anything a falling section or its staying half already occupies is left
    // out of the static masonry, or there would be two blocks in one place.
    auto occupied = [&layout](const glm::vec3& centre)
    {
        for (const Collapse::Spec& spec : layout)
        {
            if (glm::length(spec.home - centre) < 0.5f) { return true; }
            if (spec.hasCompanion && glm::length(spec.companionHome - centre) < 0.5f)
            {
                return true;
            }
        }
        return false;
    };

    // --- the chamber's cornice ---------------------------------------------------
    // A ledge of blocks round the top of the walls. It gives the chamber a
    // structure that can visibly fail - before, the walls simply stopped.
    // Only 2 deep at the front and sides and 1.2 at the back, where the
    // statue's ears come up close to the wall.
    SceneNode* cornice = m_root->createChild("Cornice");
    constexpr float kLedgeY = 7.6f;
    constexpr float kLedgeH = 0.7f;
    constexpr float kGap    = 0.05f;

    auto ledgeRow = [&](float from, float to, int pieces, bool alongX,
                        float across, float depth)
    {
        const float step = (to - from) / static_cast<float>(pieces);
        for (int k = 0; k < pieces; ++k)
        {
            const float along = from + step * (static_cast<float>(k) + 0.5f);
            const glm::vec3 centre = alongX ? glm::vec3(along, kLedgeY, across)
                                            : glm::vec3(across, kLedgeY, along);
            if (occupied(centre)) { continue; }

            const glm::vec3 size = alongX ? glm::vec3(step - kGap, kLedgeH, depth)
                                          : glm::vec3(depth, kLedgeH, step - kGap);
            add(cornice, "CorniceBlock", &m_cube, centre, size, blockMaterial);
        }
    };

    ledgeRow(-12.7f, 12.7f, 7, true,  10.2f, 2.0f);   // front, over the doorway
    ledgeRow(-10.7f,  9.2f, 5, false, -11.7f, 2.0f);  // left
    ledgeRow(-10.7f,  9.2f, 5, false,  11.7f, 2.0f);  // right
    ledgeRow(-10.7f, 10.7f, 6, true, -10.1f, 1.2f);   // back

    // --- the corridor's ceiling beams --------------------------------------------
    // Cross-beams under the ceiling, midway between the pillars. The ones that
    // break are built below in two halves instead.
    SceneNode* beams = m_root->createChild("CeilingBeams");
    for (int k = 0; k < 8; ++k)
    {
        const float z = 16.5f + 7.0f * static_cast<float>(k);
        bool breaks = false;
        for (const Collapse::Spec& spec : layout)
        {
            if (spec.hingeAlongZ && std::fabs(spec.home.z - z) < 0.5f) { breaks = true; }
        }
        if (breaks) { continue; }

        add(beams, "CeilingBeam", &m_cube, { 0.0f, 6.7f, z },
            { Tuning::kCorridorHalfWidth * 2.0f, 0.6f, 1.0f }, blockMaterial);
    }

    // --- the sections that fall ----------------------------------------------------
    for (std::size_t i = 0; i < layout.size(); ++i)
    {
        const Collapse::Spec& spec = layout[i];
        CollapsePiece piece;

        // A mesh-less parent, posed by the collapse. The block hangs off it
        // as a child so the cracks are not stretched by the block's scale.
        piece.node = m_root->createChild("CeilingSection");
        piece.node->position = spec.home;
        add(piece.node, "Block", &m_cube, { 0.0f, 0.0f, 0.0f }, spec.size, blockMaterial);
        addCracks(piece.node, spec.size, static_cast<int>(i) * 2, piece.cracks);

        if (spec.hasCompanion)
        {
            piece.companion = m_root->createChild("CeilingSectionStays");
            piece.companion->position = spec.companionHome;
            add(piece.companion, "Block", &m_cube, { 0.0f, 0.0f, 0.0f },
                spec.companionSize, blockMaterial);
            addCracks(piece.companion, spec.companionSize,
                      static_cast<int>(i) * 2 + 1, piece.companionCracks);
        }

        m_collapsePieces.push_back(piece);
    }
}

void Scene::addCracks(SceneNode* parent, const glm::vec3& size, int seed,
                      std::vector<Crack>& out)
{
    // Thin dark slivers laid on the underside and on the -Z face, the two
    // faces the chase camera sees as he runs at them. They start at zero
    // length and grow, one after another, as the section cracks.
    Material crackMaterial;
    crackMaterial.ka = { 0.01f, 0.01f, 0.01f };
    crackMaterial.kd = { 0.03f, 0.025f, 0.02f };
    crackMaterial.ks = { 0.0f, 0.0f, 0.0f };
    crackMaterial.shininess = 4.0f;

    std::mt19937 rng(9001u + static_cast<unsigned>(seed) * 977u);
    auto random = [&rng](float low, float high)
    {
        std::uniform_real_distribution<float> dist(low, high);
        return dist(rng);
    };

    const glm::vec3 h = size * 0.5f;
    const bool alongX = size.x >= size.z;
    const float lengthHalf = alongX ? h.x : h.z;
    const float widthHalf  = alongX ? h.z : h.x;

    struct Segment { glm::vec3 a, b; bool onFace; };
    std::vector<Segment> segments;

    // Underside: a zigzag down the long axis, with two branches off it.
    const float under = -h.y - 0.012f;
    auto onUnderside = [&](float along, float lateral)
    {
        return alongX ? glm::vec3(along, under, lateral) : glm::vec3(lateral, under, along);
    };

    glm::vec3 points[4];
    for (int k = 0; k < 4; ++k)
    {
        const float along = -0.85f * lengthHalf + 1.7f * lengthHalf * static_cast<float>(k) / 3.0f;
        points[k] = onUnderside(along, random(-0.6f, 0.6f) * widthHalf);
    }
    for (int k = 0; k < 3; ++k) { segments.push_back({ points[k], points[k + 1], false }); }

    for (int k = 1; k <= 2; ++k)
    {
        const float lateral = (k == 1 ? 1.0f : -1.0f) * random(0.5f, 0.85f) * widthHalf;
        const float along = random(-0.35f, 0.35f) * lengthHalf;
        const glm::vec3 p = points[k];
        const glm::vec3 offset = alongX ? glm::vec3(along, 0.0f, lateral)
                                        : glm::vec3(lateral, 0.0f, along);
        segments.push_back({ p, p + offset * 0.6f, false });
    }

    // The -Z face: two cracks running down from the top edge.
    const float face = -h.z - 0.012f;
    for (int k = 0; k < 2; ++k)
    {
        const float x0 = random(-0.7f, 0.7f) * h.x;
        const glm::vec3 top(x0, h.y * 0.95f, face);
        const glm::vec3 mid(x0 + random(-0.3f, 0.3f), random(-0.2f, 0.2f) * h.y, face);
        const glm::vec3 bottom(mid.x + random(-0.3f, 0.3f), -h.y * 0.95f, face);
        segments.push_back({ top, mid, true });
        segments.push_back({ mid, bottom, true });
    }

    const float n = static_cast<float>(segments.size());
    for (std::size_t k = 0; k < segments.size(); ++k)
    {
        const Segment& seg = segments[k];
        const glm::vec3 d = seg.b - seg.a;
        const float length = glm::length(d);
        if (length < 1e-3f) { continue; }

        Crack crack;
        crack.start = seg.a;
        crack.direction = d / length;
        crack.length = length;
        crack.threshold = 0.6f * static_cast<float>(k) / n;

        crack.node = add(parent, "Crack", &m_cube, seg.a, { 0.001f, 0.001f, 0.001f },
                         crackMaterial);
        if (seg.onFace)
        {
            crack.node->rotation = { 0.0f, 0.0f, glm::degrees(std::atan2(d.y, d.x)) };
            crack.node->scale    = { 0.001f, 0.10f, 0.025f };
        }
        else
        {
            crack.node->rotation = { 0.0f, glm::degrees(std::atan2(-d.z, d.x)), 0.0f };
            crack.node->scale    = { 0.001f, 0.025f, 0.10f };
        }
        crack.node->visible = false;

        out.push_back(crack);
    }
}

void Scene::growCracks(std::vector<Crack>& cracks, float level)
{
    for (Crack& crack : cracks)
    {
        const float g = Easing::clamp01((level - crack.threshold) / 0.3f);
        crack.node->visible = g > 0.02f;

        // Grows from its start point, so it reads as a crack running
        // across the stone rather than a line fading in.
        const float length = std::max(0.001f, crack.length * g);
        crack.node->scale.x  = length;
        crack.node->position = crack.start + crack.direction * (length * 0.5f);
    }
}

void Scene::applyCollapse(const Collapse& collapse, float time)
{
    const int n = std::min(collapse.count(), static_cast<int>(m_collapsePieces.size()));
    for (int i = 0; i < n; ++i)
    {
        CollapsePiece& piece = m_collapsePieces[i];

        piece.node->position = collapse.position(i);
        piece.node->rotation = collapse.rotation(i);
        growCracks(piece.cracks, collapse.crack(i));

        if (piece.companion != nullptr)
        {
            piece.companion->position = collapse.companionPosition(i);
            piece.companion->rotation = collapse.companionRotation(i);
            growCracks(piece.companionCracks, collapse.crack(i));
        }
    }

    for (int t = 0; t < static_cast<int>(torchPower.size()); ++t)
    {
        torchPower[t] = collapse.torchLevel(t, time);
    }
}

glm::vec3 Scene::torchFlamePosition(int torch) const
{
    SceneNode* holder = nullptr;
    if (torch == 0)      { holder = torchLeft; }
    else if (torch == 1) { holder = torchRight; }
    else if (torch - Collapse::kChamberTorches < static_cast<int>(corridorTorches.size())
             && torch >= Collapse::kChamberTorches)
    {
        holder = corridorTorches[torch - Collapse::kChamberTorches];
    }

    if (holder == nullptr) { return glm::vec3(0.0f); }
    if (SceneNode* flame = holder->find("Flame")) { return flame->worldPosition(); }
    return holder->worldPosition();
}

void Scene::fadeCoverBetween(const glm::vec3& eye, const glm::vec3& target,
                             float deltaTime)
{
    const float follow = std::min(1.0f, deltaTime * 10.0f);

    for (std::size_t i = 0; i < m_pillarParts.size() && i < coverPillars.size(); ++i)
    {
        const CoverPillar& c = coverPillars[i];

        // The segment eye -> target against the pillar's footprint, with a
        // margin: the pillar should ghost a moment BEFORE it covers him, not
        // after, or the traveller pops in and out at its edge.
        const float reach = c.radius + 0.45f;

        const float dx = target.x - eye.x;
        const float dz = target.z - eye.z;
        const float fx = eye.x - c.x;
        const float fz = eye.z - c.z;

        bool occludes = false;
        const float A = dx * dx + dz * dz;
        if (A > 1e-6f && std::min(eye.y, target.y) < c.height)
        {
            const float B = 2.0f * (fx * dx + fz * dz);
            const float C = fx * fx + fz * fz - reach * reach;
            const float disc = B * B - 4.0f * A * C;
            if (disc >= 0.0f)
            {
                const float root = std::sqrt(disc);
                const float t1 = (-B - root) / (2.0f * A);
                const float t2 = (-B + root) / (2.0f * A);
                occludes = (t2 >= 0.0f && t1 <= 1.0f);
            }
        }

        const float want = occludes ? 0.25f : 1.0f;
        m_pillarFade[i] += (want - m_pillarFade[i]) * follow;

        // Snap back to fully opaque once it is close, so the pillar returns
        // to the opaque pass (and its shadow) instead of lingering at 0.999.
        const float shown = (m_pillarFade[i] > 0.985f) ? 1.0f : m_pillarFade[i];
        for (SceneNode* part : m_pillarParts[i])
        {
            part->material.opacity = shown;
        }
    }
}

void Scene::draw(const Shader& shader, const glm::vec3& cameraPosition) const
{
    if (m_root == nullptr)
    {
        return;
    }

    // --- petrification uniforms, shared by every draw this frame ------------
    // The same front that turns him to stone turns him to light when he
    // ascends - gold instead of grey, glowing instead of dull.
    const bool ascending = m_ascendGlow > 0.0f;
    shader.setFloat("uPetrify", ascending ? m_ascendGlow : m_petrify);
    shader.setVec3 ("uStoneEmissive", ascending ? glm::vec3(0.70f, 0.42f, 0.08f) : glm::vec3(0.0f));
    shader.setVec3 ("uPetrifyEdge",   ascending ? glm::vec3(1.0f, 0.85f, 0.40f)
                                                : glm::vec3(0.10f, 0.32f, 0.12f));
    shader.setFloat("uPetrifyBaseY",
                    traveller != nullptr ? traveller->worldPosition().y : 0.0f);
    shader.setFloat("uPetrifyHeight", kTravellerHeight);

    shader.setVec3 ("uStoneKa", ascending ? glm::vec3(0.30f, 0.18f, 0.04f) : Materials::petrified.ka);
    shader.setVec3 ("uStoneKd", ascending ? glm::vec3(0.90f, 0.60f, 0.15f) : Materials::petrified.kd);
    shader.setVec3 ("uStoneKs", ascending ? glm::vec3(1.00f, 0.85f, 0.45f) : Materials::petrified.ks);
    shader.setFloat("uStoneShininess", ascending ? 64.0f : Materials::petrified.shininess);

    // The garden's wave of life, for every living material.
    shader.setVec3 ("uLifeCentre", gardenWaveCentre);
    shader.setFloat("uLifeRadius", gardenWaveRadius);

    uploadRayTracing(shader);

    // --- pass 1: opaque, depth writes on ------------------------------------
    m_root->draw(shader);

    // --- pass 2: transparent, sorted back-to-front --------------------------
    std::vector<const SceneNode*> transparent;
    m_root->collectTransparent(transparent);

    if (transparent.empty())
    {
        return;
    }

    // Farthest first. Alpha blending is order-dependent: a near surface drawn
    // before a far one blends against the background instead of against what
    // is actually behind it.
    std::sort(transparent.begin(), transparent.end(),
              [&cameraPosition](const SceneNode* a, const SceneNode* b)
              {
                  // Squared distance is enough for ordering and avoids a sqrt.
                  const glm::vec3 da = a->worldPosition() - cameraPosition;
                  const glm::vec3 db = b->worldPosition() - cameraPosition;
                  return glm::dot(da, da) > glm::dot(db, db);
              });

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // Depth TEST stays on so the rings are correctly hidden behind the lamp
    // and walls. Depth WRITES go off, so overlapping rings do not occlude
    // each other and blend properly instead.
    glDepthMask(GL_FALSE);

    // The rings are thin shells; culling their back faces would drop half of
    // each one and make them look like broken arcs. Remember whether culling
    // was on rather than assuming - the B key can have turned it off.
    GLboolean wasCulling = GL_FALSE;
    glGetBooleanv(GL_CULL_FACE, &wasCulling);
    glDisable(GL_CULL_FACE);

    for (const SceneNode* node : transparent)
    {
        node->drawSelf(shader);
    }

    if (wasCulling == GL_TRUE)
    {
        glEnable(GL_CULL_FACE);
    }

    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void Scene::drawDepth(const Shader& depthShader) const
{
    if (m_root != nullptr)
    {
        m_root->drawDepth(depthShader);
    }
}

glm::vec3 Scene::shadowLightPosition() const
{
    // Must match lights[kShadowLightIndex] exactly, or the shadows will be
    // cast from somewhere the light visibly is not.
    if (torchLeft != nullptr)
    {
        if (const SceneNode* flame = const_cast<SceneNode*>(torchLeft)->find("Flame"))
        {
            return flame->worldPosition();
        }
    }

    return { -7.0f, 4.75f, -10.25f };
}

glm::vec3 Scene::treasureWorldPosition() const
{
    if (treasureJewel != nullptr)
    {
        return treasureJewel->worldPosition();
    }
    return kTreasureSpot + glm::vec3(0.0f, kTreasureJewelY, 0.0f);
}

glm::vec3 Scene::djinnEmitterPosition() const
{
    if (energyColumn != nullptr)
    {
        // The column node sits at the lamp mouth; drop to its base so the
        // smoke appears to pour out of the lamp rather than mid-air.
        return energyColumn->worldPosition() - glm::vec3(0.0f, 1.2f, 0.0f);
    }

    return { -6.0f, 2.2f, 1.5f };
}

void Scene::drawLightMarkers(const Shader& shader) const
{
    Material marker;
    marker.ka = { 0.0f, 0.0f, 0.0f };
    marker.kd = { 0.0f, 0.0f, 0.0f };
    marker.ks = { 0.0f, 0.0f, 0.0f };

    // These bypass drawSelf(), so the flag has to be cleared by hand - the
    // last node drawn may well have been part of the traveller.
    shader.setInt("uPetrifyEnabled", 0);

    for (const Light& light : lights)
    {
        // A directional light has no position to mark.
        if (light.type == LightType::Directional) { continue; }

        marker.emissive = light.color;
        marker.upload(shader);

        glm::mat4 model(1.0f);
        model = glm::translate(model, light.position);
        model = glm::scale(model, glm::vec3(0.22f));

        shader.setMat4("uModel", model);
        shader.setMat3("uNormalMatrix", glm::mat3(1.0f));

        m_sphere.draw();
    }
}
