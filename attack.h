#pragma once
#include <glm/glm.hpp>
#include <vector>
#include <string>
#include <memory>
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include "common.h"

// 声明 loadModel
bool loadModel(const std::string& path, std::vector<Mesh>& outMeshes, glm::vec3& outMin, glm::vec3& outMax);

struct SkillProjectile {
    std::vector<Mesh> meshes;
    glm::vec3 position;
    float rotationAngle = 0.0f;

    const PlacedObject* target = nullptr;
    const glm::vec3* origin = nullptr;

    bool isActive = true;
    float speed = 25.0f;
    float hoverTime = 0.0f;

    SkillProjectile(const std::string& modelPath, const glm::vec3& startPos, const glm::vec3* casterPos);
    void update(float dt, int index, int total, const glm::vec3& casterFront);
    void draw(GLuint shader);
};

class CombatSystem {
public:
    static CombatSystem& getInstance() {
        static CombatSystem instance;
        return instance;
    }

    // 符文 Mesh
    Mesh runeMesh;
    bool runeLoaded = false;

    // 从模型加载符文（放到 cpp 实现）
    bool loadRuneMesh(const std::string& path);

    // 绘制技能、闪电、符文
    void drawLightning(GLuint shader, const glm::vec3& start, const glm::vec3& end, float time);

    // 绘制圆环符文，围绕 casterPos 身体背后
    void drawRuneRing(GLuint shader, const glm::vec3& casterPos, const glm::vec3& casterFront, float radius, int runeCount);
    void draw(GLuint shader, const glm::vec3& casterPos, const glm::vec3& casterFront);
    // 仅绘制符文 Mesh (用于编辑器预览等)
    void drawRuneMeshOnly(GLuint shader, const glm::mat4& modelMatrix);

    // 技能管理
    void update(float dt, const glm::vec3& casterPos, const glm::vec3& casterFront);
    void castSkill(int skillID, const glm::vec3& casterPos, const glm::vec3& casterFront, const std::vector<PlacedObject>& worldObjects);

private:
    CombatSystem(); // 构造函数在 cpp 实现
    std::vector<std::unique_ptr<SkillProjectile>> activeSkills;

    // 闪电特效
    GLuint lightningVAO = 0;
    GLuint lightningVBO = 0;
};
