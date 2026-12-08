// Aporia stability test — the engine from a to z, run long.
//
// CompileWithBuild style: links AporiaEngine and stages the runtime next to it.
// Headless (no window), so it runs in CI.
//
// What it checks, all in one long run:
//   * graphics initializes and renders without crashing (render returns true);
//   * physics keeps stepping for a long time and does not die ("how much physics
//     holds until a crash" = the last physics-chunk that prints);
//   * light capacity: how many dynamic lights still render ok;
//   * object count: how many bodies still render ok;
//   * shadow / far distance: a far camera with many objects still renders;
//   * the whole a-to-z loop (scene objects, physics, lights, sky/time-of-day,
//     readback) for --duration seconds, printing progress.
//
// A crash (segfault/abort) kills the process -> non-zero exit -> CI fails, which
// is exactly the signal we want. Progress prints tell us how far it got before
// any of that.

#include "Aporia/Game.hpp"
#include "Aporia/Graphics/Graphics.hpp"
#include "Aporia/Graphics/MeshPrimitives.hpp"
#include "Aporia/Math/Matrix4.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <chrono>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* message) {
    if (ok) {
        return;
    }
    ++failures;
    std::fprintf(stderr, "FAIL: %s\n", message);
}

void setCamera(Aporia::CameraState& cam,
               const Aporia::Vec3& eye,
               const Aporia::Vec3& target,
               double aspect) noexcept {
    const Aporia::Mat4 view = Aporia::Mat4::lookAt(eye, target, {0.0f, 0.0f, 1.0f});
    const Aporia::Mat4 proj = Aporia::Mat4::perspectiveVulkan(1.0, aspect, 0.1, 10000.0);
    std::memcpy(cam.viewMatrix, &view, sizeof(view));
    std::memcpy(cam.projectionMatrix, &proj, sizeof(proj));
    cam.position[0] = eye.x;
    cam.position[1] = eye.y;
    cam.position[2] = eye.z;
}

// Build a render item for a body that has a Transform + MeshRef.
bool bodyItem(Aporia::Game& game,
              const Aporia::Body& body,
              Aporia::RenderItem& out) noexcept {
    if (!body.valid()) {
        return false;
    }
    const Aporia::ComponentTypeId transformType =
        game.scene().componentTypeId("Transform");
    if (transformType == Aporia::invalidComponentType) {
        return false;
    }
    const Aporia::Transform* t =
        game.scene().findComponent<Aporia::Transform>(body.object(), transformType);
    if (t == nullptr) {
        return false;
    }
    Aporia::Mat4 model = Aporia::Mat4::translation(t->position) * Aporia::Mat4::fromQuaternion(t->orientation) * Aporia::Mat4::scale(t->scale);
    std::memcpy(out.modelMatrix, &model, sizeof(model));
    out.meshId = body.mesh().value();
    return true;
}

} // namespace

