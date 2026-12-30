

#include "Camera.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

Camera::Camera(glm::vec3 position)
    : position(position),
      front(0.0f, 0.0f, -1.0f),
      up(0.0f, 1.0f, 0.0f),
      right(1.0f, 0.0f, 0.0f),
      worldUp(0.0f, 1.0f, 0.0f)
{
    updateVectors();
}

glm::mat4 Camera::getViewMatrix() const
{
    return glm::lookAt(
        position,
        position + front,
        up
    );
}

glm::mat4 Camera::getProjectionMatrix(
    float aspectRatio,
    float nearPlane,
    float farPlane
) const
{
    const float safeAspect = (aspectRatio > 0.0f) ? aspectRatio : 1.0f;
    return glm::perspective(
        glm::radians(zoom),
        safeAspect,
        nearPlane,
        farPlane
    );
}

void Camera::processKeyboard(
    CameraMovement direction,
    float deltaTime,
    float speedMultiplier
)
{
    const float velocity = movementSpeed * std::max(0.1f, speedMultiplier) * deltaTime;

    switch (direction)
    {
        case CameraMovement::Forward:
            position += front * velocity;
            break;

        case CameraMovement::Backward:
            position -= front * velocity;
            break;

        case CameraMovement::Left:
            position -= right * velocity;
            break;

        case CameraMovement::Right:
            position += right * velocity;
            break;

        case CameraMovement::Up:
            position += worldUp * velocity;
            break;

        case CameraMovement::Down:
            position -= worldUp * velocity;
            break;
    }
}

void Camera::processMouseMovement(
    float xOffset,
    float yOffset
)
{
    xOffset *= mouseSensitivity;
    yOffset *= mouseSensitivity;

    yaw += xOffset;
    pitch += yOffset;

    pitch = std::clamp(pitch, -89.0f, 89.0f);

    updateVectors();
}

void Camera::processMouseScroll(float yOffset)
{
    zoom -= yOffset;
    zoom = std::clamp(zoom, 1.0f, 90.0f);
}

void Camera::lookAt(const glm::vec3& eye, const glm::vec3& target)
{
    position = eye;
    const glm::vec3 dir = target - eye;
    const float len = glm::length(dir);
    if (len > 1e-5f)
    {
        const glm::vec3 normDir = dir / len;
        pitch = std::clamp(glm::degrees(std::asin(std::clamp(normDir.y, -1.0f, 1.0f))), -89.0f, 89.0f);
        yaw = glm::degrees(std::atan2(normDir.z, normDir.x));
    }
    updateVectors();
}

void Camera::setMovementSpeed(float speed)
{
    movementSpeed = std::max(0.1f, speed);
}

void Camera::setPosition(const glm::vec3& newPosition)
{
    position = newPosition;
}

const glm::vec3& Camera::getPosition() const
{
    return position;
}

const glm::vec3& Camera::getFront() const
{
    return front;
}

const glm::vec3& Camera::getRight() const
{
    return right;
}

const glm::vec3& Camera::getUp() const
{
    return up;
}

float Camera::getYaw() const
{
    return yaw;
}

float Camera::getPitch() const
{
    return pitch;
}

float Camera::getZoom() const
{
    return zoom;
}

void Camera::updateVectors()
{
    glm::vec3 direction;

    direction.x = std::cos(glm::radians(yaw))
                * std::cos(glm::radians(pitch));

    direction.y = std::sin(glm::radians(pitch));

    direction.z = std::sin(glm::radians(yaw))
                * std::cos(glm::radians(pitch));

    front = glm::normalize(direction);

    right = glm::normalize(
        glm::cross(front, worldUp)
    );

    up = glm::normalize(
        glm::cross(right, front)
    );
}
