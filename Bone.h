#pragma once
// 必须在所有 GLM 包含之前定义
#ifndef GLM_ENABLE_EXPERIMENTAL
#define GLM_ENABLE_EXPERIMENTAL
#endif

#include <vector>
#include <string>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/quaternion.hpp>
#include <assimp/scene.h>

struct KeyPosition { glm::vec3 position; float timeStamp; };
struct KeyRotation { glm::quat orientation; float timeStamp; };
struct KeyScale { glm::vec3 scale; float timeStamp; };

class Bone {
private:
    std::vector<KeyPosition> m_Positions;
    std::vector<KeyRotation> m_Rotations;
    std::vector<KeyScale> m_Scales;
    int m_NumPositions, m_NumRotations, m_NumScalings;
    glm::mat4 m_LocalTransform;
    std::string m_Name;
    int m_ID;

public:
    Bone(const std::string& name, int ID, const aiNodeAnim* channel)
        : m_Name(name), m_ID(ID), m_LocalTransform(1.0f) {
        // ... 原有的构造函数代码保持不变 ...
        m_NumPositions = channel->mNumPositionKeys;
        for (unsigned int i = 0; i < channel->mNumPositionKeys; ++i) {
            aiVector3D aiPos = channel->mPositionKeys[i].mValue;
            m_Positions.push_back({ glm::vec3(aiPos.x, aiPos.y, aiPos.z), (float)channel->mPositionKeys[i].mTime });
        }
        m_NumRotations = channel->mNumRotationKeys;
        for (unsigned int i = 0; i < channel->mNumRotationKeys; ++i) {
            aiQuaternion aiOri = channel->mRotationKeys[i].mValue;
            m_Rotations.push_back({ glm::quat(aiOri.w, aiOri.x, aiOri.y, aiOri.z), (float)channel->mRotationKeys[i].mTime });
        }
        m_NumScalings = channel->mNumScalingKeys;
        for (unsigned int i = 0; i < channel->mNumScalingKeys; ++i) {
            aiVector3D aiScale = channel->mScalingKeys[i].mValue;
            m_Scales.push_back({ glm::vec3(aiScale.x, aiScale.y, aiScale.z), (float)channel->mScalingKeys[i].mTime });
        }
    }

    // 新增：Animator 需要调用的函数

    glm::mat4 GetLocalTransformAtTime(float time, bool isRoot = false) {
        glm::mat4 translation = InterpolatePosition(time);

        // 如果是根骨骼，我们通常希望忽略它的 Y 轴位移（让代码控制跳跃）
        // 甚至可以忽略 XZ 轴位移（让代码控制行走）
        if (isRoot) {
            translation[3][0] = 0.0f; // 忽略 X
            translation[3][1] = 0.0f; // 忽略 Y (关键：防止动画带起高度)
            translation[3][2] = 0.0f; // 忽略 Z
        }

        glm::mat4 rotation = InterpolateRotation(time);
        glm::mat4 scale = InterpolateScaling(time);
        return translation * rotation * scale;
    }
    void Update(float animationTime, bool isRoot = false) {
        m_LocalTransform = GetLocalTransformAtTime(animationTime, isRoot);
    }


    glm::mat4 GetLocalTransform() { return m_LocalTransform; }
    std::string GetBoneName() const { return m_Name; }

private:
    // 修正：增加对 size_t 的强转解决有符号/无符号不匹配
    int GetPositionIndex(float time) {
        for (int i = 0; i < (int)m_Positions.size() - 1; ++i)
            if (time < m_Positions[i + 1].timeStamp) return i;
        return 0;
    }
    int GetRotationIndex(float time) {
        for (int i = 0; i < (int)m_Rotations.size() - 1; ++i)
            if (time < m_Rotations[i + 1].timeStamp) return i;
        return 0;
    }
    int GetScaleIndex(float time) {
        for (int i = 0; i < (int)m_Scales.size() - 1; ++i)
            if (time < m_Scales[i + 1].timeStamp) return i;
        return 0;
    }

    // 插值函数实现（保持你原有的逻辑，确保调用 GetPositionIndex 等）
    glm::mat4 InterpolatePosition(float time) {
        if (m_NumPositions == 1) return glm::translate(glm::mat4(1.0f), m_Positions[0].position);
        int p0 = GetPositionIndex(time); int p1 = p0 + 1;
        float factor = (time - m_Positions[p0].timeStamp) / (m_Positions[p1].timeStamp - m_Positions[p0].timeStamp);
        return glm::translate(glm::mat4(1.0f), glm::mix(m_Positions[p0].position, m_Positions[p1].position, factor));
    }
    glm::mat4 InterpolateRotation(float time) {
        if (m_NumRotations == 1) return glm::toMat4(glm::normalize(m_Rotations[0].orientation));
        int p0 = GetRotationIndex(time); int p1 = p0 + 1;
        float factor = (time - m_Rotations[p0].timeStamp) / (m_Rotations[p1].timeStamp - m_Rotations[p0].timeStamp);
        return glm::toMat4(glm::normalize(glm::slerp(m_Rotations[p0].orientation, m_Rotations[p1].orientation, factor)));
    }
    glm::mat4 InterpolateScaling(float time) {
        if (m_NumScalings == 1) return glm::scale(glm::mat4(1.0f), m_Scales[0].scale);
        int p0 = GetScaleIndex(time); int p1 = p0 + 1;
        float factor = (time - m_Scales[p0].timeStamp) / (m_Scales[p1].timeStamp - m_Scales[p0].timeStamp);
        return glm::scale(glm::mat4(1.0f), glm::mix(m_Scales[p0].scale, m_Scales[p1].scale, factor));
    }
    

};