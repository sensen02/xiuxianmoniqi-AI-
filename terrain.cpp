#include <glad/glad.h>
#ifndef APIENTRY
#define APIENTRY
#endif
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h> 

#include "terrain.h"
#include <glm/gtc/type_ptr.hpp>
#include "stb_image.h" 
#include <iostream>
#include <cmath>
#include <algorithm> // for clamp

#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FF
#endif

Terrain::Terrain(const std::string& texturePath) {
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    stbi_set_flip_vertically_on_load(false);

    // ★★★ 修改：强制加载为 RGB (3通道)，简化后续处理 ★★★
    int channelsInFile;
    m_satelliteData = stbi_load(texturePath.c_str(), &m_imgWidth, &m_imgHeight, &channelsInFile, 3);
    m_imgChannels = 3; // 强制设为 3

    if (m_satelliteData) {
        glGenTextures(1, &satelliteTexID);
        glBindTexture(GL_TEXTURE_2D, satelliteTexID);

        // 既然强制加载了 RGB，这里直接用 GL_RGB
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, m_imgWidth, m_imgHeight, 0, GL_RGB, GL_UNSIGNED_BYTE, m_satelliteData);
        glGenerateMipmap(GL_TEXTURE_2D);

        float maxAniso = 0.0f;
        if (glTexParameterf) {
            glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &maxAniso);
            glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, (maxAniso > 8.0f ? 8.0f : maxAniso));
        }

        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);

        // ★★★ 注意：这里不要 stbi_image_free(m_satelliteData) 了！我们要留着给草用 ★★★
        std::cout << "[Terrain] Satellite map loaded into RAM & VRAM: " << texturePath << std::endl;
    }
    else {
        std::cerr << "[Terrain] Failed to load satellite map: " << texturePath << std::endl;
    }

    // 加载细节纹理 lambda (保持不变，细节图不需要保存在 RAM)
    auto loadDetail = [&](const char* path) -> GLuint {
        int w, h, c;
        unsigned char* d = stbi_load(path, &w, &h, &c, STBI_rgb_alpha);
        if (!d) {
            std::cerr << "[Terrain] Failed to load detail texture: " << path << std::endl;
            return 0;
        }
        GLuint id; glGenTextures(1, &id);
        glBindTexture(GL_TEXTURE_2D, id);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, d);
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        stbi_image_free(d);
        return id;
        };

    grassTexID = loadDetail("C:/Users/sense/Desktop/grass.png");
    rockTexID = loadDetail("C:/Users/sense/Desktop/rock.png");
    snowTexID = loadDetail("C:/Users/sense/Desktop/snow.png");
}

Terrain::~Terrain() {
    for (auto& p : m_chunks) {
        if (p.second) { p.second->cleanup(); delete p.second; }
    }
    if (satelliteTexID) glDeleteTextures(1, &satelliteTexID);
    if (grassTexID)     glDeleteTextures(1, &grassTexID);
    if (rockTexID)      glDeleteTextures(1, &rockTexID);
    if (snowTexID)      glDeleteTextures(1, &snowTexID);

    // ★★★ 新增：在这里释放内存 ★★★
    if (m_satelliteData) {
        stbi_image_free(m_satelliteData);
        m_satelliteData = nullptr;
    }
}

float Terrain::getHeight(float x, float z) const {
    float h = sin(x * 0.0001f) * cos(z * 0.0001f) * 1500.0f;
    h += sin(x * 0.0008f + z * 0.0005f) * 300.0f;
    h += cos(x * 0.003f) * 40.0f;
    return h - 700.0f;
}

