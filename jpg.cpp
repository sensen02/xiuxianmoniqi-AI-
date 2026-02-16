#include "jpg.h"
#include "stb_image.h" 
#include <glad/glad.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <iostream>

// 全局简易 Quad VAO/VBO
static GLuint quadVAO = 0;
static GLuint quadVBO = 0;
extern GLuint simpleShader; // 声明外部定义的着色器程序 ID

static void initQuad() {
    if (quadVAO != 0) return;
    float vertices[] = {
        // pos(x,y)   tex(u,v)
        0.0f, 0.0f, 0.0f, 0.0f,
        1.0f, 0.0f, 1.0f, 0.0f,
        1.0f, 1.0f, 1.0f, 1.0f,
        0.0f, 1.0f, 0.0f, 1.0f
    };
    unsigned int indices[] = { 0,1,2, 2,3,0 };

    glGenVertexArrays(1, &quadVAO);
    glBindVertexArray(quadVAO);

    glGenBuffers(1, &quadVBO);
    glBindBuffer(GL_ARRAY_BUFFER, quadVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));

    GLuint EBO;
    glGenBuffers(1, &EBO);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW);
}

Texture2D loadTexture(const char* path) {
    Texture2D tex;
    tex.id = 0;
    stbi_set_flip_vertically_on_load(true);

    int channels;
    unsigned char* data = stbi_load(path, &tex.width, &tex.height, &channels, 0);

    if (!data) {
        std::cout << "[ERROR] 技能盘图片加载失败! 路径: " << path << std::endl;
        return tex;
    }

    GLenum format = (channels == 4) ? GL_RGBA : GL_RGB;

    glGenTextures(1, &tex.id);
    glBindTexture(GL_TEXTURE_2D, tex.id);

    // ⭐ 关键点：设置像素对齐（JPG常见问题）
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    glTexImage2D(GL_TEXTURE_2D, 0, format, tex.width, tex.height, 0, format, GL_UNSIGNED_BYTE, data);
    glGenerateMipmap(GL_TEXTURE_2D);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    stbi_image_free(data);
    std::cout << "[SUCCESS] 技能盘加载成功: " << path << " ID: " << tex.id << std::endl;
    return tex;
}

void drawTexture(const Texture2D& tex, const glm::vec2& pos, const glm::vec2& size) {
    if (tex.id == 0 || simpleShader == 0) return;

    initQuad();
    glUseProgram(simpleShader);

    // 1. 状态设置
    glDisable(GL_DEPTH_TEST); // UI 不参与深度测试
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // 2. 投影矩阵（映射到屏幕像素坐标）
    glm::mat4 projection = glm::ortho(0.0f, 1280.0f, 720.0f, 0.0f, -1.0f, 1.0f);

    // 3. 模型变换
    glm::mat4 model = glm::mat4(1.0f);
    model = glm::translate(model, glm::vec3(pos, 0.0f));
    model = glm::scale(model, glm::vec3(size, 1.0f));

    // 4. 设置 Uniform
    glUniformMatrix4fv(glGetUniformLocation(simpleShader, "uProjection"), 1, GL_FALSE, glm::value_ptr(projection));
    glUniformMatrix4fv(glGetUniformLocation(simpleShader, "uModel"), 1, GL_FALSE, glm::value_ptr(model));

    // ⭐ 关键点：设置采样器对应的纹理单元
    glUniform1i(glGetUniformLocation(simpleShader, "image"), 0);

    // 5. 绑定并绘制
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex.id);

    glBindVertexArray(quadVAO);
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);

    // 6. 还原状态供 3D 使用
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
}