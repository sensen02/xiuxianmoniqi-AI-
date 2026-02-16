#include "editor.h"
#include <fstream>
#include <iostream>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <GLFW/glfw3.h>
#include <filesystem> // C++17 Filesystem
#include <windows.h>
#include <shlobj.h> // For SHGetKnownFolderPath

// Helper to get Desktop path on Windows
std::string getDesktopPath() {
    PWSTR path = NULL;
    HRESULT hr = SHGetKnownFolderPath(FOLDERID_Desktop, 0, NULL, &path);
    std::wstring widePath;
    if (SUCCEEDED(hr)) {
        widePath = path;
    }
    CoTaskMemFree(path);

    if (widePath.empty()) {
        return "";
    }

    int size_needed = WideCharToMultiByte(CP_UTF8, 0, &widePath[0], (int)widePath.size(), NULL, 0, NULL, NULL);
    std::string strTo(size_needed, 0);
    WideCharToMultiByte(CP_UTF8, 0, &widePath[0], (int)widePath.size(), &strTo[0], size_needed, NULL, NULL);
    return strTo;
}


EditorSystem::EditorSystem() {}
EditorSystem::~EditorSystem() {}

void EditorSystem::Init() {
    std::string desktopPath = getDesktopPath();
    if (desktopPath.empty()) {
        std::cerr << "Could not find Desktop path." << std::endl;
        return;
    }

    std::cout << "Scanning for models on Desktop: " << desktopPath << std::endl;
    int modelCount = 0;
    for (const auto& entry : std::filesystem::directory_iterator(desktopPath)) {
        if (entry.path().extension() == ".glb") {
            m_availableModels.push_back(entry.path().string());
            modelCount++;
        }
    }

    if (modelCount > 0) {
        std::cout << "Found " << modelCount << " models:" << std::endl;
        for (int i = 0; i < m_availableModels.size(); ++i) {
            std::cout << "  [" << i + 1 << "] " << m_availableModels[i] << std::endl;
        }
    } else {
        std::cout << "No .glb models found on Desktop." << std::endl;
    }
}

void EditorSystem::Update(GLFWwindow* window, float dt, const glm::vec3& camPos, const glm::vec3& camFront, const Terrain& terrain) {
    if (m_cooldown > 0.0f) m_cooldown -= dt;

    // 切换编辑模式 (Tab)
    if (glfwGetKey(window, GLFW_KEY_TAB) == GLFW_PRESS && m_cooldown <= 0.0f) {
        m_isEditMode = !m_isEditMode;
        m_cooldown = 0.3f;
        std::cout << "Edit Mode: " << (m_isEditMode ? "ON" : "OFF") << std::endl;
    }

    if (!m_isEditMode) return;

    // 切换模型 (数字键 1, 2...)
    if (glfwGetKey(window, GLFW_KEY_1) == GLFW_PRESS) m_currentModelIndex = 0;
    if (glfwGetKey(window, GLFW_KEY_2) == GLFW_PRESS && m_availableModels.size() > 1) m_currentModelIndex = 1;
    
    // 旋转预览 (R)
    if (glfwGetKey(window, GLFW_KEY_R) == GLFW_PRESS) {
        m_currentRotation += 90.0f * dt;
    }

    // 射线检测
    // 简单的射线步进，因为地形是高度图
    m_hasHit = RaycastTerrain(camPos, camFront, terrain, m_previewPos);

    // 放置 (B)
    if (glfwGetKey(window, GLFW_KEY_B) == GLFW_PRESS && m_cooldown <= 0.0f && m_hasHit) {
        PlacedBuilding b;
        b.modelPath = m_availableModels[m_currentModelIndex];
        b.position = m_previewPos;
        b.scale = glm::vec3(1.0f); // 默认大小
        b.rotationY = m_currentRotation;
        m_buildings.push_back(b);
        m_cooldown = 0.3f;
        std::cout << "Placed building at " << b.position.x << ", " << b.position.z << std::endl;
    }

    // 保存 (K)
    if (glfwGetKey(window, GLFW_KEY_K) == GLFW_PRESS && m_cooldown <= 0.0f) {
        Save("C:/Users/sense/Desktop/buildings.json");
        m_cooldown = 0.5f;
    }

    // 加载 (L)
    if (glfwGetKey(window, GLFW_KEY_L) == GLFW_PRESS && m_cooldown <= 0.0f) {
        Load("C:/Users/sense/Desktop/buildings.json");
        m_cooldown = 0.5f;
    }
    
    // 删除最近的 (Delete)
    if (glfwGetKey(window, GLFW_KEY_DELETE) == GLFW_PRESS && m_cooldown <= 0.0f) {
        if (!m_buildings.empty()) {
            m_buildings.pop_back();
            std::cout << "Removed last building" << std::endl;
        }
        m_cooldown = 0.3f;
    }
}

// 简单的射线步进检测地形高度
bool EditorSystem::RaycastTerrain(const glm::vec3& origin, const glm::vec3& direction, const Terrain& terrain, glm::vec3& outHitPos) {
    glm::vec3 p = origin;
    glm::vec3 step = glm::normalize(direction) * 2.0f; // 步长 2 米
    
    for (int i = 0; i < 250; ++i) { // 检查 500 米
        p += step;
        float h = terrain.getHeight(p.x, p.z);
        if (p.y < h) {
            // 命中
            outHitPos = p;
            outHitPos.y = h;
            return true;
        }
    }
    return false;
}

void EditorSystem::Save(const std::string& filepath) {
    nlohmann::json j;
    j["buildings"] = nlohmann::json::array();
    for (const auto& b : m_buildings) {
        j["buildings"].push_back({
            {"model", b.modelPath},
            {"x", b.position.x},
            {"y", b.position.y},
            {"z", b.position.z},
            {"rot", b.rotationY},
            {"scale", b.scale.x}
        });
    }
    std::ofstream o(filepath);
    o << j.dump(4) << std::endl;
    std::cout << "Saved " << m_buildings.size() << " buildings to " << filepath << std::endl;
}

void EditorSystem::Load(const std::string& filepath) {
    std::ifstream i(filepath);
    if (!i.is_open()) {
        std::cout << "Failed to open save file: " << filepath << std::endl;
        return;
    }
    nlohmann::json j;
    i >> j;

    m_buildings.clear();
    for (const auto& item : j["buildings"]) {
        PlacedBuilding b;
        b.modelPath = item["model"];
        b.position = glm::vec3(item["x"], item["y"], item["z"]);
        b.rotationY = item["rot"];
        float s = item["scale"];
        b.scale = glm::vec3(s);
        m_buildings.push_back(b);
    }
    std::cout << "Loaded " << m_buildings.size() << " buildings." << std::endl;
}

// Draw 需要在外部实现具体的模型渲染，因为 EditorSystem 不持有模型资源
// 这里我们只是提供接口，实际上我们会在 Main 中遍历 m_buildings 并渲染
void EditorSystem::Draw(GLuint shader) {
    // 这里的 Draw 主要是为了画一些编辑器特有的东西，比如预览框
    // 实际的建筑渲染还是在 Main loop 里做比较方便，或者在这里调用外部的回调
}

std::string EditorSystem::GetCurrentModelPath() const {
    if (m_availableModels.empty()) return "";
    return m_availableModels[m_currentModelIndex];
}
