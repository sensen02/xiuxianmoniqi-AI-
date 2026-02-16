#include "player.h"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>
#include "stb_image.h"
#include <iostream>
#include "attack.h"

// 外部函数，用于碰撞检测
extern bool isPlayerColliding(glm::vec3 nextPos, const std::vector<PlacedObject>& objects);
extern bool loadModel(const std::string& path, std::vector<Mesh>& outMeshes, glm::vec3& outMin, glm::vec3& outMax);

static GLuint loadTextureFromAssimpLocal(const aiTexture* embeddedTexture) {
    if (!embeddedTexture) return 0;
    GLuint textureID;
    glGenTextures(1, &textureID);
    glBindTexture(GL_TEXTURE_2D, textureID);

    int width, height, nrComponents;
    unsigned char* data = nullptr;
    if (embeddedTexture->mHeight == 0) {
        data = stbi_load_from_memory(reinterpret_cast<unsigned char*>(embeddedTexture->pcData),
            embeddedTexture->mWidth, &width, &height, &nrComponents, 4);
    }
    else {
        data = reinterpret_cast<unsigned char*>(embeddedTexture->pcData);
        width = embeddedTexture->mWidth; height = embeddedTexture->mHeight; nrComponents = 4;
    }

    if (data) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
        glGenerateMipmap(GL_TEXTURE_2D);
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    if (embeddedTexture->mHeight == 0) stbi_image_free(data);
    return textureID;
}

Player::Player(glm::vec3 startPos) {
    position = startPos;
    front = glm::vec3(0.0f, 0.0f, -1.0f);
    up = glm::vec3(0.0f, 1.0f, 0.0f);
    yaw = -90.0f;
    pitch = 0.0f;

    // --- 核心修复：针对 115km 地图调整参数 ---
    moveSpeed = 30.0f;       // 基础速度提高到 100
    acceleration = 50.0f;    // 加速度
    damping = 2.0f;           // 阻力（防止漂移）
    visualYOffset = 1.8f;     // 角色眼睛/相机高度
    modelScale = 0.3f;        // 模型缩放

    isFlying = true;          // 默认开启飞行模式，方便在 115km 地图观察
    isGrounded = false;
    lastSpacePressTime = 0.0f;
    spaceWasPressed = false;
}