// ★★★ 实现：读取指定坐标的颜色 ★★★
// Terrain.cpp
glm::vec3 Terrain::getSurfaceColor(float worldX, float worldZ) const {
    // 如果没有图片数据，返回一个基础草绿色
    if (!m_satelliteData) return glm::vec3(0.2f, 0.4f, 0.2f);

    // 1. 一行代码完成世界坐标到 UV 的映射 (0.0 到 1.0)
    float u = (worldX / TOTAL_MAP_SIZE) + 0.5f;
    float v = (worldZ / TOTAL_MAP_SIZE) + 0.5f;

    // 2. 映射到像素坐标并钳制范围 (防止越界崩溃)
    int px = std::clamp((int)(u * (m_imgWidth - 1)), 0, m_imgWidth - 1);
    int py = std::clamp((int)(v * (m_imgHeight - 1)), 0, m_imgHeight - 1);

    // 3. 直接计算指针位置
    // 注意：stbi 默认从上往下读，如果显示反了，把 py 改成 (m_imgHeight - 1 - py)
    unsigned char* pixel = &m_satelliteData[(py * m_imgWidth + px) * m_imgChannels];

    // 4. 返回归一化颜色
    return glm::vec3(pixel[0], pixel[1], pixel[2]) / 255.0f;
}

glm::vec3 Terrain::calculateNormal(float x, float z) const {
    float eps = UNIT_SIZE * 1.5f;
    float hL = getHeight(x - eps, z);
    float hR = getHeight(x + eps, z);
    float hD = getHeight(x, z - eps);
    float hU = getHeight(x, z + eps);
    return glm::normalize(glm::vec3(hL - hR, 3.0f * eps, hD - hU)); // 加强 Y 防止闪烁
}

void Terrain::update(const glm::vec3& playerPos) {
    float chunkWorldSize = (CHUNK_SIZE - 1) * UNIT_SIZE;
    int pcx = (int)std::floor(playerPos.x / chunkWorldSize);
    int pcz = (int)std::floor(playerPos.z / chunkWorldSize);

    // 0. 检查现有区块的 LOD 是否需要更新
    for (auto it = m_chunks.begin(); it != m_chunks.end(); ) {
        int dx = std::abs(it->first.first - pcx);
        int dz = std::abs(it->first.second - pcz);
        int dist = std::max(dx, dz);

        // 计算目标 LOD
        int targetLOD = 0;
        if (dist > 4) targetLOD = 2;
        else if (dist > 2) targetLOD = 1;

        // 如果 LOD 不匹配，删除重建（下次 update 会重新生成）
        if (it->second->lod != targetLOD) {
            it->second->cleanup();
            delete it->second;
            it = m_chunks.erase(it);
        } else {
            ++it;
        }
    }

    // 1. 收集缺失的区块
    std::vector<std::pair<int, int>> missingChunks;
    for (int z = pcz - RENDER_DIST; z <= pcz + RENDER_DIST; z++) {
        for (int x = pcx - RENDER_DIST; x <= pcx + RENDER_DIST; x++) {
            if (m_chunks.find({ x, z }) == m_chunks.end()) {
                missingChunks.push_back({ x, z });
            }
        }
    }

    // 2. 按距离排序（优先加载最近的）
    std::sort(missingChunks.begin(), missingChunks.end(), [pcx, pcz](const std::pair<int, int>& a, const std::pair<int, int>& b) {
        float d1 = (float)((a.first - pcx) * (a.first - pcx) + (a.second - pcz) * (a.second - pcz));
        float d2 = (float)((b.first - pcx) * (b.first - pcx) + (b.second - pcz) * (b.second - pcz));
        return d1 < d2;
    });

    // 3. 限制每帧创建数量
    int createdCount = 0;
    for (const auto& pos : missingChunks) {
        if (createdCount >= MAX_CHUNKS_PER_FRAME) break;

        int dx = std::abs(pos.first - pcx);
        int dz = std::abs(pos.second - pcz);
        int dist = std::max(dx, dz);

        int lod = 0;
        if (dist > 4) lod = 2;
        else if (dist > 2) lod = 1;

        createChunk(pos.first, pos.second, lod);
        createdCount++;
    }

    // 4. 卸载远端区块
    for (auto it = m_chunks.begin(); it != m_chunks.end(); ) {
        if (std::abs(it->first.first - pcx) > RENDER_DIST + 1 ||
            std::abs(it->first.second - pcz) > RENDER_DIST + 1) {
            it->second->cleanup();
            delete it->second;
            it = m_chunks.erase(it);
        }
        else {
            ++it;
        }
    }
}

