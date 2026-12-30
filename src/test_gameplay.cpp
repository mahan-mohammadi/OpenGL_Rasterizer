#include "game/CollisionWorld.hpp"
#include "game/PlayerController.hpp"
#include "game/Terrain.hpp"
#include "renderer/Camera.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

namespace
{
    void require(bool cond, const std::string& msg)
    {
        if (!cond)
            throw std::runtime_error("GAMEPLAY TEST FAILED: " + msg);
    }

    bool nearlyEqual(float a, float b, float eps = 1e-2f)
    {
        return std::abs(a - b) <= eps;
    }

    void stepFixed(
        PlayerController& player,
        float totalSeconds,
        float frameDt,
        float yawDeg,
        const PlayerInput& input,
        const CollisionWorld* world
    )
    {
        constexpr float kFixedDt = 1.0f / 120.0f;
        constexpr float kMaxFrameDt = 0.1f;
        constexpr int kMaxSubsteps = 8;
        float acc = 0.0f;
        float elapsed = 0.0f;
        bool jumpPending = input.jumpPressed;

        while (elapsed < totalSeconds)
        {
            const float dt = std::clamp(std::min(frameDt, totalSeconds - elapsed), 0.0f, kMaxFrameDt);
            acc = std::min(acc + dt, kFixedDt * static_cast<float>(kMaxSubsteps));
            int steps = 0;
            while (acc >= kFixedDt && steps < kMaxSubsteps)
            {
                PlayerInput stepInput = input;
                stepInput.jumpPressed = jumpPending;
                jumpPending = false;
                player.fixedUpdate(kFixedDt, yawDeg, stepInput, world);
                acc -= kFixedDt;
                ++steps;
            }
            elapsed += dt;
        }
    }
}