void Player::printModelAnimations(const aiScene* scene) {
    if (!scene || scene->mNumAnimations == 0) {
        std::cout << "No animations found in the model." << std::endl;
        return;
    }
    std::cout << "Number of animations: " << scene->mNumAnimations << std::endl;
    for (unsigned int i = 0; i < scene->mNumAnimations; ++i) {
        std::cout << "Animation " << i + 1 << ": " << scene->mAnimations[i]->mName.C_Str() << std::endl;
    }
}
bool Player::loadPlayerModel(const std::string& path) {
    std::cout << "[Player] Start Loading Model: " << path << std::endl;

    playerScene = importer.ReadFile(path,
        aiProcess_Triangulate | aiProcess_FlipUVs | aiProcess_LimitBoneWeights);

    if (!playerScene) {
        std::cerr << "[Player] Assimp Error: " << importer.GetErrorString() << std::endl;
        return false;
    }

    printModelAnimations(playerScene);

    if (playerScene->mNumAnimations > 0) {
        anim_Idle = new Animation(playerScene, 12);
        anim_Jump = new Animation(playerScene, 14);
        anim_Run = new Animation(playerScene, 18);
        anim_Fly = new Animation(playerScene, 18);
    }


    // 材质贴图加载略...
    std::vector<GLuint> textures(playerScene->mNumMaterials, 0);
    for (unsigned int i = 0; i < playerScene->mNumMaterials; i++) {
        aiString str;
        if (playerScene->mMaterials[i]->GetTexture(aiTextureType_DIFFUSE, 0, &str) == AI_SUCCESS) {
            const aiTexture* embeddedTex = playerScene->GetEmbeddedTexture(str.C_Str());
            if (embeddedTex) textures[i] = loadTextureFromAssimpLocal(embeddedTex);
        }
    }

    // 网格加载
    meshes.clear();
    for (unsigned int i = 0; i < playerScene->mNumMeshes; i++) {
        aiMesh* paiMesh = playerScene->mMeshes[i];
        std::cout << "[Player] Mesh " << i << " has " << paiMesh->mNumBones << " bones." << std::endl;

        Mesh m;
        std::vector<Vertex> tempVertices(paiMesh->mNumVertices);
        for (unsigned int j = 0; j < paiMesh->mNumVertices; j++) {
            Vertex& v = tempVertices[j];
            v.pos = glm::vec3(paiMesh->mVertices[j].x, paiMesh->mVertices[j].y, paiMesh->mVertices[j].z);
            v.normal = paiMesh->HasNormals() ? glm::vec3(paiMesh->mNormals[j].x, paiMesh->mNormals[j].y, paiMesh->mNormals[j].z) : glm::vec3(0.0f);
            v.uv = paiMesh->HasTextureCoords(0) ? glm::vec2(paiMesh->mTextureCoords[0][j].x, paiMesh->mTextureCoords[0][j].y) : glm::vec2(0.0f);
            for (int k = 0; k < 4; k++) { v.m_BoneIDs[k] = -1; v.m_Weights[k] = 0.0f; }
        }

        // 加载骨骼权重
        int totalWeightsAttached = 0;
        for (unsigned int b = 0; b < paiMesh->mNumBones; b++) {
            aiBone* bone = paiMesh->mBones[b];
            std::string boneName = bone->mName.C_Str();

            if (m_BoneInfoMap.find(boneName) == m_BoneInfoMap.end()) {
                int id = (int)m_BoneInfoMap.size();
                m_BoneInfoMap[boneName] = { id, toGlmMatrix(bone->mOffsetMatrix) };
            }

            int bID = m_BoneInfoMap[boneName].id;
            for (unsigned int w = 0; w < bone->mNumWeights; w++) {
                int vID = bone->mWeights[w].mVertexId;
                for (int slot = 0; slot < 4; slot++) {
                    if (tempVertices[vID].m_BoneIDs[slot] < 0) {
                        tempVertices[vID].m_BoneIDs[slot] = bID;
                        tempVertices[vID].m_Weights[slot] = bone->mWeights[w].mWeight;
                        totalWeightsAttached++;
                        break;
                    }
                }
            }
        }

        std::cout << "[Player] Mesh " << i << " Attached Weights: " << totalWeightsAttached << std::endl;
        std::cout << "[Player] Bone Mapping Size: " << m_BoneInfoMap.size() << std::endl;

        // 上传到 GPU
        for (unsigned int f = 0; f < paiMesh->mNumFaces; f++)
            for (unsigned int k = 0; k < 3; k++)
                m.vertices.push_back(tempVertices[paiMesh->mFaces[f].mIndices[k]]);

        m.texture = textures[paiMesh->mMaterialIndex];
        m.hasTexture = (m.texture != 0);

        glGenVertexArrays(1, &m.VAO); glGenBuffers(1, &m.VBO);
        glBindVertexArray(m.VAO); glBindBuffer(GL_ARRAY_BUFFER, m.VBO);
        glBufferData(GL_ARRAY_BUFFER, m.vertices.size() * sizeof(Vertex), m.vertices.data(), GL_STATIC_DRAW);

        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)sizeof(glm::vec3));
        glEnableVertexAttribArray(2); glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)(2 * sizeof(glm::vec3)));
        glEnableVertexAttribArray(3); glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)(3 * sizeof(glm::vec3)));
        glEnableVertexAttribArray(4); glVertexAttribIPointer(4, 4, GL_INT, sizeof(Vertex), (void*)offsetof(Vertex, m_BoneIDs));
        glEnableVertexAttribArray(5); glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, m_Weights));

        meshes.push_back(m);
    }

    return true;
}


