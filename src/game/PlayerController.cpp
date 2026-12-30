#include "PlayerController.hpp"

#include "renderer/Camera.hpp"

#include <algorithm>
#include <cmath>

namespace
{
    glm::vec3 projectOntoPlane(const glm::vec3& v, const glm::vec3& normal)
    {
        return v - normal * glm::dot(v, normal);
    }
}

PlayerController::PlayerController(const PlayerConfig& config)
    : m_config(config)
{
}

void PlayerController::setWalkSpeed(float speed)
{
    m_config.walkSpeed = std::max(0.5f, speed);
}

void PlayerController::setSprintSpeed(float speed)
{
    m_config.sprintSpeed = std::max(m_config.walkSpeed, speed);
}

void PlayerController::clearTransientInput()
{
    m_jumpBufferTimer = 0.0f;
    m_velocity.x = 0.0f;
    m_velocity.z = 0.0f;
}

void PlayerController::respawn(const glm::vec3& feetPos, const CollisionWorld* world)
{
    m_position = feetPos;
    m_velocity = glm::vec3(0.0f);
    m_groundNormal = glm::vec3(0.0f, 1.0f, 0.0f);
    m_grounded = false;
    m_onSteepSlope = false;
    m_coyoteTimer = 0.0f;
    m_jumpBufferTimer = 0.0f;

    if (world)
    {
        world->clampToWorldBounds(m_position, m_config.radius);
        world->resolveHorizontal(m_position, m_config.radius, m_config.height, m_config.stepHeight);

        if (world->hasTerrain())
        {
            const float groundY = world->terrain()->heightAt(m_position.x, m_position.z);
            if (m_position.y < groundY)
                m_position.y = groundY;
        }

        const SupportSample support = world->sampleSupport(m_position, m_config.radius, m_config.stepHeight);
        if (support.valid && std::abs(m_position.y - support.height) <= m_config.groundSnapDistance)
        {
            m_position.y = support.height;
            m_groundNormal = support.normal;
            m_grounded = true;
            m_coyoteTimer = m_config.coyoteTime;
        }
    }
}

void PlayerController::placeFromEye(const glm::vec3& eyePos, const CollisionWorld* world)
{
    respawn(eyePos - glm::vec3(0.0f, m_config.eyeHeight, 0.0f), world);
}

void PlayerController::syncCamera(Camera& camera) const
{
    camera.setPosition(eyePosition());
}

