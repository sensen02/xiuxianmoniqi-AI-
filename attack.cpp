#include "attack.h"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <iostream>
#include <vector>
#include <GLFW/glfw3.h>

extern bool loadModel(const std::string& path, std::vector<Mesh>& outMeshes, glm::vec3& outMin, glm::vec3& outMax);

CombatSystem::CombatSystem() {
    glGenVertexArrays(1, &lightningVAO);
    glGenBuffers(1, &lightningVBO);
}

bool CombatSystem::loadRuneMesh(const std::string& path) {
    glm::vec3 bMin, bMax;
    std::vector<Mesh> meshes;
    if (loadModel(path, meshes, bMin, bMax) && !meshes.empty()) {
        runeMesh = meshes[0]; // 取第一个 Mesh
        runeLoaded = true;
        return true;
    }
    return false;
}

// 绘制圆环符文
void CombatSystem::drawRuneRing(GLuint shader, const glm::vec3& casterPos, const glm::vec3& casterFront, float radius, int runeCount) {
    if (!runeLoaded) return;

    glm::vec3 up(0, 1, 0); // 身体朝上
    glm::vec3 right = glm::normalize(glm::cross(casterFront, up));
    glm::vec3 back = glm::normalize(glm::cross(up, right));

    float time = (float)glfwGetTime();
    for (int i = 0; i < runeCount; ++i) {
        float angle = (float)i / runeCount * glm::two_pi<float>() + time; // 漂浮旋转
        glm::vec3 offset = right * cos(angle) * radius + back * sin(angle) * radius + up * 0.5f * sin(time + i);
        glm::vec3 runePos = casterPos + offset;

        glm::mat4 model = glm::translate(glm::mat4(1.0f), runePos);
        model = glm::scale(model, glm::vec3(0.2f)); // 缩放符文
        glUniformMatrix4fv(glGetUniformLocation(shader, "model"), 1, GL_FALSE, glm::value_ptr(model));

        glBindVertexArray(runeMesh.VAO);
        glDrawArrays(GL_TRIANGLES, 0, (GLsizei)runeMesh.vertices.size() / 3);
    }
}


SkillProjectile::SkillProjectile(const std::string& modelPath, const glm::vec3& startPos, const glm::vec3* casterPos) {
    position = startPos;
    origin = casterPos;
    glm::vec3 bMin, bMax;
    loadModel(modelPath, meshes, bMin, bMax);
}

void SkillProjectile::update(float dt, int orbitIndex, int orbitTotal, const glm::vec3& casterFront) {
    hoverTime += dt;
    if (!isActive) return;

    if (target) {
        glm::vec3 targetPos = glm::vec3(target->transform[3]);
        glm::vec3 dir = targetPos - position;
        if (glm::length(dir) < 0.5f) { isActive = false; return; }
        position += glm::normalize(dir) * speed * dt;
        rotationAngle = atan2(dir.x, dir.z);
    }
    else if (origin) {
        glm::vec3 P = *origin;
        glm::vec3 F = casterFront;
        glm::vec3 U = glm::vec3(0, 1, 0);
        glm::vec3 R = glm::normalize(glm::cross(F, U));
        glm::vec3 realUp = glm::cross(R, F);

        float radius = 1.3f;
        float backDistance = 0.8f;
        float verticalOffset = 1.2f;

        float total = (orbitTotal > 0) ? (float)orbitTotal : 1.0f;
        float angle = ((float)orbitIndex / total) * glm::two_pi<float>();
        float wave = sin(hoverTime * 2.5f + orbitIndex) * 0.04f;

        glm::vec3 targetHoverPos = P
            - F * backDistance
            + R * cos(angle) * (radius + wave)
            + realUp * (sin(angle) * (radius + wave) + verticalOffset);

        position = glm::mix(position, targetHoverPos, 8.0f * dt);
        rotationAngle = atan2(F.x, F.z) - glm::half_pi<float>();
    }
}

