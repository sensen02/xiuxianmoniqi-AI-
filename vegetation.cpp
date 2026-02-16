#include "vegetation.h"
#include "terrain.h"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <iostream>
#include <algorithm>

// 引用外部模型加载函数
extern bool loadModel(const std::string& path, std::vector<Mesh>& outMeshes, glm::vec3& outMin, glm::vec3& outMax);

// --- 哈希函数 (保持整数运算，确保位置绝对死板不动) ---
static float pseudoRandom(int x, int z) {
    int n = x * 374761393 + z * 668265263;
    n = (n ^ (n >> 13)) * 1274126177;
    return (float)(n & 0x7fffffff) / (float)0x7fffffff; // 返回 [0, 1]
}

VegetationSystem::VegetationSystem()
    : shaderProgram(0), grassVBO(0), treeLowVBO(0), treeHighVBO(0),
    grassCount(0), treeCountLow(0), treeCountHigh(0), isGenerating(false),
    currentGridX(0), minGridX(0), maxGridX(0), minGridZ(0), maxGridZ(0)
{
    lastUpdatePos = glm::vec3(-9999.0f);
    updateThreshold = 2.0f;     // 玩家移动 8 米更新一次
    generateRadius = 300.0f;    // 生成半径
    grassDensity = 1.8f;        // 间距
}

VegetationSystem::~VegetationSystem() {
    if (grassVBO) glDeleteBuffers(1, &grassVBO);
    if (treeLowVBO) glDeleteBuffers(1, &treeLowVBO);
    if (treeHighVBO) glDeleteBuffers(1, &treeHighVBO);
    if (shaderProgram) glDeleteProgram(shaderProgram);
}

void VegetationSystem::Init(const std::string& treeLowPath, const std::string& treeHighPath) {
    compileShaders();
    generateGrassMesh();

    glm::vec3 bMin, bMax;

    // 1. 加载低模 (远景)
    if (!loadModel(treeLowPath, treeMeshesLow, bMin, bMax)) {
        std::cerr << "[Veg] Low Tree load failed: " << treeLowPath << std::endl;
    }

    // 2. 加载高模 (近景)
    if (!loadModel(treeHighPath, treeMeshesHigh, bMin, bMax)) {
        std::cerr << "[Veg] High Tree load failed: " << treeHighPath << std::endl;
        // 容错：如果高模挂了，就用低模顶替
        treeMeshesHigh = treeMeshesLow;
    }

    glGenBuffers(1, &grassVBO);
    glGenBuffers(1, &treeLowVBO);
    glGenBuffers(1, &treeHighVBO);

    // 设置属性
    setupAttributes(grassMesh.VAO, grassVBO);
    for (auto& m : treeMeshesLow) setupAttributes(m.VAO, treeLowVBO);
    for (auto& m : treeMeshesHigh) setupAttributes(m.VAO, treeHighVBO);

    std::cout << "Veg Init Done. Low:" << treeMeshesLow.size() << " High:" << treeMeshesHigh.size() << std::endl;
}

void VegetationSystem::generateGrassMesh() {
    std::vector<Vertex> vertices;
    auto addBlade = [&](float angle) {
        float rad = glm::radians(angle);
        float c = cos(rad), s = sin(rad), w = 0.15f, h = 1.0f;
        Vertex v1, v2, v3;
        v1.pos = glm::vec3(-w * c, 0, -w * s); v1.color = glm::vec3(0.2, 0.4, 0.1); v1.uv = glm::vec2(0, 0); v1.normal = glm::vec3(0, 1, 0);
        v2.pos = glm::vec3(w * c, 0, w * s);   v2.color = glm::vec3(0.2, 0.4, 0.1); v2.uv = glm::vec2(1, 0); v2.normal = glm::vec3(0, 1, 0);
        v3.pos = glm::vec3(0, h, 0);      v3.color = glm::vec3(0.4, 0.6, 0.2); v3.uv = glm::vec2(0.5, 1); v3.normal = glm::vec3(0, 1, 0);
        vertices.push_back(v1); vertices.push_back(v2); vertices.push_back(v3);
        };
    addBlade(0); addBlade(60); addBlade(120);

    glGenVertexArrays(1, &grassMesh.VAO);
    glGenBuffers(1, &grassMesh.VBO);
    glBindVertexArray(grassMesh.VAO);
    glBindBuffer(GL_ARRAY_BUFFER, grassMesh.VBO);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STATIC_DRAW);

    // 假设 Vertex 结构体布局： Pos(0), Normal(1), Color(2), UV(3)
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)(sizeof(glm::vec3)));
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)(2 * sizeof(glm::vec3)));
    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)(3 * sizeof(glm::vec3)));
    grassMesh.vertices.resize(vertices.size());
}