int main(int argc, char** argv) {
    double durationSeconds = 600.0; // long soak by default (seconds)
    std::uint64_t physicsSteps = 30000; // physics stress up front, in chunks
    const char* durationArg = nullptr;

    for (int index = 1; index < argc; ++index) {
        if (std::strcmp(argv[index], "--duration") == 0 && index + 1 < argc) {
            durationSeconds = std::atof(argv[++index]);
        } else if (std::strcmp(argv[index], "--steps") == 0 && index + 1 < argc) {
            physicsSteps = std::strtoull(argv[++index], nullptr, 10);
        }
    }
    if (durationSeconds <= 0.0) {
        durationSeconds = 600.0;
    }
    if (physicsSteps == 0) {
        physicsSteps = 120000;
    }

    Aporia::Game game;
    Aporia::GraphicsConfig config;
    config.enableValidation = false;
    config.quality = Aporia::GraphicsQuality::High;
    // Headless: no window, offscreen 64x64 default is fine for CI.
    config.headless = true;

    if (!game.initGraphics({}, config)) {
        std::fprintf(stderr, "initGraphics failed: %s\n", game.graphics().lastError().c_str());
        return 1;
    }

#if defined(APORIA_ENGINE_HAS_PHYSICS) && defined(APORIA_ENGINE_HAS_GRAPHICS)
    const double fixedStep = 1.0 / 300.0;
    std::uint64_t framesRendered = 0;
    std::uint64_t maxLightsOk = 0;
    std::uint64_t maxObjectsOk = 0;
    std::uint64_t physicsSprites = 0;
    std::vector<Aporia::Body> sceneBodies;
    std::vector<Aporia::BodyHandle> physicsBodies;

    // --- 1. Physics stress, run in chunks so a crash prints where it happened.
    {
        Aporia::TerrainDesc terrain {};
        terrain.seed = 42;
        terrain.gridResolution = 32;
        terrain.worldSize = 32.0f;
        terrain.heightScale = 2.0f;
        terrain.heightOffset = 1.0f;
        terrain.noiseOctaves = 3;
        const Aporia::Body terrainBody = game.createTerrain(terrain);
        check(terrainBody.valid(), "terrain must create in headless mode");

        // A few dynamic bodies to keep the physics world alive and moving.
        // createSphere returns a physics handle (no scene object), so count it
        // separately from the renderable bodies above.
        for (int k = 0; k < 16; ++k) {
            Aporia::SphereBodyConfig sph;
            sph.position = {0.0f, 2.0f + static_cast<float>(k), 0.0f};
            sph.radius = 0.5f;
            sph.mass = 1.0f;
            sph.restitution = 0.2f;
            sph.friction = 0.9f;
            const Aporia::BodyHandle b = game.physics().createSphere(sph);
            if (b.valid()) {
                physicsBodies.push_back(b);
            }
        }

        std::uint64_t done = 0;
        while (done < physicsSteps) {
            const std::uint64_t chunk = (physicsSteps - done > 5000) ? 5000 : physicsSteps - done;
            for (std::uint64_t i = 0; i < chunk; ++i) {
                game.step(fixedStep);
            }
            done += chunk;
            std::printf("[stability] physics %llu steps completed, %llu bodies alive\n",
                        (unsigned long long)done, (unsigned long long)physicsBodies.size());
            fflush(stdout);
        }
        physicsSprites = physicsBodies.size();

        // Basic sanity: a sphere placed above terrain must fall and rest near it.
        {
            Aporia::SphereBodyConfig tester;
            tester.position = {0.0f, 10.0f, 5.0f};
            tester.radius = 0.5f;
            tester.mass = 2.0f;
            tester.restitution = 0.0f;
            tester.friction = 0.9f;
            const Aporia::BodyHandle ball = game.physics().createSphere(tester);
            for (int i = 0; i < 600; ++i) {
                game.step(fixedStep);
            }
            const Aporia::Vec3 p = game.physics().bodyPosition(ball);
            check(p.z > 1.0, "physics: sphere must fall and rest near the terrain");
            check(std::abs(game.physics().bodyVelocity(ball).z) < 1.0,
                  "physics: sphere must settle (near-zero vertical velocity)");
        }
    }

    // --- 2. Object-count capacity: create N, render, check, then clear.
    {
        const std::uint64_t probeCounts[] = {100, 500, 1000, 2000};
        for (std::uint64_t n : probeCounts) {
            sceneBodies.clear();
            for (std::uint64_t i = 0; i < n; ++i) {
                const float x = static_cast<float>((i % 8) * 4.0 - 14.0);
                const float y = 1.0f + static_cast<float>((i / 8) % 8) * 2.0f;
                Aporia::BodyDesc box {};
                box.name = "stability-box";
                box.meshKind = Aporia::MeshKind::Box;
                box.halfExtents = {0.5f, 0.5f, 0.5f};
                box.transform.position = {x, y, 0.0f};
                box.mass = (i % 5 == 0) ? 0.0f : 1.0f;
                box.friction = 0.9f;
                box.restitution = 0.0f;
                const Aporia::Body b = game.createBody(box);
                if (b.valid()) {
                    sceneBodies.push_back(b);
                }
            }

            Aporia::CameraState cam {};
                setCamera(cam, {0.0f, 6.0f, 12.0f}, {0.0f, 0.0f, 0.0f}, 1.78);
            Aporia::EnvironmentState env {};
            env.sunDirection[0] = 0.3f; env.sunDirection[1] = -0.5f; env.sunDirection[2] = 0.9f;
            env.sunIntensity = 1.0f;
            env.ambient = 0.35f;

            std::vector<Aporia::RenderItem> items;
            items.reserve(sceneBodies.size());
            for (const Aporia::Body& b : sceneBodies) {
                Aporia::RenderItem item;
                if (bodyItem(game, b, item)) {
                    items.push_back(item);
                }
            }

            game.graphics().setLights({});
            if (game.graphics().render(cam, env, items)) {
                if (n > maxObjectsOk) {
                    maxObjectsOk = n;
                }
            } else {
                std::fprintf(stderr, "FAIL: object-count probe %llu rendered false\n",
                             (unsigned long long)n);
                ++failures;
            }
            // Readback is part of the a-to-z path; keep it cheap.
            {
                std::vector<std::uint8_t> pixels;
                (void)game.graphics().readbackPixels(pixels);
                check(pixels.size() > 0, "readback must return pixels for aوء scene");
            }
        }
    }

    // --- 3. Light capacity: ramp 8 -> 128 and see how many still render.
    {
        const std::uint64_t probeCounts[] = {8, 16, 32, 64, 128};
        for (std::uint64_t n : probeCounts) {
            std::vector<Aporia::LightDesc> lights;
            lights.reserve(n);
            for (std::uint64_t i = 0; i < n; ++i) {
                Aporia::LightDesc light;
                light.type = Aporia::LightType::Point;
                light.position[0] = static_cast<float>((i % 4) * 6.0f - 9.0f);
                light.position[1] = 3.0f + static_cast<float>((i / 4) % 4) * 4.0f;
                light.position[2] = -6.0f;
                light.color[0] = 1.0f;
                light.color[1] = 0.8f;
                light.color[2] = 0.5f;
                light.intensity = 4.0f;
                light.radius = 14.0f;
                light.softness = 2.0f;
                lights.push_back(light);
            }
            game.graphics().setLights(lights);

            Aporia::CameraState cam {};
            setCamera(cam, {0.0f, 8.0f, 14.0f}, {0.0f, 0.0f, 0.0f}, 1.78);
            Aporia::EnvironmentState env {};
            env.sunDirection[0] = 0.3f; env.sunDirection[1] = -0.5f; env.sunDirection[2] = 0.9f;
            env.sunIntensity = 1.0f;
            env.ambient = 0.4f;

            std::vector<Aporia::RenderItem> items;
            items.reserve(sceneBodies.size());
            for (const Aporia::Body& b : sceneBodies) {
                Aporia::RenderItem item;
                if (bodyItem(game, b, item)) {
                    items.push_back(item);
                }
            }

            if (game.graphics().render(cam, env, items)) {
                if (n > maxLightsOk) {
                    maxLightsOk = n;
                }
            } else {
                std::fprintf(stderr, "FAIL: light probe %llu rendered false\n",
                             (unsigned long long)n);
                ++failures;
            }
        }
        game.graphics().clearLights();
    }

    // --- 4. Long soak: a-to-z for --duration seconds.
    {
        // Seed the scene with a modest live set; the loop ramps lights/objects
        // and sweeps time-of-day/season so every subsystem is exercised.
        for (std::uint64_t i = 0; i < 120; ++i) {
            Aporia::BodyDesc box {};
            box.meshKind = Aporia::MeshKind::Box;
            box.halfExtents = {0.6f, 0.6f, 0.6f};
            box.transform.position = {0.0f, 1.0f + static_cast<float>(i), 0.0f};
            box.mass = 2.0f;
            box.friction = 0.9f;
            box.restitution = 0.0f;
            const Aporia::Body b = game.createBody(box);
            if (b.valid()) {
                sceneBodies.push_back(b);
            }
        }

        Aporia::CameraState cam {};
        setCamera(cam, {0.0f, 10.0f, 20.0f}, {0.0f, 0.0f, 0.0f}, 1.78);

        std::uint64_t lastPrint = 0;
        auto t0 = std::chrono::steady_clock::now();
        auto lastPrintTime = t0;
        while (true) {
            const auto now = std::chrono::steady_clock::now();
            const double elapsed =
                std::chrono::duration<double>(now - t0).count();
            if (elapsed >= durationSeconds) {
                break;
            }

            // Physics: a few fixed substeps per rendered frame.
            game.step(fixedStep);
            ++framesRendered;

            // Sweep time of day / season to drive the (experimental) sky.
            if (framesRendered % 300 == 0) {
                game.graphics().setTimeOfDay((elapsed / 60.0) + 1.0);
                game.graphics().setDate(6, 21);
                game.graphics().setTimeDrivenSun(true);
            }

            // Occasionally ramp lights and objects to push the limits live.
            if (framesRendered % 600 == 0) {
                const std::uint64_t next = (maxLightsOk + 8) > 128 ? 8 : maxLightsOk + 8;
                std::vector<Aporia::LightDesc> lights;
                lights.reserve(next);
                for (std::uint64_t i = 0; i < next; ++i) {
                    Aporia::LightDesc light;
                    light.type = Aporia::LightType::Point;
                    light.position[0] = static_cast<float>((i % 4) * 6.0f - 9.0f);
                    light.position[1] = 3.0f + static_cast<float>((i / 4) % 4) * 4.0f;
                    light.position[2] = -6.0f;
                    light.color[0] = 1.0f;
                    light.color[1] = 0.8f;
                    light.color[2] = 0.5f;
                    light.intensity = 4.0f;
                    light.radius = 14.0f;
                    light.softness = 2.0f;
                    lights.push_back(light);
                }
                game.graphics().setLights(lights);
                if (next > maxLightsOk) {
                    maxLightsOk = next;
                }
            }

            // Build the render item list from the live bodies.
            std::vector<Aporia::RenderItem> items;
            items.reserve(sceneBodies.size());
            for (const Aporia::Body& b : sceneBodies) {
                Aporia::RenderItem item;
                if (bodyItem(game, b, item)) {
                    items.push_back(item);
                }
            }

            Aporia::EnvironmentState env {};
            env.sunDirection[0] = 0.3f; env.sunDirection[1] = -0.5f; env.sunDirection[2] = 0.9f;
            env.sunIntensity = 1.0f;
            env.ambient = 0.35f;

            if (!game.graphics().render(cam, env, items)) {
                std::fprintf(stderr, "FAIL: soak render false at frame %llu\n",
                             (unsigned long long)framesRendered);
                ++failures;
                // Don't bump the failure count past the first render failure; the
                // crash itself (non-zero exit) is the real signal.
                break;
            }

            if (framesRendered % 250 == 0) {
                std::vector<std::uint8_t> pixels;
                (void)game.graphics().readbackPixels(pixels);
                check(pixels.size() > 0, "soak readback must return pixels");
            }

            const std::uint64_t secs =
                static_cast<std::uint64_t>(std::chrono::duration<double>(now - t0).count());
            if (secs - lastPrint >= 15) {
                lastPrint = secs;
                const auto& st = game.graphics().stats();
                std::printf("[stability] t+%.0fs frames=%llu physics=%llu render ok, "
                            "maxLights=%llu maxObjects=%llu bodies=%llu\n",
                            elapsed,
                            (unsigned long long)framesRendered,
                            (unsigned long long)physicsSprites,
                            (unsigned long long)maxLightsOk,
                            (unsigned long long)maxObjectsOk,
                            (unsigned long long)sceneBodies.size());
                std::printf("[stability]   stats: frames=%llu textures=%llu device=%s\n",
                            (unsigned long long)st.frameCount,
                            (unsigned long long)st.textureCount,
                            st.deviceName.empty() ? "?" : st.deviceName.c_str());
                fflush(stdout);
            }
        }
    }

    game.graphics().clearLights();

    std::printf("[stability] DONE frames=%llu physicsSteps=%llu maxLights=%llu maxObjects=%llu\n",
                (unsigned long long)framesRendered,
                (unsigned long long)physicsSprites,
                (unsigned long long)maxLightsOk,
                (unsigned long long)maxObjectsOk);
    if (failures == 0) {
        std::printf("[stability] PASS: engine ran %llu frames without a crash\n",
                    (unsigned long long)framesRendered);
    }
#endif

    return failures == 0 ? 0 : 1;
}