void CombatSystem::drawLightning(GLuint shader, const glm::vec3& start, const glm::vec3& end, float time) {
    int segments = 12;
    int bolts = 3; // 多根闪电数量

    glm::vec3 dir = end - start;
    if (glm::length(dir) < 0.01f) return;

    glm::vec3 up = (abs(dir.y) < 0.9f) ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    glm::vec3 side = glm::normalize(glm::cross(dir, up));
    glm::vec3 vertical = glm::normalize(glm::cross(dir, side));

    glBindVertexArray(lightningVAO);
    glBindBuffer(GL_ARRAY_BUFFER, lightningVBO);

    for (int b = 0; b < bolts; ++b) {
        std::vector<float> points;
        glm::vec3 offset = side * ((b - 1) * 0.02f); // 每根闪电稍微偏移
        glm::vec3 step = dir / (float)segments;

        for (int i = 0; i <= segments; ++i) {
            glm::vec3 p = start + step * (float)i + offset;
            if (i > 0 && i < segments) {
                float seed = time * 120.0f + (float)i * 0.5f + b * 10.0f;
                p += side * (sin(seed) * 0.03f) + vertical * (cos(seed * 0.8f) * 0.03f);
            }
            points.push_back(p.x); points.push_back(p.y); points.push_back(p.z);
        }

        glBufferData(GL_ARRAY_BUFFER, points.size() * sizeof(float), points.data(), GL_DYNAMIC_DRAW);

        // 重置变换矩阵
        glm::mat4 identity = glm::mat4(1.0f);
        glUniformMatrix4fv(glGetUniformLocation(shader, "model"), 1, GL_FALSE, glm::value_ptr(identity));
        glUniform1i(glGetUniformLocation(shader, "uIsAnimated"), 0);
        glUniform1f(glGetUniformLocation(shader, "uAlpha"), 1.0f);

        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);

        glDisableVertexAttribArray(1);
        glDisableVertexAttribArray(2);
        glDisableVertexAttribArray(3);
        glVertexAttrib3f(2, 1.0f, 1.0f, 1.0f); // 默认颜色常数

        glUniform1i(glGetUniformLocation(shader, "uIsGlow"), 1);
        glUniform1i(glGetUniformLocation(shader, "uHasTexture"), 0);
        glUniform3f(glGetUniformLocation(shader, "uBaseColor"), 1.0f, 0.84f, 0.0f); // 金色

        glLineWidth(2.0f + b); // 可以让不同闪电宽度稍微不同
        glDrawArrays(GL_LINE_STRIP, 0, (GLsizei)(points.size() / 3));
    }

    // 恢复属性供模型使用
    glEnableVertexAttribArray(1);
    glEnableVertexAttribArray(2);
    glEnableVertexAttribArray(3);
}


void CombatSystem::draw(GLuint shader, const glm::vec3& casterPos, const glm::vec3& casterFront) {
    if (activeSkills.empty()) return;

    float time = (float)glfwGetTime();
    glUseProgram(shader);

    // --- 1. 收集轨道飞剑 ---
    std::vector<SkillProjectile*> orbitSwords;
    for (auto& s : activeSkills) {
        if (s->isActive && !s->target) orbitSwords.push_back(s.get());
    }

    // --- 2. 绘制闪电闭环 (可注释掉以禁用) ---
    if (orbitSwords.size() >= 2) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE); // 加法混合
        glDepthMask(GL_FALSE);             // 闪电不写深度
        glDisable(GL_CULL_FACE);           // 不裁剪线段

        size_t count = orbitSwords.size();
        for (size_t i = 0; i < count; ++i) {
            size_t next = (i + 1) % count; // 闭合环
            drawLightning(shader, orbitSwords[i]->position, orbitSwords[next]->position, time);
        }

        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }

    // 绘制飞剑圆环符文
    if (!activeSkills.empty()) {
        // 计算圆心（飞剑环中心）和半径
        glm::vec3 center(0.0f);
        for (auto& s : activeSkills) center += s->position;
        center /= (float)activeSkills.size(); // 平均位置作为圆心

        float radius = 2.0f;        // 圆环半径
        int runeCount = 12;          // 符文数量

        drawRuneRing(shader, center, casterFront, 2.0f, runeCount);
    }


    // --- 3. 绘制飞剑本体 ---
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_TRUE);

    // 恢复 Attribute 状态供模型使用
    glEnableVertexAttribArray(1);
    glEnableVertexAttribArray(2);
    glEnableVertexAttribArray(3);

    for (auto& s : activeSkills) {
        if (!s->isActive) continue;

        glm::mat4 modelMat = glm::translate(glm::mat4(1.0f), s->position);
        modelMat = glm::rotate(modelMat, s->rotationAngle, glm::vec3(0, 1, 0));
        modelMat = glm::scale(modelMat, glm::vec3(0.3f));

        glUniformMatrix4fv(glGetUniformLocation(shader, "model"), 1, GL_FALSE, glm::value_ptr(modelMat));
        glUniform1i(glGetUniformLocation(shader, "uIsAnimated"), 0);
        glUniform1i(glGetUniformLocation(shader, "uIsGlow"), 1);

        if (!s->target) {
            glUniform3f(glGetUniformLocation(shader, "uBaseColor"), 5.0f, 4.0f, 1.0f);
        }
        else {
            glUniform3f(glGetUniformLocation(shader, "uBaseColor"), 1.0f, 2.0f, 12.0f);
        }

        for (const auto& m : s->meshes) {
            glUniform1i(glGetUniformLocation(shader, "uHasTexture"), m.hasTexture);
            if (m.hasTexture) {
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, m.texture);
            }
            glBindVertexArray(m.VAO);
            glDrawArrays(GL_TRIANGLES, 0, (GLsizei)m.vertices.size());
        }
    }

    glBindVertexArray(0);
    glUniform1i(glGetUniformLocation(shader, "uIsGlow"), 0);
}

