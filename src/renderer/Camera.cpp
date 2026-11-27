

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

void Camera::processKeyboard(
    CameraMovement direction,
    float deltaTime
)
{
    float velocity = movementSpeed * deltaTime;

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
