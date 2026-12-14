#pragma once
#include <array>
#include <string>
struct GLFWwindow;
class Scene;
class Camera;
struct RenderConfig;
struct RenderStats;
class Editor {
public:
    explicit Editor(GLFWwindow* window);
    ~Editor();
    Editor(const Editor&) = delete;
    Editor& operator=(const Editor&) = delete;
    void begin(Scene&, Camera&, RenderConfig&, const RenderStats&, int width, int height, bool captured);
    void draw();
private:
    GLFWwindow* window;
    std::array<char,4096> path{};
    std::string status;
};
