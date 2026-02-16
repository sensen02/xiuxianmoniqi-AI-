#ifndef PLAYER_H
#define PLAYER_H

#include "common.h"
#include "terrain.h"
#ifdef APIENTRY
#undef APIENTRY
#endif
#include <GLFW/glfw3.h>
#include <vector>
#include <map>
#include <string>
#include "Animator.h"
#include <assimp/scene.h>
#include <assimp/Importer.hpp>

class Player {
public:
    // 基础属性
    glm::vec3 position;
    glm::vec3 front, up, velocity = glm::vec3(0.0f);
    float yaw, pitch, moveSpeed;
    float acceleration = 30.0f, damping = 2.0f;
    std::vector<Mesh> meshes;
    float modelScale = 0.1f;

    // 动画相关
    Animator m_Animator;                       // 动画控制器
    std::map<std::string, BoneInfo> m_BoneInfoMap; // 名称->ID和Offset
    Animation* anim_Idle = nullptr;
    Animation* anim_Run = nullptr;
    Animation* anim_Jump = nullptr;
    Animation* anim_Fly = nullptr;
    float visualYOffset = 1.0f; // 用来调整模型显示的垂直高度
    const aiScene* playerScene = nullptr;
    Assimp::Importer importer; // 保持 importer 存在，Scene 才有效

    GLuint shaderProgram = 0;
    int currentAnimIndex = 0;

    // 物理与飞行状态
    bool isFlying = false;
    bool isGrounded = false;
    float lastSpacePressTime = 0.0f;
    bool spaceWasPressed = false;

    // 物理常量
    static constexpr float GRAVITY = -50.0f;
    static constexpr float JUMP_FORCE = 10.0f;

    // 第三人称摄像机参数
    float camDistance = 16.0f;
    float camHeight = 5.0f;

    Player(glm::vec3 startPos);

    // 模型加载与动画控制
    bool loadPlayerModel(const std::string& path);
    void handleInput(GLFWwindow* window, float deltaTime, Terrain& terrain, const std::vector<PlacedObject>& objects);
    void updateCamera(glm::vec3& outCamPos, glm::vec3& outCamFront, glm::vec3& outCamUp);
    void draw(GLuint shader);
    void printModelAnimations(const aiScene* scene);

    glm::mat4 toGlmMatrix(const aiMatrix4x4& from) {
        glm::mat4 to;
        to[0][0] = from.a1; to[1][0] = from.a2; to[2][0] = from.a3; to[3][0] = from.a4;
        to[0][1] = from.b1; to[1][1] = from.b2; to[2][1] = from.b3; to[3][1] = from.b4;
        to[0][2] = from.c1; to[1][2] = from.c2; to[2][2] = from.c3; to[3][2] = from.c4;
        to[0][3] = from.d1; to[1][3] = from.d2; to[2][3] = from.d3; to[3][3] = from.d4;
        return to;
    }
};

#endif
