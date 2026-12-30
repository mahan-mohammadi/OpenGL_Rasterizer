#pragma once

#include "Mesh.hpp"
#include "RenderConfig.hpp"

#include <glm/glm.hpp>

#include <memory>
#include <optional>
#include <vector>

namespace Geometry
{
    std::unique_ptr<Mesh> createSphere(
        float radius,
        unsigned int rings = 32,
        unsigned int sectors = 64,
        const std::vector<Texture>& textures = {},
        std::optional<MaterialParams> material = std::nullopt
    );

    std::unique_ptr<Mesh> createTorus(
        float majorRadius,
        float minorRadius,
        unsigned int majorSegments = 48,
        unsigned int minorSegments = 24,
        const std::vector<Texture>& textures = {},
        std::optional<MaterialParams> material = std::nullopt
    );

    std::unique_ptr<Mesh> createCylinder(
        float radius,
        float height,
        unsigned int segments = 32,
        const std::vector<Texture>& textures = {},
        std::optional<MaterialParams> material = std::nullopt
    );

    std::unique_ptr<Mesh> createCrystal(
        float radius,
        float height,
        unsigned int sides = 6,
        const std::vector<Texture>& textures = {},
        std::optional<MaterialParams> material = std::nullopt
    );

    std::unique_ptr<Mesh> createPlane(
        float width,
        float depth,
        float uvTiling = 1.0f,
        const std::vector<Texture>& textures = {},
        std::optional<MaterialParams> material = std::nullopt
    );

    std::unique_ptr<Mesh> createSmoothBox(
        const glm::vec3& halfExtents,
        const std::vector<Texture>& textures = {},
        std::optional<MaterialParams> material = std::nullopt
    );

    std::unique_ptr<Mesh> createBox(
        const glm::vec3& halfExtents,
        const std::vector<Texture>& textures = {},
        std::optional<MaterialParams> material = std::nullopt
    );
}
