

#pragma once

#include <glm/glm.hpp>

enum class CameraMovement
{
    Forward,
    Backward,
    Left,
    Right
};

class Camera
{
public:
    explicit Camera(
        glm::vec3 position = glm::vec3(0.0f, 0.0f, 5.0f)
    );

    glm::mat4 getViewMatrix() const;

    void processKeyboard(
        CameraMovement direction,
        float deltaTime
    );

    void processMouseMovement(
        float xOffset,
        float yOffset
    );

    void processMouseScroll(float yOffset);

    float getZoom() const;

private:
    void updateVectors();

    glm::vec3 position;
    glm::vec3 front;
    glm::vec3 up;
    glm::vec3 right;
    glm::vec3 worldUp;

    float yaw = -90.0f;
    float pitch = 0.0f;

    float movementSpeed = 4.0f;
    float mouseSensitivity = 0.1f;
    float zoom = 45.0f;
};