void VegetationSystem::setupAttributes(GLuint vao, GLuint vbo) {
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    size_t st = sizeof(InstancedData);
    // Mat4 占用 4 个 vec4 位置 (4, 5, 6, 7)
    for (int i = 0; i < 4; i++) {
        glEnableVertexAttribArray(4 + i);
        glVertexAttribPointer(4 + i, 4, GL_FLOAT, GL_FALSE, (GLsizei)st, (void*)(i * sizeof(glm::vec4)));
        glVertexAttribDivisor(4 + i, 1);
    }
    // Color (8)
    glEnableVertexAttribArray(8);
    glVertexAttribPointer(8, 3, GL_FLOAT, GL_FALSE, (GLsizei)st, (void*)(sizeof(glm::mat4)));
    glVertexAttribDivisor(8, 1);
    glBindVertexArray(0);
}

void VegetationSystem::startAsyncGeneration(glm::vec3 playerPos) {
    isGenerating = true;

    // 锁定网格坐标，避免浮点数漂移
    minGridX = (int)floor((playerPos.x - generateRadius) / grassDensity);
    maxGridX = (int)floor((playerPos.x + generateRadius) / grassDensity);
    minGridZ = (int)floor((playerPos.z - generateRadius) / grassDensity);
    maxGridZ = (int)floor((playerPos.z + generateRadius) / grassDensity);

    currentGridX = minGridX;

    buildingGrass.clear();
    buildingTreesLow.clear();
    buildingTreesHigh.clear();
    lastUpdatePos = playerPos;
}

void VegetationSystem::continueAsyncGeneration(glm::vec3 centerPos, Terrain& terrain) {
    int gridsProcessed = 0;

    while (gridsProcessed < GRIDS_PER_FRAME && currentGridX <= maxGridX) {

        float worldXBase = currentGridX * grassDensity;

        for (int z = minGridZ; z <= maxGridZ; z++) {
            // ★ 核心修复：哈希输入必须是整数网格坐标，保证结果永远一致
            float rnd = pseudoRandom(currentGridX, z);

            // 简单的类型概率
            bool isTree = (rnd > 0.999f);
            bool isGrass = (!isTree && rnd > 0.50f);
            if (!isTree && !isGrass) continue;

            // 偏移量也用哈希生成
            float offX = pseudoRandom(z, currentGridX) * grassDensity;
            float offZ = pseudoRandom(currentGridX, z + 100) * grassDensity;

            float rx = worldXBase + offX;
            float rz = (z * grassDensity) + offZ;

            float grassRadius = generateRadius * 0.3f; // 草只生成在玩家周围 60% 范围内

            // 计算距离剔除
            float distToPlayer = glm::distance(glm::vec2(rx, rz), glm::vec2(centerPos.x, centerPos.z));

            // 树剔除
            if (distToPlayer > generateRadius) continue;

            // 草剔除（只生成在更小范围）
            bool isGrassValid = isGrass && (distToPlayer <= grassRadius);

            // 获取高度
            float y = terrain.getHeight(rx, rz);

            // ★★★ 这里删除了所有的 if (y < 2.0f) continue; ★★★
            // 无论高度是多少，只要算出来了就生成

            glm::vec3 col = terrain.getSurfaceColor(rx, rz);

            InstancedData data;
            glm::mat4 model = glm::translate(glm::mat4(1.0f), glm::vec3(rx, y, rz));
            float rotAngle = rnd * 360.0f;
            model = glm::rotate(model, glm::radians(rotAngle), glm::vec3(0, 1, 0));

            if (isTree) {
                // 树木大小
                float scale = 18.0f + pseudoRandom(z, currentGridX) * 10.0f;
                data.modelMatrix = glm::scale(model, glm::vec3(scale));
                data.color = col;

                // LOD 判断
                if (distToPlayer < LOD_DISTANCE) {
                    buildingTreesHigh.push_back(data);
                }
                else {
                    buildingTreesLow.push_back(data);
                }
            }
            if (isGrassValid) {
                data.modelMatrix = glm::scale(model, glm::vec3(0.6f + rnd * 0.5f));
                data.color = col;
                buildingGrass.push_back(data);
            }

        }
        currentGridX++;
        gridsProcessed++;
    }

    // 完成生成，提交 GPU
    if (currentGridX > maxGridX) {
        grassCount = (int)buildingGrass.size();
        glBindBuffer(GL_ARRAY_BUFFER, grassVBO);
        glBufferData(GL_ARRAY_BUFFER, buildingGrass.size() * sizeof(InstancedData), buildingGrass.data(), GL_DYNAMIC_DRAW);

        treeCountLow = (int)buildingTreesLow.size();
        glBindBuffer(GL_ARRAY_BUFFER, treeLowVBO);
        glBufferData(GL_ARRAY_BUFFER, buildingTreesLow.size() * sizeof(InstancedData), buildingTreesLow.data(), GL_DYNAMIC_DRAW);

        treeCountHigh = (int)buildingTreesHigh.size();
        glBindBuffer(GL_ARRAY_BUFFER, treeHighVBO);
        glBufferData(GL_ARRAY_BUFFER, buildingTreesHigh.size() * sizeof(InstancedData), buildingTreesHigh.data(), GL_DYNAMIC_DRAW);

        isGenerating = false;
        buildingGrass.clear();
        buildingTreesLow.clear();
        buildingTreesHigh.clear();
    }
}

