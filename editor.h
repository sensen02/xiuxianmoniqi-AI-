#pragma once
#include <vector>
#include <string>
#include <glm/glm.hpp>
#include <nlohmann/json.hpp>
#include "terrain.h"

// 前向声明 GLFWwindow，因为头文件里只需要指针
struct GLFWwindow;

// 为了方便，这里简单定义一个建筑物结构
struct PlacedBuilding {
    std::string modelPath;
    glm::vec3 position;
    glm::vec3 scale;
    float rotationY; // 绕 Y 轴旋转
};

class EditorSystem {
public:
    EditorSystem();
    ~EditorSystem();

    // 初始化：扫描桌面上的模型
    void Init();

    // 每帧更新：处理输入、射线检测
    void Update(GLFWwindow* window, float dt, const glm::vec3& camPos, const glm::vec3& camFront, const Terrain& terrain);

    // 渲染：绘制放置的物体和预览物体
    void Draw(GLuint shader);

    // 保存/加载
    void Save(const std::string& filepath);
    void Load(const std::string& filepath);

    // 辅助：获取当前选中的模型路径
    std::string GetCurrentModelPath() const;
    const std::vector<PlacedBuilding>& GetBuildings() const { return m_buildings; }
    bool IsEditMode() const { return m_isEditMode; }
    glm::vec3 GetPreviewPos() const { return m_previewPos; }
    float GetCurrentRotation() const { return m_currentRotation; }
    bool HasHit() const { return m_hasHit; }

private:
    std::vector<PlacedBuilding> m_buildings;
    std::vector<std::string> m_availableModels;
    int m_currentModelIndex = 0;

    // 预览相关
    bool m_isEditMode = false;
    glm::vec3 m_previewPos = glm::vec3(0.0f);
    bool m_hasHit = false;
    float m_currentRotation = 0.0f;
    float m_cooldown = 0.0f; // 按键冷却

    // 射线检测地形
    bool RaycastTerrain(const glm::vec3& origin, const glm::vec3& direction, const Terrain& terrain, glm::vec3& outHitPos);
};
