#pragma once

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <vector>
#include <string>
#include <map>
#include <cfloat>   // FLT_MAX

// 解决 Windows APIENTRY 冲突
#ifdef APIENTRY
#undef APIENTRY
#endif

// 每个顶点最多受多少根骨骼影响
#define MAX_BONE_INFLUENCE 4

// =====================
// 骨骼信息
// =====================
struct BoneInfo {
    int id = -1;                 // bone index
    glm::mat4 offset = glm::mat4(1.0f); // bind pose inverse
};

// =====================
// 顶点结构
// =====================
struct Vertex {
    glm::vec3 pos;       // location 0
    glm::vec3 normal;    // location 1
    glm::vec3 color;     // location 2
    glm::vec2 uv;        // location 3

    int   m_BoneIDs[MAX_BONE_INFLUENCE];
    float m_Weights[MAX_BONE_INFLUENCE];

    Vertex()
        : pos(0.0f), normal(0.0f), color(1.0f), uv(0.0f)
    {
        for (int i = 0; i < MAX_BONE_INFLUENCE; i++) {
            m_BoneIDs[i] = -1;
            m_Weights[i] = 0.0f;
        }
    }
};

// =====================
// Mesh（真正可渲染）
// =====================
struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<unsigned int> indices;

    GLuint VAO = 0;
    GLuint VBO = 0;
    GLuint EBO = 0;

    // 材质
    glm::vec3 baseColor = glm::vec3(1.0f);
    bool hasTexture = false;
    GLuint texture = 0;
};

// =====================
// 场景中放置的物体
// =====================
struct PlacedObject {
    std::vector<Mesh> meshes;
    glm::mat4 transform = glm::mat4(1.0f);

    // 本地空间 AABB
    glm::vec3 minBound = glm::vec3(0.0f);
    glm::vec3 maxBound = glm::vec3(0.0f);

    // 获取世界空间 AABB（用于碰撞 / 物理）
    void getTransformedAABB(glm::vec3& outMin, glm::vec3& outMax) const {
        glm::vec3 corners[8] = {
            {minBound.x, minBound.y, minBound.z},
            {minBound.x, minBound.y, maxBound.z},
            {minBound.x, maxBound.y, minBound.z},
            {minBound.x, maxBound.y, maxBound.z},
            {maxBound.x, minBound.y, minBound.z},
            {maxBound.x, minBound.y, maxBound.z},
            {maxBound.x, maxBound.y, minBound.z},
            {maxBound.x, maxBound.y, maxBound.z}
        };

        outMin = glm::vec3(FLT_MAX);
        outMax = glm::vec3(-FLT_MAX);

        for (int i = 0; i < 8; i++) {
            glm::vec4 worldPos = transform * glm::vec4(corners[i], 1.0f);
            outMin = glm::min(outMin, glm::vec3(worldPos));
            outMax = glm::max(outMax, glm::vec3(worldPos));
        }
    }
};
