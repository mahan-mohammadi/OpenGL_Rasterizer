#pragma once

#include "CollisionWorld.hpp"

#include <glm/glm.hpp>

class Camera;

struct PlayerConfig
{
    // Real-world player capsule dimensions (meters)
    float height = 1.80f;
    float eyeHeight = 1.62f;
    float radius = 0.35f;
    float stepHeight = 0.35f;

    // Movement tuning
    float walkSpeed = 5.5f;
    float sprintSpeed = 9.0f;
    float groundAccel = 55.0f;
    float groundFriction = 14.0f;
    float airAccel = 16.0f;

    // Jump & gravity tuning
    float gravity = 22.0f;
    float jumpSpeed = 8.2f;
    float maxFallSpeed = 50.0f;
    float maxSlopeAngleDeg = 48.0f;
    float coyoteTime = 0.12f;
    float jumpBufferTime = 0.12f;
    float groundSnapDistance = 0.35f;
};

struct PlayerInput
{
    bool forward = false;
    bool backward = false;
    bool left = false;
    bool right = false;
    bool sprint = false;
    bool jumpPressed = false;
};

class PlayerController
{
public:
    explicit PlayerController(const PlayerConfig& config = PlayerConfig{});

    // Places player safely at feetPos (snapped above terrain/support at XZ if world has terrain).
    void respawn(const glm::vec3& feetPos, const CollisionWorld* world);

    // Places player so eye sits at eyePos, clamped above terrain if present.
    void placeFromEye(const glm::vec3& eyePos, const CollisionWorld* world);

    // Fixed-timestep physics step. Uses yawDegrees from the camera for horizontal wish direction.
    void fixedUpdate(
        float dt,
        float yawDegrees,
        const PlayerInput& input,
        const CollisionWorld* world
    );

    // Copies the player's eye position into the rendering camera.
    void syncCamera(Camera& camera) const;

    // Clears jump buffer / transient input timers (e.g. on window focus loss).
    void clearTransientInput();

    const PlayerConfig& config() const { return m_config; }
    PlayerConfig& config() { return m_config; }

    const glm::vec3& position() const { return m_position; }
    glm::vec3 eyePosition() const { return m_position + glm::vec3(0.0f, m_config.eyeHeight, 0.0f); }
    const glm::vec3& velocity() const { return m_velocity; }
    const glm::vec3& groundNormal() const { return m_groundNormal; }

    bool isGrounded() const { return m_grounded; }
    bool isOnSteepSlope() const { return m_onSteepSlope; }
    float horizontalSpeed() const { return glm::length(glm::vec2(m_velocity.x, m_velocity.z)); }

    void setWalkSpeed(float speed);
    void setSprintSpeed(float speed);

private:
    PlayerConfig m_config{};
    glm::vec3 m_position{0.0f};      // Feet position (world space)
    glm::vec3 m_velocity{0.0f};
    glm::vec3 m_groundNormal{0.0f, 1.0f, 0.0f};

    bool m_grounded = false;
    bool m_onSteepSlope = false;
    float m_coyoteTimer = 0.0f;
    float m_jumpBufferTimer = 0.0f;
};
