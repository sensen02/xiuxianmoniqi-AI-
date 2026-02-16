#pragma once
#include <map>
#include <string>
#include "Bone.h"

struct AssimpNodeData {
    glm::mat4 transformation = glm::mat4(1.0f); // 初始化
    std::string name = "";
    std::vector<AssimpNodeData> children;
};

class Animation {
public:
    Animation() = default;
    Animation(const aiScene* scene, int animIndex) {
        auto animation = scene->mAnimations[animIndex];
        m_Duration = (float)animation->mDuration;
        m_TicksPerSecond = (float)animation->mTicksPerSecond;
        ReadHierarchyData(m_RootNode, scene->mRootNode);
        ReadMissingBones(animation);
    }

    // 在 Animation::FindBone 函数中
    Bone* FindBone(const std::string& name) {
        auto it = std::find_if(m_Bones.begin(), m_Bones.end(), [&](const Bone& bone) {
            return bone.GetBoneName() == name; // 修正：小写 g 改为大写 G
            });
        return it == m_Bones.end() ? nullptr : &(*it);
    }

    float GetTicksPerSecond() { return m_TicksPerSecond; }
    float GetDuration() { return m_Duration; }
    const AssimpNodeData& GetRootNode() { return m_RootNode; }

private:
    void ReadMissingBones(const aiAnimation* animation) {
        for (int i = 0; i < animation->mNumChannels; i++) {
            auto channel = animation->mChannels[i];
            m_Bones.push_back(Bone(channel->mNodeName.data, i, channel));
        }
    }

    void ReadHierarchyData(AssimpNodeData& dest, const aiNode* src) {
        dest.name = src->mName.data;
        // 注意：这里需要你原来的 toGlmMatrix 函数转换 Assimp 矩阵
        dest.transformation = ConvertMatrixToGLMFormat(src->mTransformation);
        for (int i = 0; i < src->mNumChildren; i++) {
            AssimpNodeData newData;
            ReadHierarchyData(newData, src->mChildren[i]);
            dest.children.push_back(newData);
        }
    }

    // 辅助矩阵转换
    glm::mat4 ConvertMatrixToGLMFormat(const aiMatrix4x4& from) {
        glm::mat4 to;
        to[0][0] = from.a1; to[1][0] = from.a2; to[2][0] = from.a3; to[3][0] = from.a4;
        to[0][1] = from.b1; to[1][1] = from.b2; to[2][1] = from.b3; to[3][1] = from.b4;
        to[0][2] = from.c1; to[1][2] = from.c2; to[2][2] = from.c3; to[3][2] = from.c4;
        to[0][3] = from.d1; to[1][3] = from.d2; to[2][3] = from.d3; to[3][3] = from.d4;
        return to;
    }

    float m_Duration;
    float m_TicksPerSecond;
    std::vector<Bone> m_Bones;
    AssimpNodeData m_RootNode;
};