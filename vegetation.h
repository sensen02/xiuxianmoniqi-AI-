#ifndef VEGETATION_H
#define VEGETATION_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <vector>
#include <string>
#include "common.h" // 包含 Mesh 结构体定义

// 实例化数据结构
struct InstancedData {
    glm::mat4 modelMatrix;
    glm::vec3 color;
};

// Shader Uniform 位置缓存
struct VegetationLocs {
    GLuint view, proj, lightDir, camPos, time, uHasTex;
};

class VegetationSystem {
public:
    VegetationSystem();
    ~VegetationSystem();

    // 初始化：接收低模和高模路径
    void Init(const std::string& treeLowPath, const std::string& treeHighPath);

    // 每帧更新：计算是否需要重新生成
    void Update(float dt, glm::vec3 playerPos, class Terrain& terrain);

    // 渲染循环
    void Draw(const glm::mat4& view, const glm::mat4& projection, float time, const glm::vec3& cameraPos);

private:
    void compileShaders();
    void generateGrassMesh();
    void setupAttributes(GLuint vao, GLuint vbo);

    // 异步生成逻辑
    void startAsyncGeneration(glm::vec3 playerPos);
    void continueAsyncGeneration(glm::vec3 centerPos, class Terrain& terrain);

    GLuint shaderProgram;
    VegetationLocs vegLocs;

    // --- 草 ---
    Mesh grassMesh;
    GLuint grassVBO;
    int grassCount;
    std::vector<InstancedData> buildingGrass;

    // --- 低模树 (远距离) ---
    std::vector<Mesh> treeMeshesLow;
    GLuint treeLowVBO;
    int treeCountLow;
    std::vector<InstancedData> buildingTreesLow;

    // --- 高模树 (近距离) ---
    std::vector<Mesh> treeMeshesHigh;
    GLuint treeHighVBO;
    int treeCountHigh;
    std::vector<InstancedData> buildingTreesHigh;

    // 生成控制参数
    bool isGenerating;
    glm::vec3 lastUpdatePos;
    float updateThreshold;
    float generateRadius;
    float grassDensity;

    // 网格迭代控制变量
    int currentGridX;
    int minGridX, maxGridX;
    int minGridZ, maxGridZ;

    const int GRIDS_PER_FRAME = 20; // 每帧处理的网格行数
    const float LOD_DISTANCE = 100.0f; // 切换高/低模的距离阈值
};

#endif