int main()
{
    try
    {
        Terrain terrain;
        CollisionWorld world;
        world.setTerrain(&terrain, 3.0f);

        // 1. Terrain integrity: finite heights, unit upward normals, northern ridge elevated
        {
            const float centerH = terrain.heightAt(0.0f, 0.0f);
            const float ridgeH = terrain.heightAt(0.0f, -34.0f);
            require(std::isfinite(centerH) && std::isfinite(ridgeH), "Terrain heights must be finite");
            require(ridgeH > centerH + 3.0f, "Northern ridge must be meaningfully elevated above clearing");
            const glm::vec3 n = terrain.normalAt(0.0f, 0.0f);
            require(nearlyEqual(glm::length(n), 1.0f, 1e-3f) && n.y > 0.8f, "Clearing normal must be unit upward");
            std::cout << "[PASS] 1. Terrain height & normal integrity (center=" << centerH
                      << "m, north ridge=" << ridgeH << "m)\n";
        }

        // 2. Gravity & ground detection (drop from 5m above terrain)
        {
            PlayerController player;
            const float groundY = terrain.heightAt(0.0f, 9.5f);
            player.respawn({0.0f, groundY + 5.0f, 9.5f}, &world);
            require(!player.isGrounded(), "Player dropped 5m above terrain starts airborne");

            PlayerInput idle;
            stepFixed(player, 1.5f, 1.0f / 60.0f, -90.0f, idle, &world);
            require(player.isGrounded(), "Player lands and detects ground after falling");
            require(nearlyEqual(player.position().y, groundY, 0.02f),
                    "Player rests cleanly on terrain surface without falling through");
            require(nearlyEqual(player.velocity().y, 0.0f, 0.01f), "Vertical velocity zeroes on landing");
            std::cout << "[PASS] 2. Gravity & ground detection\n";
        }

        // 3. Jumping apex height & landing
        {
            PlayerController player;
            const float groundY = terrain.heightAt(0.0f, 9.5f);
            player.respawn({0.0f, groundY, 9.5f}, &world);
            require(player.isGrounded(), "Player starts grounded at spawn");

            float maxY = groundY;
            PlayerInput jump;
            jump.jumpPressed = true;
            player.fixedUpdate(1.0f / 120.0f, -90.0f, jump, &world);
            require(!player.isGrounded() && player.velocity().y > 0.0f, "Jump launches player upward");

            PlayerInput idle;
            for (int i = 0; i < 180; ++i)
            {
                player.fixedUpdate(1.0f / 120.0f, -90.0f, idle, &world);
                maxY = std::max(maxY, player.position().y);
            }
            const float jumpGain = maxY - groundY;
            const float expectedApex = (player.config().jumpSpeed * player.config().jumpSpeed) /
                                       (2.0f * player.config().gravity);
            require(jumpGain > expectedApex * 0.85f && jumpGain < expectedApex * 1.15f,
                    "Jump reaches expected apex height");
            require(player.isGrounded() && nearlyEqual(player.position().y, groundY, 0.02f),
                    "Player lands cleanly back on terrain after jump");
            std::cout << "[PASS] 3. Jumping apex (" << jumpGain << "m, expected ~" << expectedApex << "m) & landing\n";
        }

        // 4. WASD movement direction & diagonal normalization
        {
            PlayerController fwdPlayer;
            PlayerController diagPlayer;
            fwdPlayer.respawn({0.0f, terrain.heightAt(0.0f, 0.0f), 0.0f}, &world);
            diagPlayer.respawn({0.0f, terrain.heightAt(0.0f, 0.0f), 0.0f}, &world);

            PlayerInput fwd; fwd.forward = true;
            PlayerInput diag; diag.forward = true; diag.right = true;

            stepFixed(fwdPlayer, 1.0f, 1.0f / 60.0f, -90.0f, fwd, &world);
            stepFixed(diagPlayer, 1.0f, 1.0f / 60.0f, -90.0f, diag, &world);

            require(fwdPlayer.position().z < -4.0f, "W at yaw=-90 moves forward along -Z");
            const float fwdDist = glm::length(glm::vec2(fwdPlayer.position().x, fwdPlayer.position().z));
            const float diagDist = glm::length(glm::vec2(diagPlayer.position().x, diagPlayer.position().z));
            require(std::abs(fwdDist - diagDist) < 0.08f,
                    "Diagonal WASD movement is normalized (not 1.41x faster)");
            std::cout << "[PASS] 4. WASD movement & diagonal normalization (fwd=" << fwdDist
                      << "m, diag=" << diagDist << "m)\n";
        }

        // 5. Frame-rate independence (30 FPS vs 60 FPS vs 144 FPS)
        {
            auto simulateAtFps = [&](float fps) -> float
            {
                PlayerController p;
                p.respawn({0.0f, terrain.heightAt(0.0f, 9.5f), 9.5f}, &world);
                PlayerInput move;
                move.forward = true;
                stepFixed(p, 1.5f, 1.0f / fps, -90.0f, move, &world);
                return 9.5f - p.position().z;
            };
            const float d30 = simulateAtFps(30.0f);
            const float d60 = simulateAtFps(60.0f);
            const float d144 = simulateAtFps(144.0f);
            require(std::abs(d30 - d60) < 0.25f && std::abs(d60 - d144) < 0.25f,
                    "Movement distance consistent across 30/60/144 FPS");
            std::cout << "[PASS] 5. Frame-rate independence (30fps=" << d30
                      << "m, 60fps=" << d60 << "m, 144fps=" << d144 << "m)\n";
        }

        // 6. Slope traversal up & down the northern hill
        {
            PlayerController p;
            p.respawn({0.0f, terrain.heightAt(0.0f, -6.0f), -6.0f}, &world);
            PlayerInput upInput;
            upInput.forward = true;
            upInput.sprint = true;
            const float startY = p.position().y;
            stepFixed(p, 3.0f, 1.0f / 60.0f, -90.0f, upInput, &world);
            require(p.isGrounded(), "Player remains grounded while climbing walkable hill slope");
            require(p.position().y > startY + 2.5f, "Climbing northern hill raises player elevation");

            // Walk back down the slope
            const float peakY = p.position().y;
            PlayerInput downInput;
            downInput.backward = true;
            stepFixed(p, 2.0f, 1.0f / 60.0f, -90.0f, downInput, &world);
            require(p.isGrounded(), "Player sticks smoothly to slope when descending");
            require(p.position().y < peakY - 0.5f, "Descending hill lowers player elevation");
            std::cout << "[PASS] 6. Slope traversal (up: " << startY << "->" << peakY
                      << "m, down: " << p.position().y << "m)\n";
        }

        // 7. Solid AABB wall collision & sliding
        {
            CollisionWorld wallWorld;
            wallWorld.addBoxFromCenter({0.0f, 0.0f, 0.0f}, {30.0f, 0.5f, 30.0f}); // flat floor y=0.5
            wallWorld.addBoxFromCenter({0.0f, 2.0f, -3.0f}, {15.0f, 1.5f, 0.5f}); // wide wall at z=-2.5..-3.5

            PlayerController p;
            p.respawn({0.0f, 0.5f, 0.0f}, &wallWorld);
            PlayerInput move;
            move.forward = true;
            move.right = true;
            stepFixed(p, 2.0f, 1.0f / 60.0f, -90.0f, move, &wallWorld);
            require(p.position().z >= -2.5f + p.config().radius - 0.02f,
                    "Player cannot walk through solid AABB wall");
            require(p.position().x > 2.0f,
                    "Player slides smoothly along AABB wall when moving diagonally");
            std::cout << "[PASS] 7. Solid AABB wall collision & sliding (pos="
                      << p.position().x << "," << p.position().z << ")\n";
        }

        // 8. Solid Cylinder collision (tree trunk) & sliding
        {
            CollisionWorld cylWorld;
            cylWorld.addBoxFromCenter({0.0f, 0.0f, 0.0f}, {20.0f, 0.5f, 20.0f});
            cylWorld.addCylinder({0.0f, 0.5f, -3.0f}, 0.5f, 4.0f);

            PlayerController p;
            p.respawn({0.15f, 0.5f, 0.0f}, &cylWorld);
            PlayerInput move;
            move.forward = true;
            stepFixed(p, 2.0f, 1.0f / 60.0f, -90.0f, move, &cylWorld);
            const float distToTrunk = std::hypot(p.position().x, p.position().z + 3.0f);
            require(distToTrunk >= 0.5f + p.config().radius - 0.02f,
                    "Player cannot penetrate solid cylinder trunk");
            std::cout << "[PASS] 8. Solid cylinder collision & sliding\n";
        }

        // 9. Jumping onto elevated platform & landing on top
        {
            CollisionWorld platWorld;
            platWorld.addBoxFromCenter({0.0f, 0.0f, 0.0f}, {20.0f, 0.5f, 20.0f}); // floor y=0.5
            platWorld.addBoxFromCenter({0.0f, 0.95f, -2.0f}, {1.2f, 0.45f, 1.2f}); // top at y=1.4

            PlayerController p;
            p.respawn({0.0f, 0.5f, 0.0f}, &platWorld);
            PlayerInput jumpFwd;
            jumpFwd.forward = true;
            jumpFwd.jumpPressed = true;
            p.fixedUpdate(1.0f / 120.0f, -90.0f, jumpFwd, &platWorld);

            PlayerInput fwd;
            fwd.forward = true;
            stepFixed(p, 0.35f, 1.0f / 120.0f, -90.0f, fwd, &platWorld);

            PlayerInput idle;
            stepFixed(p, 1.0f, 1.0f / 120.0f, -90.0f, idle, &platWorld);

            require(p.isGrounded() && nearlyEqual(p.position().y, 1.4f, 0.03f),
                    "Player lands on top of elevated jump platform");
            std::cout << "[PASS] 9. Elevated platform jump & landing (y=" << p.position().y << "m)\n";
        }

        // 10. Overhead ceiling collision stops jump upward velocity
        {
            CollisionWorld ceilWorld;
            ceilWorld.addBoxFromCenter({0.0f, 0.0f, 0.0f}, {10.0f, 0.5f, 10.0f}); // floor y=0.5
            ceilWorld.addBoxFromCenter({0.0f, 2.7f, 0.0f}, {4.0f, 0.2f, 4.0f});   // ceiling bottom y=2.5

            PlayerController p;
            p.respawn({0.0f, 0.5f, 0.0f}, &ceilWorld);
            PlayerInput jump;
            jump.jumpPressed = true;
            p.fixedUpdate(1.0f / 120.0f, -90.0f, jump, &ceilWorld);

            float maxHeadY = 0.0f;
            PlayerInput idle;
            for (int i = 0; i < 60; ++i)
            {
                p.fixedUpdate(1.0f / 120.0f, -90.0f, idle, &ceilWorld);
                maxHeadY = std::max(maxHeadY, p.position().y + p.config().height);
            }
            require(maxHeadY <= 2.52f, "Player head stops cleanly beneath overhead ceiling");
            std::cout << "[PASS] 10. Overhead ceiling collision (max head y=" << maxHeadY << "m <= 2.5m)\n";
        }

        // 11. World boundary clamping
        {
            PlayerController p;
            p.respawn({terrain.halfSize() - 5.0f, terrain.heightAt(terrain.halfSize() - 5.0f, 0.0f), 0.0f}, &world);
            PlayerInput moveEast;
            moveEast.forward = true;
            moveEast.sprint = true;
            stepFixed(p, 2.0f, 1.0f / 60.0f, 0.0f, moveEast, &world);
            require(p.position().x <= world.worldHalfExtent() - p.config().radius + 0.02f,
                    "Player is clamped within world bounds");
            std::cout << "[PASS] 11. World boundary clamping (x=" << p.position().x << "m)\n";
        }

        // 12. Camera sync & transient input clear on focus loss
        {
            Camera cam;
            PlayerController p;
            p.respawn({1.0f, terrain.heightAt(1.0f, 2.0f), 2.0f}, &world);
            PlayerInput move;
            move.forward = true;
            stepFixed(p, 0.2f, 1.0f / 60.0f, -90.0f, move, &world);
            require(p.horizontalSpeed() > 0.5f, "Player builds speed before focus loss");
            p.clearTransientInput();
            require(nearlyEqual(p.horizontalSpeed(), 0.0f, 1e-4f), "Focus loss clears horizontal velocity");
            p.syncCamera(cam);
            require(nearlyEqual(cam.getPosition().y, p.position().y + p.config().eyeHeight, 1e-4f),
                    "Camera syncs to player eye height");
            std::cout << "[PASS] 12. Focus-loss cleanup & camera eye-height sync\n";
        }

        // 13. High-FPS (240 FPS) jump press is buffered until physics substep executes
        {
            PlayerController p;
            const float groundY = terrain.heightAt(0.0f, 9.5f);
            p.respawn({0.0f, groundY, 9.5f}, &world);
            constexpr float kFixedDt = 1.0f / 120.0f;
            constexpr float kFrameDt = 1.0f / 240.0f;
            float acc = 0.0f;
            bool pendingJump = false;

            // Frame 1 (240 FPS): Space pressed, accumulator < kFixedDt (no physics substep yet)
            pendingJump = true;
            acc += kFrameDt;
            require(acc < kFixedDt, "First 240 FPS frame does not cross fixed physics step");

            // Frame 2 (240 FPS): Space released, accumulator crosses kFixedDt and consumes buffered jump
            acc += kFrameDt;
            int steps = 0;
            while (acc >= kFixedDt)
            {
                PlayerInput stepInput;
                stepInput.jumpPressed = pendingJump;
                pendingJump = false;
                p.fixedUpdate(kFixedDt, -90.0f, stepInput, &world);
                acc -= kFixedDt;
                ++steps;
            }
            require(steps == 1, "Second 240 FPS frame runs exactly one fixed substep");
            require(!p.isGrounded() && p.velocity().y > 0.0f,
                    "Buffered jump executes cleanly at >120 FPS without dropping input");
            std::cout << "[PASS] 13. High-FPS (240 FPS) jump buffering across frames\n";
        }

        // 14. Airborne platform rim collision consistency (no dead band between step heights)
        {
            CollisionWorld rimWorld;
            rimWorld.addBoxFromCenter({0.0f, 0.0f, 0.0f}, {20.0f, 0.5f, 20.0f}); // floor y=0.5
            rimWorld.addBoxFromCenter({0.0f, 1.0f, -2.0f}, {1.0f, 0.5f, 1.0f}); // top y=1.5, front z=-1.0

            PlayerController p;
            // Place airborne at y=1.22 (0.28m below top: inside old 0.175..0.35 dead band) moving into box
            p.respawn({0.0f, 1.22f, -0.55f}, &rimWorld);
            require(!p.isGrounded(), "Player starts airborne beside platform rim");
            PlayerInput moveFwd;
            moveFwd.forward = true;
            for (int i = 0; i < 10; ++i)
                p.fixedUpdate(1.0f / 120.0f, -90.0f, moveFwd, &rimWorld);
            const bool blockedOutside = (p.position().z >= -1.0f + p.config().radius - 0.02f);
            const bool landedOnTop = (p.position().y >= 1.48f);
            require(blockedOutside || landedOnTop,
                    "Airborne player cannot horizontally clip inside platform upper rim");
            std::cout << "[PASS] 14. Airborne platform rim collision consistency (pos="
                      << p.position().x << "," << p.position().y << "," << p.position().z << ")\n";
        }

        std::cout << "ALL 14 GAMEPLAY TESTS PASSED\n";
        return 0;
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
