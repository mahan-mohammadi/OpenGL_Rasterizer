

#pragma once

#include <glm/glm.hpp>

enum class CameraMovement
{
    Forward,
    Backward,
    Left,
    Right,
    Up,
    Down
};

class Camera
{
public:
    explicit Camera(
        glm::vec3 position = glm::vec3(0.0f, 0.0f, 5.0f)
    );

    glm::mat4 getViewMatrix() const;
    glm::mat4 getProjectionMatrix(
        float aspectRatio,
        float nearPlane = 0.1f,
        float farPlane = 200.0f
    ) const;

    void processKeyboard(
        CameraMovement direction,
        float deltaTime,
        float speedMultiplier = 1.0f
    );

    void processMouseMovement(
        float xOffset,
        float yOffset
    );

    void processMouseScroll(float yOffset);

    void lookAt(const glm::vec3& eye, const glm::vec3& target);
    void setMovementSpeed(float speed);
    void setPosition(const glm::vec3& newPosition);

    const glm::vec3& getPosition() const;
    const glm::vec3& getFront() const;
    const glm::vec3& getRight() const;
    const glm::vec3& getUp() const;
    float getYaw() const;
    float getPitch() const;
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