void CombatSystem::drawRuneMeshOnly(GLuint shader, const glm::mat4& modelMatrix) {
    if (!runeLoaded) return;
    
    glUniformMatrix4fv(glGetUniformLocation(shader, "model"), 1, GL_FALSE, glm::value_ptr(modelMatrix));
    glUniform1i(glGetUniformLocation(shader, "uIsAnimated"), 0);
    // 这里我们不强制 glow，或者根据需求设为 0
    // 如果是编辑器预览，可能已经设置了半透明
    // glUniform1i(glGetUniformLocation(shader, "uIsGlow"), 0); 
    
    // 如果有纹理
    glUniform1i(glGetUniformLocation(shader, "uHasTexture"), runeMesh.hasTexture);
    if (runeMesh.hasTexture) {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, runeMesh.texture);
    } else {
        glUniform3f(glGetUniformLocation(shader, "uBaseColor"), 0.5f, 0.8f, 1.0f); // 默认颜色
    }

    glBindVertexArray(runeMesh.VAO);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)runeMesh.vertices.size());
    glBindVertexArray(0);
}

void CombatSystem::update(float dt, const glm::vec3& casterPos, const glm::vec3& casterFront) {
    // 1. 先统计当前还在轨道上的飞剑总数
    std::vector<SkillProjectile*> orbitList;
    for (auto& s : activeSkills) {
        if (!s->target && s->isActive) orbitList.push_back(s.get());
    }

    // 2. 更新位置
    int orbitCounter = 0;
    for (int i = 0; i < activeSkills.size(); ++i) {
        auto& s = activeSkills[i];
        if (!s->target) {
            // 待机飞剑平分圆环
            s->update(dt, orbitCounter, (int)orbitList.size(), casterFront);
            orbitCounter++;
        }
        else {
            // 攻击中的飞剑独立运动
            s->update(dt, 0, 1, casterFront);
        }

        if (!s->isActive) {
            activeSkills.erase(activeSkills.begin() + i);
            i--;
        }
    }
}

void CombatSystem::castSkill(int skillID, const glm::vec3& casterPos, const glm::vec3& casterFront, const std::vector<PlacedObject>& worldObjects) {
    const PlacedObject* bestTarget = nullptr;
    float minDistance = 100.0f;
    for (size_t i = 0; i < worldObjects.size(); ++i) {
        glm::vec3 objPos = glm::vec3(worldObjects[i].transform[3]);
        glm::vec3 toObj = glm::normalize(objPos - casterPos);
        if (glm::dot(casterFront, toObj) > 0.6f) {
            float d = glm::distance(casterPos, objPos);
            if (d < minDistance) { minDistance = d; bestTarget = &worldObjects[i]; }
        }
    }
    std::string path = "C:/Users/sense/Desktop/skill.glb";
    auto proj = std::make_unique<SkillProjectile>(path, casterPos + glm::vec3(0, 2, 0), &casterPos);
    proj->target = bestTarget;
    activeSkills.push_back(std::move(proj));
}