void PlayerController::fixedUpdate(
    float dt,
    float yawDegrees,
    const PlayerInput& input,
    const CollisionWorld* world
)
{
    if (dt <= 0.0f)
        return;

    const float maxSlopeCos = std::cos(glm::radians(std::clamp(m_config.maxSlopeAngleDeg, 1.0f, 89.0f)));

    // Derive horizontal forward/right vectors from camera yaw (matches Camera::updateVectors)
    const float yawRad = glm::radians(yawDegrees);
    const glm::vec3 forward(std::cos(yawRad), 0.0f, std::sin(yawRad));
    const glm::vec3 right = glm::normalize(glm::cross(forward, glm::vec3(0.0f, 1.0f, 0.0f)));

    glm::vec3 wishDir(0.0f);
    if (input.forward)  wishDir += forward;
    if (input.backward) wishDir -= forward;
    if (input.right)    wishDir += right;
    if (input.left)     wishDir -= right;

    const float wishLen = glm::length(wishDir);
    if (wishLen > 1e-5f)
        wishDir /= wishLen;

    // Update jump buffer & coyote timers
    if (input.jumpPressed)
        m_jumpBufferTimer = m_config.jumpBufferTime;
    else
        m_jumpBufferTimer = std::max(0.0f, m_jumpBufferTimer - dt);

    if (m_grounded && !m_onSteepSlope)
        m_coyoteTimer = m_config.coyoteTime;
    else
        m_coyoteTimer = std::max(0.0f, m_coyoteTimer - dt);

    const float targetSpeed = input.sprint ? m_config.sprintSpeed : m_config.walkSpeed;
    glm::vec3 horizVel(m_velocity.x, 0.0f, m_velocity.z);

    if (m_grounded && !m_onSteepSlope)
    {
        // Ground friction when not actively steering
        if (wishLen <= 1e-5f)
        {
            const float speed = glm::length(horizVel);
            if (speed > 1e-4f)
            {
                const float drop = speed * m_config.groundFriction * dt;
                const float newSpeed = std::max(0.0f, speed - drop);
                horizVel *= (newSpeed / speed);
            }
            else
            {
                horizVel = glm::vec3(0.0f);
            }
        }
        else
        {
            const glm::vec3 targetVel = wishDir * targetSpeed;
            const glm::vec3 delta = targetVel - horizVel;
            const float maxDelta = m_config.groundAccel * dt;
            const float deltaLen = glm::length(delta);
            if (deltaLen <= maxDelta)
                horizVel = targetVel;
            else if (deltaLen > 1e-5f)
                horizVel += (delta / deltaLen) * maxDelta;
        }
    }
    else if (m_grounded && m_onSteepSlope)
    {
        // Slide downhill on overly steep slopes; block uphill climbing.
        const glm::vec3 slopeNormal = glm::normalize(m_groundNormal);
        glm::vec3 downhill = projectOntoPlane(glm::vec3(0.0f, -1.0f, 0.0f), slopeNormal);
        const float downLen = glm::length(downhill);
        if (downLen > 1e-5f)
        {
            downhill /= downLen;
            const glm::vec3 downhillXZ(downhill.x, 0.0f, downhill.z);
            const float xzLen = glm::length(downhillXZ);
            if (xzLen > 1e-5f)
            {
                const glm::vec3 downhillHoriz = downhillXZ / xzLen;
                const float wishUphill = glm::dot(wishDir, -downhillHoriz);
                if (wishUphill > 0.0f)
                    wishDir += downhillHoriz * wishUphill;

                horizVel += downhillHoriz * (m_config.gravity * 0.65f * dt);
            }
        }
        horizVel += wishDir * (m_config.airAccel * 0.35f * dt);
        const float speed = glm::length(horizVel);
        if (speed > m_config.sprintSpeed)
            horizVel *= (m_config.sprintSpeed / speed);
    }
    else
    {
        // Air control
        if (wishLen > 1e-5f)
        {
            const glm::vec3 targetVel = wishDir * targetSpeed;
            const glm::vec3 delta = targetVel - horizVel;
            const float maxDelta = m_config.airAccel * dt;
            const float deltaLen = glm::length(delta);
            if (deltaLen <= maxDelta)
                horizVel = targetVel;
            else if (deltaLen > 1e-5f)
                horizVel += (delta / deltaLen) * maxDelta;
        }
    }

    m_velocity.x = horizVel.x;
    m_velocity.z = horizVel.z;

    // Jump execution (supports coyote time + jump buffer)
    bool jumped = false;
    if (m_jumpBufferTimer > 0.0f && m_coyoteTimer > 0.0f)
    {
        m_velocity.y = m_config.jumpSpeed;
        m_grounded = false;
        m_onSteepSlope = false;
        m_coyoteTimer = 0.0f;
        m_jumpBufferTimer = 0.0f;
        jumped = true;
    }

    // Horizontal motion + collision resolution (use same step allowance as sampleSupport)
    const float prevY = m_position.y;
    const float activeStepUp = (m_grounded && !jumped) ? m_config.stepHeight : (m_config.stepHeight * 0.5f);
    m_position.x += m_velocity.x * dt;
    m_position.z += m_velocity.z * dt;

    if (world)
    {
        world->clampToWorldBounds(m_position, m_config.radius);
        world->resolveHorizontal(m_position, m_config.radius, m_config.height, activeStepUp);
    }

    // Vertical motion (gravity)
    if (!m_grounded || jumped)
    {
        m_velocity.y = std::max(-m_config.maxFallSpeed, m_velocity.y - m_config.gravity * dt);
        m_position.y += m_velocity.y * dt;
    }

    // Ceiling check for overhead AABBs
    if (world && m_velocity.y > 0.0f)
    {
        float ceilingY = 0.0f;
        if (world->checkCeiling(m_position, m_config.radius, m_config.height, ceilingY))
        {
            const float clampedY = ceilingY - m_config.height;
            if (m_position.y > clampedY)
                m_position.y = clampedY;
            m_velocity.y = 0.0f;
        }
    }

    // Ground detection & slope following
    if (world && world->hasGeometry())
    {
        const SupportSample support = world->sampleSupport(m_position, m_config.radius, activeStepUp);

        if (support.valid)
        {
            const bool wasGrounded = m_grounded && !jumped;
            const float heightAboveSupport = m_position.y - support.height;
            const bool fallingOntoSupport = (m_velocity.y <= 0.0f && heightAboveSupport <= 0.05f);
            const bool stickingToSlope = (wasGrounded && heightAboveSupport <= m_config.groundSnapDistance);

            if (!jumped && (fallingOntoSupport || stickingToSlope))
            {
                const bool walkable = (support.normal.y >= maxSlopeCos);
                m_position.y = support.height;
                m_velocity.y = 0.0f;
                m_groundNormal = support.normal;
                m_grounded = true;
                m_onSteepSlope = !walkable;
            }
            else
            {
                m_grounded = false;
                m_onSteepSlope = false;
                m_groundNormal = glm::vec3(0.0f, 1.0f, 0.0f);
            }
        }
        else
        {
            m_grounded = false;
            m_onSteepSlope = false;
            m_groundNormal = glm::vec3(0.0f, 1.0f, 0.0f);
        }

        // Absolute safety net: never allow the player below the exact terrain surface.
        if (world->hasTerrain())
        {
            const float terrainY = world->terrain()->heightAt(m_position.x, m_position.z);
            if (m_position.y < terrainY)
            {
                m_position.y = terrainY;
                m_groundNormal = world->terrain()->normalAt(m_position.x, m_position.z);
                m_onSteepSlope = (m_groundNormal.y < maxSlopeCos);
                m_grounded = true;
                if (m_velocity.y < 0.0f)
                    m_velocity.y = 0.0f;
            }
        }
    }
    else
    {
        // No collision world: keep prevY if grounded otherwise free-fall
        if (m_grounded && !jumped)
            m_position.y = prevY;
    }
}
