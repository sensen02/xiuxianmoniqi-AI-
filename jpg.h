#pragma once
#include <glad/glad.h>
#define GLM_ENABLE_EXPERIMENTAL
#include <glm/glm.hpp>

struct Texture2D {
    GLuint id = 0;           // OpenGL 纹理ID
    int width = 0;
    int height = 0;
};

// 加载 JPG/PNG 文件，返回 Texture2D
Texture2D loadTexture(const char* path);

// 绘制纹理到屏幕上
// pos: 左下角位置, size: 宽高
void drawTexture(const Texture2D& tex, const glm::vec2& pos, const glm::vec2& size);