void Terrain::createChunk(int cx, int cz, int lod) {
    Chunk* chunk = new Chunk();
    chunk->lod = lod;

    std::vector<TerrainVertex> vertices;
    std::vector<unsigned int> indices;
    float chunkWorldSize = (CHUNK_SIZE - 1) * UNIT_SIZE;
    float startX = cx * chunkWorldSize;
    float startZ = cz * chunkWorldSize;

    int step = 1 << lod;
    // 计算当前 LOD 下的行列顶点数
    int hVertices = (CHUNK_SIZE - 1) / step + 1;
    int vVertices = (CHUNK_SIZE - 1) / step + 1;

    for (int z = 0; z < CHUNK_SIZE; z += step) {
        for (int x = 0; x < CHUNK_SIZE; x += step) {
            float worldX = startX + x * UNIT_SIZE;
            float worldZ = startZ + z * UNIT_SIZE;
            TerrainVertex v{};
            v.pos = { worldX, getHeight(worldX, worldZ), worldZ };
            v.normal = calculateNormal(worldX, worldZ);
            v.color = { 1.0f, 1.0f, 1.0f };
            v.uv.x = (worldX / TOTAL_MAP_SIZE) + 0.5f;
            v.uv.y = (worldZ / TOTAL_MAP_SIZE) + 0.5f;
            vertices.push_back(v);
        }
    }

    for (int z = 0; z < vVertices - 1; z++) {
        for (int x = 0; x < hVertices - 1; x++) {
            unsigned int i = z * hVertices + x;
            indices.push_back(i); indices.push_back(i + hVertices); indices.push_back(i + 1);
            indices.push_back(i + 1); indices.push_back(i + hVertices); indices.push_back(i + hVertices + 1);
        }
    }

    glGenVertexArrays(1, &chunk->VAO);
    glGenBuffers(1, &chunk->VBO);
    glGenBuffers(1, &chunk->EBO);
    glBindVertexArray(chunk->VAO);
    glBindBuffer(GL_ARRAY_BUFFER, chunk->VBO);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(TerrainVertex), vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, chunk->EBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int), indices.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(TerrainVertex), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(TerrainVertex), (void*)offsetof(TerrainVertex, normal));
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(TerrainVertex), (void*)offsetof(TerrainVertex, color));
    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(TerrainVertex), (void*)offsetof(TerrainVertex, uv));
    chunk->indexCount = (int)indices.size();
    chunk->isInitialized = true;
    m_chunks[{ cx, cz }] = chunk;
}
void Terrain::draw(GLuint shader, const glm::vec3& lightDir) {
    glUseProgram(shader);
    glUniformMatrix4fv(glGetUniformLocation(shader, "model"), 1, GL_FALSE, glm::value_ptr(glm::mat4(1.0f)));
    glUniform3fv(glGetUniformLocation(shader, "lightDir"), 1, glm::value_ptr(lightDir));

    // 1. 绑定卫星主图 -> 槽位 0
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, satelliteTexID);
    glUniform1i(glGetUniformLocation(shader, "baseColorTex"), 0);

    // 2. 绑定草地高清图 -> 槽位 2 (对应 shader 中的 grassMap)
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, grassTexID);
    glUniform1i(glGetUniformLocation(shader, "grassMap"), 2);

    // 3. 绑定岩石高清图 -> 槽位 3 (对应 shader 中的 rockMap)
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, rockTexID);
    glUniform1i(glGetUniformLocation(shader, "rockMap"), 3);

    // 4. 绑定雪地高清图 -> 槽位 4 (对应 shader 中的 snowMap)
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, snowTexID);
    glUniform1i(glGetUniformLocation(shader, "snowMap"), 4);

    glUniform1i(glGetUniformLocation(shader, "uHasTexture"), 1);

    // 绘制所有激活的区块
    for (auto& [coord, chunk] : m_chunks) {
        if (chunk && chunk->isInitialized) {
            glBindVertexArray(chunk->VAO);
            glDrawElements(GL_TRIANGLES, chunk->indexCount, GL_UNSIGNED_INT, 0);
        }
    }
}