void VegetationSystem::Update(float dt, glm::vec3 playerPos, Terrain& terrain) {
    float d = glm::distance(glm::vec2(playerPos.x, playerPos.z), glm::vec2(lastUpdatePos.x, lastUpdatePos.z));
    if (!isGenerating && d > updateThreshold) startAsyncGeneration(playerPos);
    if (isGenerating) continueAsyncGeneration(playerPos, terrain);
}

void VegetationSystem::Draw(const glm::mat4& view, const glm::mat4& projection, float time, const glm::vec3& cameraPos) {
    if (grassCount == 0 && treeCountLow == 0 && treeCountHigh == 0) return;

    glUseProgram(shaderProgram);

    static bool locsInit = false;
    if (!locsInit) {
        vegLocs.view = glGetUniformLocation(shaderProgram, "view");
        vegLocs.proj = glGetUniformLocation(shaderProgram, "projection");
        vegLocs.lightDir = glGetUniformLocation(shaderProgram, "lightDir");
        vegLocs.camPos = glGetUniformLocation(shaderProgram, "cameraPos");
        vegLocs.time = glGetUniformLocation(shaderProgram, "time");
        vegLocs.uHasTex = glGetUniformLocation(shaderProgram, "uHasTex");
        locsInit = true;
    }

    glUniformMatrix4fv(vegLocs.view, 1, GL_FALSE, glm::value_ptr(view));
    glUniformMatrix4fv(vegLocs.proj, 1, GL_FALSE, glm::value_ptr(projection));
    glUniform3f(vegLocs.lightDir, -0.5f, -1.0f, -0.3f);
    glUniform3fv(vegLocs.camPos, 1, glm::value_ptr(cameraPos));
    glUniform1f(vegLocs.time, time);

    glDisable(GL_CULL_FACE);

    // 1. 渲染草
    if (grassCount > 0) {
        glUniform1i(vegLocs.uHasTex, 0);
        glBindVertexArray(grassMesh.VAO);
        glDrawArraysInstanced(GL_TRIANGLES, 0, (GLsizei)grassMesh.vertices.size(), grassCount);
    }

    // 2. 渲染低模树 (LOD 1)
    if (treeCountLow > 0) {
        for (auto& m : treeMeshesLow) {
            glUniform1i(vegLocs.uHasTex, m.hasTexture ? 1 : 0);
            if (m.hasTexture) {
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, m.texture);
            }
            glBindVertexArray(m.VAO);
            glDrawArraysInstanced(GL_TRIANGLES, 0, (GLsizei)m.vertices.size(), treeCountLow);
        }
    }

    // 3. 渲染高模树 (LOD 0)
    if (treeCountHigh > 0) {
        for (auto& m : treeMeshesHigh) {
            glUniform1i(vegLocs.uHasTex, m.hasTexture ? 1 : 0);
            if (m.hasTexture) {
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, m.texture);
            }
            glBindVertexArray(m.VAO);
            glDrawArraysInstanced(GL_TRIANGLES, 0, (GLsizei)m.vertices.size(), treeCountHigh);
        }
    }
    glEnable(GL_CULL_FACE);
}

void VegetationSystem::compileShaders() {
    const char* vSrc = R"(#version 330 core
        layout (location = 0) in vec3 aPos;
        layout (location = 2) in vec3 aColor;
        layout (location = 3) in vec2 aUV;
        layout (location = 4) in mat4 aInstMat;
        layout (location = 8) in vec3 aInstCol;
        uniform mat4 view; uniform mat4 projection; uniform float time;
        out vec2 UV; out vec3 VertCol;
        void main() {
            UV = aUV;
            VertCol = aColor * aInstCol;
            vec3 p = aPos;
            // 简单的风吹：只有较低的物体(草)摇摆
            if(p.y < 2.0) {
                float s = p.y * 0.15;
                p.x += sin(time + aInstMat[3].x) * s;
            }
            gl_Position = projection * view * aInstMat * vec4(p, 1.0);
        })";
    const char* fSrc = R"(#version 330 core
        in vec2 UV; in vec3 VertCol;
        uniform sampler2D tex; uniform int uHasTex;
        out vec4 FragColor;
        void main() {
            vec4 b = uHasTex == 1 ? texture(tex, UV) : vec4(1.0);
            if(uHasTex == 1 && b.a < 0.4) discard;
            FragColor = vec4(b.rgb * VertCol * 1.3, 1.0);
        })";

    GLuint vs = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vs, 1, &vSrc, nullptr); glCompileShader(vs);
    GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fs, 1, &fSrc, nullptr); glCompileShader(fs);
    shaderProgram = glCreateProgram();
    glAttachShader(shaderProgram, vs); glAttachShader(shaderProgram, fs);
    glLinkProgram(shaderProgram);
}