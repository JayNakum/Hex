#pragma once

#include "core/common.h"

namespace graphics
{
    struct Vertex
    {
        float position[3];
        float normal[3];
        float tangent[3];
        float uv[2];
    };

    struct MeshData
    {
        std::vector<Vertex> vertices;
        std::vector<uint32_t> indices;
    };

    enum class RenderPassType
    {
        Hair,
    };

    struct RenderObject
    {
        std::string name;
        RenderPassType pass;
        const MeshData& meshData;
    };
}
