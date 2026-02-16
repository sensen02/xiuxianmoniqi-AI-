#pragma once
#include <vector>
#include <map>
#include <string>
#include <glm/glm.hpp>
#include <glad/glad.h>

struct TerrainVertex {
    glm::vec3 pos;
    glm::vec3 normal;
    glm::vec3 color;
    glm::vec2 uv;
};

struct Chunk {
    GLuint VAO = 0, VBO = 0, EBO = 0;
    int indexCount = 0;
    bool isInitialized = false;
    void cleanup() {
        if (VAO) glDeleteVertexArrays(1, &VAO);
        if (VBO) glDeleteBuffers(1, &VBO);
        if (EBO) glDeleteBuffers(1, &EBO);
        VAO = VBO = EBO = 0;
    }
    int lod = 0; // 当前 LOD 级别
};

class Terrain {
public:
    Terrain(const std::string& texturePath);
    ~Terrain();

    GLuint satelliteTexID = 0;
    GLuint grassTexID = 0;
    GLuint rockTexID = 0;
    GLuint snowTexID = 0;

    void update(const glm::vec3& playerPos);
    void draw(GLuint shader, const glm::vec3& lightDir);
    float getHeight(float worldX, float worldZ) const;

    // ★★★ 新增：获取指定世界坐标的地面颜色 (0.0 - 1.0) ★★★
    glm::vec3 getSurfaceColor(float worldX, float worldZ) const;

private:
    const float TOTAL_MAP_SIZE = 115000.0f;
    const float UNIT_SIZE = 25.0f;
    const int CHUNK_SIZE = 65; // 改为 2^n + 1 以支持 LOD
    const int RENDER_DIST = 6;

    // ★★★ 新增：保存 CPU 端的卫星图数据 ★★★
    unsigned char* m_satelliteData = nullptr;
    int m_imgWidth = 0;
    int m_imgHeight = 0;
    int m_imgChannels = 0;

    // 优化：分帧加载队列
    std::vector<std::pair<int, int>> m_loadQueue;
    const int MAX_CHUNKS_PER_FRAME = 1;

    std::map<std::pair<int, int>, Chunk*> m_chunks;
    void createChunk(int cx, int cz, int lod);
    glm::vec3 calculateNormal(float x, float z) const;
};