// ==================== handleInput ====================
void Player::handleInput(GLFWwindow* window, float deltaTime, Terrain& worldTerrain, const std::vector<PlacedObject>& objects) {
    glm::vec3 acc(0.0f);
    float time = (float)glfwGetTime();

    // 双击空格切换飞行状态
    bool spaceIsPressed = (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS);
    if (spaceIsPressed && !spaceWasPressed) {
        if (time - lastSpacePressTime < 0.3f) {
            isFlying = !isFlying;
            velocity.y = 0.0f;
        }
        lastSpacePressTime = time;
    }
    spaceWasPressed = spaceIsPressed;

    // 移动输入
    glm::vec3 horizontalFront = glm::normalize(glm::vec3(front.x, 0.0f, front.z));
    glm::vec3 horizontalRight = glm::normalize(glm::cross(horizontalFront, up));

    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) acc += horizontalFront;
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) acc -= horizontalFront;
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) acc -= horizontalRight;
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) acc += horizontalRight;

    // 技能输入略...

    // 水平速度和加速度
    float currentMaxSpeed = moveSpeed * (glfwGetKey(window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS ? 2.5f : 1.0f);
    float currentAcc = acceleration * (glfwGetKey(window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS ? 2.5f : 1.0f);

    if (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS && isGrounded) {
        velocity.y = 10.0f;  // jumpSpeed 自定义，比如 10.0f
        isGrounded = false;
    }

    if (glm::length(acc) > 0.001f) acc = glm::normalize(acc) * currentAcc;

    velocity.x += acc.x * deltaTime;
    velocity.z += acc.z * deltaTime;

    // 阻力
    velocity.x -= velocity.x * damping * deltaTime;
    velocity.z -= velocity.z * damping * deltaTime;

    // 限制水平速度
    glm::vec2 horizVel(velocity.x, velocity.z);
    if (glm::length(horizVel) > currentMaxSpeed) {
        horizVel = glm::normalize(horizVel) * currentMaxSpeed;
        velocity.x = horizVel.x;
        velocity.z = horizVel.y;
    }

    // 碰撞检测（水平移动）
    glm::vec3 nextPos = position + glm::vec3(velocity.x, 0.0f, velocity.z) * deltaTime;
    if (!isPlayerColliding(nextPos, objects)) {
        position.x = nextPos.x;
        position.z = nextPos.z;
    }
    else {
        velocity.x = 0;
        velocity.z = 0;
    }

    float groundY = worldTerrain.getHeight(position.x, position.z);

    if (isFlying) {
        // 飞行模式：可以上下移动，但不能穿过地形或物体
        glm::vec3 flyAcc(0.0f);

        // 水平移动
        flyAcc += horizontalFront * ((glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) ? 1.0f : 0.0f);
        flyAcc -= horizontalFront * ((glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) ? 1.0f : 0.0f);
        flyAcc -= horizontalRight * ((glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) ? 1.0f : 0.0f);
        flyAcc += horizontalRight * ((glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) ? 1.0f : 0.0f);

        // 上下移动
        if (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS) flyAcc.y += 1.0f;
        if (glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS) flyAcc.y -= 1.0f;

        if (glm::length(flyAcc) > 0.001f) flyAcc = glm::normalize(flyAcc) * currentAcc;

        velocity += flyAcc * deltaTime;

        // 阻力
        velocity -= velocity * damping * deltaTime;

        // 限制水平速度
        glm::vec2 horizVel(velocity.x, velocity.z);
        if (glm::length(horizVel) > currentMaxSpeed) {
            horizVel = glm::normalize(horizVel) * currentMaxSpeed;
            velocity.x = horizVel.x;
            velocity.z = horizVel.y;
        }

        // 水平碰撞检测
        glm::vec3 nextPos = position + glm::vec3(velocity.x, 0.0f, velocity.z) * deltaTime;
        if (!isPlayerColliding(nextPos, objects)) {
            position.x = nextPos.x;
            position.z = nextPos.z;
        }
        else {
            velocity.x = 0;
            velocity.z = 0;
        }

        // 垂直碰撞检测：防止穿地或穿顶
        float groundY = worldTerrain.getHeight(position.x, position.z);
        position.y += velocity.y * deltaTime;
        if (position.y < groundY + visualYOffset) {
            position.y = groundY + visualYOffset;
            velocity.y = 0;
        }
        // TODO: 如果有顶面高度限制，也可加类似检查
    }

    else {
        // 非飞行模式原来的重力逻辑
        velocity.y += GRAVITY * deltaTime;
        position.y += velocity.y * deltaTime;
        float groundY = worldTerrain.getHeight(position.x, position.z);
        if (position.y <= groundY + visualYOffset) {
            position.y = groundY + visualYOffset;
            velocity.y = 0.0f;
            isGrounded = true;
        }
        else {
            isGrounded = false;
        }
    }



    // 动画更新
    bool isMoving = (glm::length(glm::vec2(velocity.x, velocity.z)) > 0.1f);
    if (m_Animator.GetFinalMatrices().size() > 0) {
        if (!isGrounded) m_Animator.PlayAnimation(anim_Jump);
        else if (isMoving) m_Animator.PlayAnimation(anim_Run);
        else m_Animator.PlayAnimation(anim_Idle);

        m_Animator.UpdateAnimation(deltaTime, m_BoneInfoMap);
    }
}

void Player::updateCamera(glm::vec3& outCamPos, glm::vec3& outCamFront, glm::vec3& outCamUp) {
    glm::vec3 newFront;
    newFront.x = cos(glm::radians(yaw)) * cos(glm::radians(pitch));
    newFront.y = sin(glm::radians(pitch));
    newFront.z = sin(glm::radians(yaw)) * cos(glm::radians(pitch));
    this->front = glm::normalize(newFront);

    outCamPos = position - this->front * camDistance + glm::vec3(0, camHeight, 0);
    outCamFront = this->front;
    outCamUp = glm::vec3(0.0f, 1.0f, 0.0f);
}

// ==================== draw ====================
void Player::draw(GLuint shader) {
    if (meshes.empty()) return;
    glUseProgram(shader);

    // 强制重置发光状态，防止被攻击特效影响
    glUniform1i(glGetUniformLocation(shader, "uIsGlow"), 0);
    glUniform1f(glGetUniformLocation(shader, "uAlpha"), 1.0f);

    GLint animLoc = glGetUniformLocation(shader, "uIsAnimated");
    if (animLoc == -1)  std::cout << "[Error] Shader uniform 'uIsAnimated' not found!" << std::endl;
    if (animLoc != -1) glUniform1i(animLoc, 1);

    auto& matrices = m_Animator.GetFinalMatrices();
    GLuint loc = glGetUniformLocation(shader, "finalBonesMatrices");
    if (loc == -1) std::cerr << "[Error] Cannot find shader uniform: finalBonesMatrices" << std::endl;
    if (loc != -1) glUniformMatrix4fv(loc, (GLsizei)matrices.size(), GL_FALSE, glm::value_ptr(matrices[0]));

    glm::vec3 flatFront = glm::normalize(glm::vec3(front.x, 0.0f, front.z));
    float modelYaw = glm::degrees(atan2(flatFront.z, flatFront.x));
    glm::mat4 modelMat = glm::translate(glm::mat4(1.0f), position + glm::vec3(0.0f, visualYOffset, 0.0f));
    modelMat = glm::rotate(modelMat, glm::radians(-modelYaw + 90.0f), glm::vec3(0, 1, 0));
    modelMat = glm::scale(modelMat, glm::vec3(modelScale));
    glUniformMatrix4fv(glGetUniformLocation(shader, "model"), 1, GL_FALSE, glm::value_ptr(modelMat));


    GLint alphaLoc = glGetUniformLocation(shader, "uAlpha");
    if (alphaLoc != -1) glUniform1f(alphaLoc, 1.0f);

    for (const auto& m : meshes) {
        GLint hasTexLoc = glGetUniformLocation(shader, "uHasTexture");
        if (hasTexLoc != -1) glUniform1i(hasTexLoc, m.hasTexture);
        if (m.hasTexture) {
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, m.texture);
        }
        glBindVertexArray(m.VAO);
        glDrawArrays(GL_TRIANGLES, 0, (GLsizei)m.vertices.size());
    }

    if (animLoc != -1) glUniform1i(animLoc, 0);
}
