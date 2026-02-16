#pragma once
#define GLM_ENABLE_EXPERIMENTAL
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <map>
#include <vector>
#include <string>
#include "Animation.h"
#include <iostream>
#define MAX_BONES 150 // 定义一个宏方便修改

class Animator {
public:
    Animator()
        : m_CurrentAnimation(nullptr), m_NextAnimation(nullptr),
        m_CurrentTime(0.0f), m_HaltTime(0.0f), m_InterTime(0.0f), m_Interpolating(false)
    {
        m_FinalMatrices.reserve(MAX_BONES);
        for (int i = 0; i < MAX_BONES; i++)
            m_FinalMatrices.push_back(glm::mat4(1.0f));
    }

    void PlayAnimation(Animation* pAnimation) {
        if (!pAnimation) return;
        // 如果已经在播放这个动画，或者正在准备切换到这个动画，直接返回
        if (m_CurrentAnimation == pAnimation || m_NextAnimation == pAnimation) return;

        if (m_CurrentAnimation) {
            m_NextAnimation = pAnimation;
            m_Interpolating = true;
            m_InterTime = 0.0f;
            m_HaltTime = m_CurrentTime; // 记录旧动画停在哪
            // 打印调试信息，确认只在切换瞬时打印一次
            std::cout << "[Animator] Starting Transition to: " << pAnimation << std::endl;
        }
        else {
            m_CurrentAnimation = pAnimation;
        }
        // 注意：如果是切换，m_CurrentTime 会在 UpdateAnimation 完成切换时重置，
        // 或者在这里重置，但必须配合上面的 if (m_NextAnimation == pAnimation) 过滤。
        m_CurrentTime = 0.0f;
    }

    void UpdateAnimation(float dt, const std::map<std::string, BoneInfo>& boneInfoMap) {
        if (!m_CurrentAnimation) return;

        float tps = m_CurrentAnimation->GetTicksPerSecond();
        if (tps < 0.001f) tps = 24.0f;

        m_CurrentTime = fmod(m_CurrentTime + tps * dt, m_CurrentAnimation->GetDuration());

        float blendDuration = 0.3f;

        if (m_Interpolating && m_NextAnimation) {
            m_InterTime += dt;
            if (m_InterTime >= blendDuration) {
                m_CurrentAnimation = m_NextAnimation;
                m_NextAnimation = nullptr;
                m_Interpolating = false;
                m_InterTime = 0.0f;
                CalculateBoneTransform(&m_CurrentAnimation->GetRootNode(), glm::mat4(1.0f), boneInfoMap);
            }
            else {
                CalculateTransition(&m_CurrentAnimation->GetRootNode(), glm::mat4(1.0f), blendDuration, boneInfoMap);
            }
        }
        else {
            CalculateBoneTransform(&m_CurrentAnimation->GetRootNode(), glm::mat4(1.0f), boneInfoMap);
        }
    }


    void CalculateBoneTransform(const AssimpNodeData* node, glm::mat4 parentTransform,
        const std::map<std::string, BoneInfo>& boneInfoMap)
    {
        std::string nodeName = node->name;
        glm::mat4 nodeTransform = node->transformation;

        Bone* bone = m_CurrentAnimation->FindBone(nodeName);
        if (bone) {
            // 重点：判断是否是根位移骨骼。
            // 根据你的日志，最顶层的骨骼叫 "Bip001"
            bool isRootBone = (nodeName == "Bip001" || nodeName == "Root" || nodeName == "Hips");
            bone->Update(m_CurrentTime, isRootBone);
            nodeTransform = bone->GetLocalTransform();
        }

        glm::mat4 globalTransform = parentTransform * nodeTransform;

        if (boneInfoMap.find(nodeName) != boneInfoMap.end()) {
            int index = boneInfoMap.at(nodeName).id;
            if (index < MAX_BONES) {
                m_FinalMatrices[index] = globalTransform * boneInfoMap.at(nodeName).offset;
            }
        }

        for (auto& child : node->children) {
            CalculateBoneTransform(&child, globalTransform, boneInfoMap);
        }
    }



    void CalculateTransition(const AssimpNodeData* node, glm::mat4 parentTransform, float blendDuration,
        const std::map<std::string, BoneInfo>& boneInfoMap)
    {
        std::string nodeName = node->name;
        glm::mat4 nodeTransform = node->transformation;

        // 获取当前和下一个动画的骨骼
        Bone* prevBone = m_CurrentAnimation->FindBone(nodeName);
        Bone* nextBone = m_NextAnimation->FindBone(nodeName);

        if (prevBone && nextBone) {
            bool isRootBone = (nodeName == "Bip001" || nodeName == "Root" || nodeName == "Hips");

            // 使用我们修改后的带 isRoot 参数的函数
            glm::mat4 prevTransform = prevBone->GetLocalTransformAtTime(m_HaltTime, isRootBone);
            glm::mat4 nextTransform = nextBone->GetLocalTransformAtTime(0.0f, isRootBone);

            // 提取位置、旋转和缩放信息
            glm::vec3 prevPosition = prevTransform[3];
            glm::vec3 nextPosition = nextTransform[3];

            glm::quat prevRotation = glm::quat_cast(prevTransform);
            glm::quat nextRotation = glm::quat_cast(nextTransform);

            glm::vec3 prevScale = glm::vec3(glm::length(prevTransform[0]), glm::length(prevTransform[1]), glm::length(prevTransform[2]));
            glm::vec3 nextScale = glm::vec3(glm::length(nextTransform[0]), glm::length(nextTransform[1]), glm::length(nextTransform[2]));

            // 计算插值因子
            float factor = glm::clamp(m_InterTime / blendDuration, 0.0f, 1.0f);

            // 插值位置
            glm::vec3 interpolatedPosition = glm::mix(prevPosition, nextPosition, factor);

            // 插值旋转（使用 slerp，避免直接插值旋转带来的问题）
            glm::quat interpolatedRotation = glm::slerp(prevRotation, nextRotation, factor);

            // 插值缩放
            glm::vec3 interpolatedScale = glm::mix(prevScale, nextScale, factor);

            // 重新构造变换矩阵
            nodeTransform = glm::mat4(1.0f);
            nodeTransform = glm::translate(nodeTransform, interpolatedPosition); // 位置插值
            nodeTransform *= glm::mat4_cast(interpolatedRotation); // 旋转插值
            nodeTransform = glm::scale(nodeTransform, interpolatedScale); // 缩放插值
        }

        // 计算全局变换矩阵
        glm::mat4 globalTransform = parentTransform * nodeTransform;

        // 处理骨骼偏移（应用到最终矩阵）
        if (boneInfoMap.find(nodeName) != boneInfoMap.end()) {
            int index = boneInfoMap.at(nodeName).id;
            glm::mat4 offset = boneInfoMap.at(nodeName).offset;
            m_FinalMatrices[index] = globalTransform * offset;
        }

        // 递归处理子节点，确保每个骨骼都被处理
        for (auto& child : node->children) {
            CalculateTransition(&child, globalTransform, blendDuration, boneInfoMap);
        }
    }


    std::vector<glm::mat4>& GetFinalMatrices() { return m_FinalMatrices; }

private:
    std::vector<glm::mat4> m_FinalMatrices;

    Animation* m_CurrentAnimation;
    Animation* m_NextAnimation;

    float m_CurrentTime;   // 当前动画时间
    float m_HaltTime;      // 前动画停下时间
    float m_InterTime;     // 混合动画计时
    bool m_Interpolating;  // 是否在混合中
};
