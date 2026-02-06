// 文件已更新：增加放置/预览功能、透明度支持（uAlpha）、并在渲染中绘制已放置物体与预览
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <iostream>
#include <vector>
#include <string>
#include <cstddef>
#include <random>
#include <cmath>
#include "deepseek.h"

#if __has_include(<filesystem>)
#include <filesystem>
#define HAS_STD_FILESYSTEM 1
#else
#define HAS_STD_FILESYSTEM 0
#endif

#include "tiny_gltf.h" // 请在项目中提供 tiny_gltf 的实现 (tinygltf_impl.cpp)

const std::string api_key = "sk-23454e73d88c44099d6e34e9458c254b";

struct Vertex {
    glm::vec3 pos;
    glm::vec3 normal;
    glm::vec3 color;
    glm::vec2 uv;
};

struct Mesh {
    GLuint VAO = 0;
    GLuint VBO = 0;
    std::vector<Vertex> vertices;
    GLuint texture = 0;
    glm::vec3 baseColor = glm::vec3(0.8f);
    bool hasTexture = false;
};

struct PlacedObject {
    std::vector<Mesh> meshes;
    glm::mat4 transform = glm::mat4(1.0f);
};

const unsigned int SHADOW_WIDTH = 2048;
const unsigned int SHADOW_HEIGHT = 2048;
const unsigned int SCR_WIDTH = 1280;
const unsigned int SCR_HEIGHT = 720;

// ---------- 着色器源码（片段着色器增加 uAlpha） ----------
const char* vertexShaderSource = R"(
#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aColor;
layout(location = 3) in vec2 aUV;

uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;
uniform mat4 lightSpace;

out vec3 Normal;
out vec3 FragPos;
out vec3 Color;
out vec2 UV;
out vec4 FragPosLightSpace;

void main()
{
    FragPos = vec3(model * vec4(aPos, 1.0));
    Normal = mat3(transpose(inverse(model))) * aNormal;
    Color = aColor;
    UV = aUV;
    FragPosLightSpace = lightSpace * vec4(FragPos, 1.0);
    gl_Position = projection * view * vec4(FragPos, 1.0);
}
)";
const char* fragmentShaderSource = R"(
#version 330 core
in vec3 Normal;
in vec3 FragPos;
in vec3 Color;
in vec2 UV;
in vec4 FragPosLightSpace;

uniform vec3 lightDir;
uniform sampler2D baseColorTex;
uniform sampler2D depthMap;
uniform sampler3D noiseTex;
uniform int uHasTexture;
uniform vec3 uBaseColor;
uniform float ambientFactor;
uniform float specularPower;
uniform vec3 viewPos;
uniform vec2 shadowTexelSize;
uniform float uTime;
uniform float pcfRadius;

// 云参数
uniform float uCloudAltitude;
uniform float uCloudThickness;
uniform float uCloudDensity;
uniform float uCloudScale;
uniform float uCloudSpeed;

uniform float uAlpha; // 新增：全局透明度

out vec4 FragColor;

float ShadowPCF(vec4 fragPosLightSpace, vec3 normal, vec3 lightDir)
{
    vec3 projCoords = fragPosLightSpace.xyz / fragPosLightSpace.w;
    projCoords = projCoords * 0.5 + 0.5;
    if (projCoords.x < 0.0 || projCoords.x > 1.0 || projCoords.y < 0.0 || projCoords.y > 1.0) return 0.0;
    float currentDepth = projCoords.z;
    float bias = max(0.005 * (1.0 - dot(normal, -normalize(lightDir))), 0.0006);
    float shadow = 0.0;
    int samples = 0;
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            vec2 offset = vec2(float(x), float(y)) * shadowTexelSize * pcfRadius;
            float closestDepth = texture(depthMap, projCoords.xy + offset).r;
            if (currentDepth - bias > closestDepth) shadow += 1.0;
            samples += 1;
        }
    }
    return shadow / float(samples);
}

float fbm_from_noise3D(vec3 p) {
    float v = 0.0;
    float amp = 0.5;
    float freq = 1.0;
    for (int i = 0; i < 4; ++i) {
        vec3 coord = p * freq;
        float n = texture(noiseTex, coord).r;
        v += amp * n;
        freq *= 2.0;
        amp *= 0.5;
    }
    return v;
}

void main()
{
    vec3 N = normalize(Normal);
    vec3 L = normalize(-lightDir);
    vec3 V = normalize(viewPos - FragPos);
    vec3 H = normalize(L + V);

    float diff = max(dot(N, L), 0.0);
    float spec = 0.0;
    if (diff > 0.0) spec = pow(max(dot(N, H), 0.0), specularPower);

    vec3 base = (uHasTexture == 1) ? texture(baseColorTex, UV).rgb : Color * uBaseColor;

    vec3 cloudP = FragPos * uCloudScale;
    cloudP.x += uTime * uCloudSpeed * 0.1;
    cloudP.z += uTime * uCloudSpeed * 0.05;

    float cloudValue = fbm_from_noise3D(cloudP);
    cloudValue = smoothstep(0.3, 0.7, cloudValue);

    float halfThickness = uCloudThickness * 0.5;
    float distFromCenter = abs(FragPos.y - uCloudAltitude);
    float heightMask = 1.0 - smoothstep(0.0, halfThickness, distFromCenter);

    float cloudAlpha = cloudValue * uCloudDensity * heightMask;
    cloudAlpha = clamp(cloudAlpha, 0.0, 1.0);

    float shadow = ShadowPCF(FragPosLightSpace, N, lightDir);
    shadow = clamp(shadow + cloudAlpha * 0.5, 0.0, 1.0);

    vec3 ambient = ambientFactor * base;
    vec3 lighting = (1.0 - shadow) * (diff * base + spec * vec3(0.5));
    vec3 surfaceColor = ambient + lighting;

    vec3 finalColor = mix(surfaceColor, vec3(0.95, 0.95, 1.0), cloudAlpha);

    FragColor = vec4(finalColor, uAlpha);
}
)";

const char* depthVertexSrc = R"(
#version 330 core
layout(location = 0) in vec3 aPos;
uniform mat4 model;
uniform mat4 lightSpace;
void main() { gl_Position = lightSpace * model * vec4(aPos, 1.0); }
)";
const char* depthFragmentSrc = R"(
#version 330 core
void main() { }
)";
const char* skyVertexSrc = R"(
#version 330 core
layout(location = 0) in vec2 aPos;
out vec2 vUV;
void main() {
    vUV = aPos * 0.5 + 0.5;
    gl_Position = vec4(aPos, 0.999, 1.0);
}
)";
const char* skyFragmentSrc = R"(
#version 330 core
in vec2 vUV;
out vec4 FragColor;

uniform vec3 uSunDir;
uniform vec3 uSunColor;
uniform float uSunIntensity;

vec3 lerp(vec3 a, vec3 b, float t) { return a + (b-a)*t; }

void main() {
    vec2 xy = vUV * 2.0 - 1.0;
    float t = clamp(xy.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 zenith = vec3(0.05, 0.15, 0.4);
    vec3 horizon = vec3(0.6, 0.7, 0.85);
    vec3 sky = lerp(horizon, zenith, pow(t, 0.8));
    float sunHeight = clamp(uSunDir.y, 0.0, 1.0);
    sky *= (0.2 + 0.8 * sunHeight);
    FragColor = vec4(sky, 1.0);
}
)";

// ---------- 前置声明 ----------
bool loadGltfMeshes(const std::string& path, std::vector<Mesh>& outMeshes);
GLuint Create3DNoiseTexture(int size);
void processKeyboard(GLFWwindow* window, float deltaTime);
void renderMeshes(GLuint shader, const std::vector<Mesh>& meshes, const glm::mat4& model, float alpha);

// ---------- 放置系统全局状态 ----------
std::vector<PlacedObject> worldObjects;
std::vector<Mesh> previewMeshes;
glm::vec3 previewPos = glm::vec3(0.0f);
bool isPlacing = false;
float previewAlpha = 0.5f;

// ---------- 全局相机与鼠标 ----------
glm::vec3 cameraPos   = glm::vec3(0.0f, 2.0f, 5.0f);
glm::vec3 cameraFront = glm::vec3(0.0f, 0.0f, -1.0f);
glm::vec3 cameraUp    = glm::vec3(0.0f, 1.0f,  0.0f);

float lastX = SCR_WIDTH / 2.0f;
float lastY = SCR_HEIGHT / 2.0f;
bool firstMouse = true;
float yaw   = -90.0f;
float pitch =  0.0f;

void mouse_callback(GLFWwindow* window, double xposIn, double yposIn) {
    float xpos = static_cast<float>(xposIn);
    float ypos = static_cast<float>(yposIn);
    if (firstMouse) { lastX = xpos; lastY = ypos; firstMouse = false; }
    float xoffset = xpos - lastX;
    float yoffset = lastY - ypos;
    lastX = xpos; lastY = ypos;
    float sensitivity = 0.1f;
    xoffset *= sensitivity; yoffset *= sensitivity;
    yaw += xoffset; pitch += yoffset;
    if (pitch > 89.0f) pitch = 89.0f;
    if (pitch < -89.0f) pitch = -89.0f;
    glm::vec3 front;
    front.x = cos(glm::radians(yaw)) * cos(glm::radians(pitch));
    front.y = sin(glm::radians(pitch));
    front.z = sin(glm::radians(yaw)) * cos(glm::radians(pitch));
    cameraFront = glm::normalize(front);
}

// ---------- 窗口初始化 ----------
GLFWwindow* initWindow() {
    if (!glfwInit()) return nullptr;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow* window = glfwCreateWindow(SCR_WIDTH, SCR_HEIGHT, "glTF Viewer (shadows + clouds + sky)", nullptr, nullptr);
    if (!window) { glfwTerminate(); return nullptr; }
    glfwMakeContextCurrent(window);
    glfwSetCursorPosCallback(window, mouse_callback);
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) return nullptr;
    glViewport(0, 0, SCR_WIDTH, SCR_HEIGHT);
    glEnable(GL_DEPTH_TEST);
    return window;
}

// ---------- shader helper ----------
static GLuint compileShader(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint len; glGetShaderiv(s, GL_INFO_LOG_LENGTH, &len);
        std::string log(len, '\0'); glGetShaderInfoLog(s, len, nullptr, log.data());
        std::cerr << "Shader compile error: " << log << std::endl;
        glDeleteShader(s); return 0;
    }
    return s;
}
unsigned int createShaderProgram(const char* vertSrc, const char* fragSrc) {
    GLuint vs = compileShader(GL_VERTEX_SHADER, vertSrc); if (!vs) return 0;
    GLuint fs = compileShader(GL_FRAGMENT_SHADER, fragSrc); if (!fs) { glDeleteShader(vs); return 0; }
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs); glAttachShader(prog, fs);
    glLinkProgram(prog);
    GLint ok; glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) { GLint len; glGetProgramiv(prog, GL_INFO_LOG_LENGTH, &len); std::string log(len,'\0'); glGetProgramInfoLog(prog,len,nullptr,log.data()); std::cerr<<"Program link error: "<<log<<"\n"; glDeleteProgram(prog); prog=0; }
    glDeleteShader(vs); glDeleteShader(fs);
    return static_cast<unsigned int>(prog);
}

// ---------- 3D 噪声纹理 (CPU 随机填充) ----------
GLuint Create3DNoiseTexture(int size) {
    std::vector<unsigned char> data(size * size * size);
    std::mt19937 rng(1337);
    std::uniform_int_distribution<int> dist(0, 255);
    for (size_t i = 0; i < data.size(); ++i) data[i] = static_cast<unsigned char>(dist(rng));
    GLuint tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_3D, tex);
    glTexImage3D(GL_TEXTURE_3D, 0, GL_R8, size, size, size, 0, GL_RED, GL_UNSIGNED_BYTE, data.data());
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_REPEAT);
    glBindTexture(GL_TEXTURE_3D, 0);
    return tex;
}

// ---------- tinygltf 辅助：accessor & texture (impl same as previous) ----------
static bool ReadVec3Accessor_impl(const tinygltf::Model& model, const tinygltf::Accessor& acc, std::vector<glm::vec3>& out) {
    if (acc.componentType != TINYGLTF_COMPONENT_TYPE_FLOAT) return false;
    if (acc.type != TINYGLTF_TYPE_VEC3) return false;
    const tinygltf::BufferView& bv = model.bufferViews[acc.bufferView];
    const tinygltf::Buffer& buf = model.buffers[bv.buffer];
    size_t byteOffset = bv.byteOffset + acc.byteOffset;
    const float* data = reinterpret_cast<const float*>(buf.data.data() + byteOffset);
    out.resize(acc.count);
    for (size_t i = 0; i < acc.count; ++i) out[i] = glm::vec3(data[i*3], data[i*3+1], data[i*3+2]);
    return true;
}
static bool ReadColorAccessor_impl(const tinygltf::Model& model, const tinygltf::Accessor& acc, std::vector<glm::vec3>& out) {
    if (acc.componentType != TINYGLTF_COMPONENT_TYPE_FLOAT) return false;
    if (acc.type != TINYGLTF_TYPE_VEC3 && acc.type != TINYGLTF_TYPE_VEC4) return false;
    const tinygltf::BufferView& bv = model.bufferViews[acc.bufferView];
    const tinygltf::Buffer& buf = model.buffers[bv.buffer];
    size_t byteOffset = bv.byteOffset + acc.byteOffset;
    const float* data = reinterpret_cast<const float*>(buf.data.data() + byteOffset);
    out.resize(acc.count);
    if (acc.type == TINYGLTF_TYPE_VEC3) {
        for (size_t i = 0; i < acc.count; ++i) out[i] = glm::vec3(data[i*3], data[i*3+1], data[i*3+2]);
    } else {
        for (size_t i = 0; i < acc.count; ++i) out[i] = glm::vec3(data[i*4], data[i*4+1], data[i*4+2]);
    }
    return true;
}
static bool ReadVec2Accessor_impl(const tinygltf::Model& model, const tinygltf::Accessor& acc, std::vector<glm::vec2>& out) {
    if (acc.componentType != TINYGLTF_COMPONENT_TYPE_FLOAT) return false;
    if (acc.type != TINYGLTF_TYPE_VEC2) return false;
    const tinygltf::BufferView& bv = model.bufferViews[acc.bufferView];
    const tinygltf::Buffer& buf = model.buffers[bv.buffer];
    size_t byteOffset = bv.byteOffset + acc.byteOffset;
    const float* data = reinterpret_cast<const float*>(buf.data.data() + byteOffset);
    out.resize(acc.count);
    for (size_t i = 0; i < acc.count; ++i) out[i] = glm::vec2(data[i*2], data[i*2+1]);
    return true;
}
static bool ReadIndicesAccessor_impl(const tinygltf::Model& model, const tinygltf::Accessor& acc, std::vector<unsigned int>& out) {
    const tinygltf::BufferView& bv = model.bufferViews[acc.bufferView];
    const tinygltf::Buffer& buf = model.buffers[bv.buffer];
    size_t byteOffset = bv.byteOffset + acc.byteOffset;
    out.resize(acc.count);
    if (acc.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT) {
        const uint16_t* data = reinterpret_cast<const uint16_t*>(buf.data.data() + byteOffset);
        for (size_t i = 0; i < acc.count; ++i) out[i] = data[i];
    } else if (acc.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT) {
        const uint32_t* data = reinterpret_cast<const uint32_t*>(buf.data.data() + byteOffset);
        for (size_t i = 0; i < acc.count; ++i) out[i] = data[i];
    } else if (acc.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE) {
        const uint8_t* data = reinterpret_cast<const uint8_t*>(buf.data.data() + byteOffset);
        for (size_t i = 0; i < acc.count; ++i) out[i] = data[i];
    } else return false;
    return true;
}
static GLuint CreateGLTextureFromImage_impl(const tinygltf::Image& img) {
    if (img.width == 0 || img.height == 0 || img.image.empty()) return 0;
    GLenum format = GL_RGBA;
    if (img.component == 1) format = GL_RED;
    else if (img.component == 3) format = GL_RGB;
    else if (img.component == 4) format = GL_RGBA;
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, format, img.width, img.height, 0, format, GL_UNSIGNED_BYTE, img.image.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);
    return tex;
}

// ---------- loadGltfMeshes 实现 ----------
bool loadGltfMeshes(const std::string& path, std::vector<Mesh>& outMeshes) {
    tinygltf::TinyGLTF loader;
    tinygltf::Model model;
    std::string err, warn;
    bool ret = loader.LoadBinaryFromFile(&model, &err, &warn, path);
    if (!ret) ret = loader.LoadASCIIFromFile(&model, &err, &warn, path);
    if (!warn.empty()) std::cout << "WARN: " << warn << std::endl;
    if (!err.empty()) std::cerr << "ERR: " << err << std::endl;
    if (!ret) return false;

    outMeshes.clear();
    std::vector<GLuint> imageToTex(model.images.size(), 0);
    for (size_t i = 0; i < model.images.size(); ++i) imageToTex[i] = CreateGLTextureFromImage_impl(model.images[i]);

    for (const auto& mesh : model.meshes) {
        for (const auto& prim : mesh.primitives) {
            Mesh m;
            auto itPos = prim.attributes.find("POSITION"); if (itPos == prim.attributes.end()) continue;
            std::vector<glm::vec3> positions; if (!ReadVec3Accessor_impl(model, model.accessors[itPos->second], positions)) continue;

            std::vector<glm::vec3> normals; bool hasNormals = false;
            auto itNorm = prim.attributes.find("NORMAL");
            if (itNorm != prim.attributes.end()) hasNormals = ReadVec3Accessor_impl(model, model.accessors[itNorm->second], normals);

            std::vector<glm::vec3> colors; bool hasColors = false;
            auto itColor = prim.attributes.find("COLOR_0");
            if (itColor != prim.attributes.end()) hasColors = ReadColorAccessor_impl(model, model.accessors[itColor->second], colors);

            std::vector<glm::vec2> uvs; bool hasUVs = false;
            auto itUV = prim.attributes.find("TEXCOORD_0");
            if (itUV != prim.attributes.end()) hasUVs = ReadVec2Accessor_impl(model, model.accessors[itUV->second], uvs);

            glm::vec3 baseColor(0.8f);
            if (prim.material >= 0 && prim.material < (int)model.materials.size()) {
                const tinygltf::Material& mat = model.materials[prim.material];
                if (mat.pbrMetallicRoughness.baseColorFactor.size() >= 3)
                    baseColor = glm::vec3((float)mat.pbrMetallicRoughness.baseColorFactor[0],
                                          (float)mat.pbrMetallicRoughness.baseColorFactor[1],
                                          (float)mat.pbrMetallicRoughness.baseColorFactor[2]);
                if (mat.pbrMetallicRoughness.baseColorTexture.index >= 0) {
                    int texIndex = mat.pbrMetallicRoughness.baseColorTexture.index;
                    if (texIndex >= 0 && texIndex < (int)model.textures.size()) {
                        int src = model.textures[texIndex].source;
                        if (src >= 0 && src < (int)imageToTex.size() && imageToTex[src] != 0) { m.texture = imageToTex[src]; m.hasTexture = true; }
                    }
                }
            }

            if (prim.indices >= 0) {
                std::vector<unsigned int> indices;
                if (!ReadIndicesAccessor_impl(model, model.accessors[prim.indices], indices)) continue;
                for (size_t i = 0; i < indices.size(); ++i) {
                    unsigned int idx = indices[i]; if (idx >= positions.size()) continue;
                    Vertex v{};
                    v.pos = positions[idx];
                    v.normal = (hasNormals && idx < normals.size()) ? normals[idx] : glm::vec3(0.0f, 1.0f, 0.0f);
                    v.color = (hasColors && idx < colors.size()) ? colors[idx] : glm::vec3(1.0f);
                    v.uv = (hasUVs && idx < uvs.size()) ? uvs[idx] : glm::vec2(0.0f);
                    m.vertices.push_back(v);
                }
            } else {
                for (size_t i = 0; i < positions.size(); ++i) {
                    Vertex v{};
                    v.pos = positions[i];
                    v.normal = (hasNormals && i < normals.size()) ? normals[i] : glm::vec3(0.0f, 1.0f, 0.0f);
                    v.color = (hasColors && i < colors.size()) ? colors[i] : glm::vec3(1.0f);
                    v.uv = (hasUVs && i < uvs.size()) ? uvs[i] : glm::vec2(0.0f);
                    m.vertices.push_back(v);
                }
            }

            m.baseColor = baseColor;
            glGenVertexArrays(1, &m.VAO); glGenBuffers(1, &m.VBO);
            glBindVertexArray(m.VAO);
            glBindBuffer(GL_ARRAY_BUFFER, m.VBO);
            glBufferData(GL_ARRAY_BUFFER, m.vertices.size() * sizeof(Vertex), m.vertices.data(), GL_STATIC_DRAW);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, pos)); glEnableVertexAttribArray(0);
            glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, normal)); glEnableVertexAttribArray(1);
            glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, color)); glEnableVertexAttribArray(2);
            glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, uv)); glEnableVertexAttribArray(3);
            glBindVertexArray(0);

            outMeshes.push_back(m);
        }
    }
    return !outMeshes.empty();
}

// ---------- 渲染辅助：渲染一组 Mesh （设置 model, uAlpha, 材质） ----------
void renderMeshes(GLuint shader, const std::vector<Mesh>& meshes, const glm::mat4& model, float alpha) {
    glUniformMatrix4fv(glGetUniformLocation(shader, "model"), 1, GL_FALSE, glm::value_ptr(model));
    glUniform1f(glGetUniformLocation(shader, "uAlpha"), alpha);
    for (const auto& m : meshes) {
        if (m.hasTexture && m.texture != 0) {
            glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, m.texture);
            glUniform1i(glGetUniformLocation(shader, "uHasTexture"), 1);
        } else {
            glUniform1i(glGetUniformLocation(shader, "uHasTexture"), 0);
        }
        glUniform3fv(glGetUniformLocation(shader, "uBaseColor"), 1, glm::value_ptr(m.baseColor));
        glBindVertexArray(m.VAO);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(m.vertices.size()));
    }
}

// ---------- 键盘处理：支持放置与加载新模型（按 N） ----------
void processKeyboard(GLFWwindow* window, float deltaTime) {
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS) glfwSetWindowShouldClose(window, true);
    float camSpeed = 5.0f * deltaTime;
    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) cameraPos += cameraFront * camSpeed;
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) cameraPos -= cameraFront * camSpeed;
    glm::vec3 right = glm::normalize(glm::cross(cameraFront, cameraUp));
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) cameraPos -= right * camSpeed;
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) cameraPos += right * camSpeed;
    if (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS) cameraPos += cameraUp * camSpeed;
    if (glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS)
        cameraPos -= cameraUp * camSpeed;

    // 放置逻辑
    static bool enterPrev = false;
    if (isPlacing) {
        float moveSpeed = 3.0f * deltaTime;
        if (glfwGetKey(window, GLFW_KEY_UP) == GLFW_PRESS)    previewPos.z -= moveSpeed;
        if (glfwGetKey(window, GLFW_KEY_DOWN) == GLFW_PRESS)  previewPos.z += moveSpeed;
        if (glfwGetKey(window, GLFW_KEY_LEFT) == GLFW_PRESS)  previewPos.x -= moveSpeed;
        if (glfwGetKey(window, GLFW_KEY_RIGHT) == GLFW_PRESS) previewPos.x += moveSpeed;
        if (glfwGetKey(window, GLFW_KEY_PAGE_UP) == GLFW_PRESS)   previewPos.y += moveSpeed;
        if (glfwGetKey(window, GLFW_KEY_PAGE_DOWN) == GLFW_PRESS) previewPos.y -= moveSpeed;

        bool enterNow = (glfwGetKey(window, GLFW_KEY_ENTER) == GLFW_PRESS);
        if (enterNow && !enterPrev) {
            PlacedObject obj;
            obj.meshes = previewMeshes;
            obj.transform = glm::translate(glm::mat4(1.0f), previewPos);
            worldObjects.push_back(obj);
            isPlacing = false;
            std::cout << "Model Placed at: " << previewPos.x << ", " << previewPos.y << ", " << previewPos.z << std::endl;
        }
        enterPrev = enterNow;
    }

    // N 键触发加载（按下边沿）
    static bool nPressed = false;
    bool nNow = (glfwGetKey(window, GLFW_KEY_N) == GLFW_PRESS);
    if (nNow && !nPressed) {
        nPressed = true;
        std::string filename;
        std::cout << "Enter GLB filename (on Desktop): ";
        std::cin >> filename;
        std::string fullPath = "C:/Users/sense/Desktop/" + filename;
        std::vector<Mesh> newMeshes;
        if (loadGltfMeshes(fullPath, newMeshes)) {
            previewMeshes = newMeshes;
            previewPos = cameraPos + cameraFront * 3.0f;
            isPlacing = true;
            std::cout << "Loaded preview mesh: " << previewMeshes.size() << " meshes\n";
        } else {
            std::cerr << "Failed to load: " << fullPath << std::endl;
        }
    }
    if (!nNow) nPressed = false;
}

// ---------- main ----------
int main() {
    GLFWwindow* window = initWindow();
    if (!window) return -1;

    // 启用混合以支持透明预览
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    std::string modelPath = "C:/Users/sense/Desktop/model2.glb";
#if HAS_STD_FILESYSTEM
    if (!std::filesystem::exists(modelPath)) {
        std::cerr << "File not found: " << modelPath << std::endl;
        modelPath = "model.glb";
    }
#endif

    // 初始场景加载（如果有）
    std::vector<Mesh> initialMeshes;
    if (loadGltfMeshes(modelPath, initialMeshes)) {
        PlacedObject startScene;
        startScene.meshes = initialMeshes;
        startScene.transform = glm::mat4(1.0f);
        worldObjects.push_back(startScene);
        std::cout << "Loaded initial meshes: " << initialMeshes.size() << std::endl;
    }

    GLuint shaderProgram = createShaderProgram(vertexShaderSource, fragmentShaderSource);
    GLuint depthProgram = createShaderProgram(depthVertexSrc, depthFragmentSrc);
    GLuint skyProgram = createShaderProgram(skyVertexSrc, skyFragmentSrc);

    // 全屏三角 (sky)
    float quadVerts[] = { -1.0f, -1.0f, 3.0f, -1.0f, -1.0f, 3.0f };
    GLuint quadVAO, quadVBO;
    glGenVertexArrays(1, &quadVAO); glGenBuffers(1, &quadVBO);
    glBindVertexArray(quadVAO); glBindBuffer(GL_ARRAY_BUFFER, quadVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quadVerts), quadVerts, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    // depth map FBO
    GLuint depthMapFBO, depthMap;
    glGenFramebuffers(1, &depthMapFBO);
    glGenTextures(1, &depthMap);
    glBindTexture(GL_TEXTURE_2D, depthMap);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT, SHADOW_WIDTH, SHADOW_HEIGHT, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    float borderColor[] = { 1.0f,1.0f,1.0f,1.0f };
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, borderColor);
    glBindFramebuffer(GL_FRAMEBUFFER, depthMapFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depthMap, 0);
    glDrawBuffer(GL_NONE); glReadBuffer(GL_NONE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    // noise 3D
    GLuint noiseTex = Create3DNoiseTexture(32);

    // shader uniforms
    glUseProgram(shaderProgram);
    glUniform1i(glGetUniformLocation(shaderProgram, "baseColorTex"), 0);
    glUniform1i(glGetUniformLocation(shaderProgram, "depthMap"), 1);
    glUniform1i(glGetUniformLocation(shaderProgram, "noiseTex"), 2);
    glUniform1f(glGetUniformLocation(shaderProgram, "specularPower"), 32.0f);
    glUniform2f(glGetUniformLocation(shaderProgram, "shadowTexelSize"), 1.0f / SHADOW_WIDTH, 1.0f / SHADOW_HEIGHT);

    float lastFrameTime = 0.0f;
    float dayCycleTime = 0.0f;
    const float dayDuration = 60.0f;

    // 云参数
    float cloudAltitude = 1.0f, cloudThickness = 2.0f, cloudDensity = 2.0f, cloudScale = 0.5f, cloudSpeed = 1.0f;

    std::cout << "Controls:\n [N] - Load New Model (desktop filename)\n [Arrows/PgUp/PgDn] - Move preview\n [Enter] - Confirm placement\n Camera: W/A/S/D, Space, Shift\n";

    while (!glfwWindowShouldClose(window)) {
        float currentFrame = static_cast<float>(glfwGetTime());
        float deltaTime = currentFrame - lastFrameTime;
        lastFrameTime = currentFrame;

        processKeyboard(window, deltaTime);

        dayCycleTime += deltaTime;
        float dayProgress = fmod(dayCycleTime, dayDuration) / dayDuration;
        float angle = dayProgress * glm::two_pi<float>() - glm::half_pi<float>();
        glm::vec3 sunDir = glm::normalize(glm::vec3(cos(angle), sin(angle), 0.2f));
        glm::vec3 lightDir = -sunDir;
        float sunHeight = glm::clamp(sunDir.y, 0.0f, 1.0f);
        glm::vec3 sunColor = glm::mix(glm::vec3(1.0f, 0.4f, 0.2f), glm::vec3(1.0f, 0.9f, 0.8f), sqrt(sunHeight));
        float ambientFactor = 0.1f + 0.3f * sunHeight;

        // depth pass: 渲染所有已放置物体到深度图
        glm::mat4 lightProjection = glm::ortho(-20.0f, 20.0f, -20.0f, 20.0f, 1.0f, 50.0f);
        glm::vec3 lightPos = sunDir * 20.0f;
        glm::mat4 lightView = glm::lookAt(lightPos, glm::vec3(0.0f), glm::vec3(0.0f,1.0f,0.0f));
        glm::mat4 lightSpaceMatrix = lightProjection * lightView;

        glViewport(0, 0, SHADOW_WIDTH, SHADOW_HEIGHT);
        glBindFramebuffer(GL_FRAMEBUFFER, depthMapFBO);
        glClear(GL_DEPTH_BUFFER_BIT);
        glUseProgram(depthProgram);
        glUniformMatrix4fv(glGetUniformLocation(depthProgram, "lightSpace"), 1, GL_FALSE, glm::value_ptr(lightSpaceMatrix));
        for (const auto& obj : worldObjects) {
            glUniformMatrix4fv(glGetUniformLocation(depthProgram, "model"), 1, GL_FALSE, glm::value_ptr(obj.transform));
            for (const auto& m : obj.meshes) {
                glBindVertexArray(m.VAO);
                glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(m.vertices.size()));
            }
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);

        // render pass
        glViewport(0, 0, SCR_WIDTH, SCR_HEIGHT);
        glClearColor(0.1f,0.1f,0.1f,1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // sky
        glDepthMask(GL_FALSE);
        glUseProgram(skyProgram);
        glUniform3fv(glGetUniformLocation(skyProgram, "uSunDir"), 1, glm::value_ptr(sunDir));
        glBindVertexArray(quadVAO);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glDepthMask(GL_TRUE);

        // scene
        glUseProgram(shaderProgram);
        glm::mat4 projection = glm::perspective(glm::radians(45.0f), (float)SCR_WIDTH / (float)SCR_HEIGHT, 0.1f, 100.0f);
        glm::mat4 view = glm::lookAt(cameraPos, cameraPos + cameraFront, cameraUp);
        glUniformMatrix4fv(glGetUniformLocation(shaderProgram, "projection"), 1, GL_FALSE, glm::value_ptr(projection));
        glUniformMatrix4fv(glGetUniformLocation(shaderProgram, "view"), 1, GL_FALSE, glm::value_ptr(view));
        glUniformMatrix4fv(glGetUniformLocation(shaderProgram, "lightSpace"), 1, GL_FALSE, glm::value_ptr(lightSpaceMatrix));
        glUniform3fv(glGetUniformLocation(shaderProgram, "lightDir"), 1, glm::value_ptr(lightDir));
        glUniform3fv(glGetUniformLocation(shaderProgram, "viewPos"), 1, glm::value_ptr(cameraPos));
        glUniform1f(glGetUniformLocation(shaderProgram, "ambientFactor"), ambientFactor);
        glUniform1f(glGetUniformLocation(shaderProgram, "uTime"), currentFrame);
        glUniform1f(glGetUniformLocation(shaderProgram, "pcfRadius"), 1.0f);

        // cloud uniforms
        glUniform1f(glGetUniformLocation(shaderProgram, "uCloudAltitude"), cloudAltitude);
        glUniform1f(glGetUniformLocation(shaderProgram, "uCloudThickness"), cloudThickness);
        glUniform1f(glGetUniformLocation(shaderProgram, "uCloudDensity"), cloudDensity);
        glUniform1f(glGetUniformLocation(shaderProgram, "uCloudScale"), cloudScale);
        glUniform1f(glGetUniformLocation(shaderProgram, "uCloudSpeed"), cloudSpeed);

        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, depthMap);
        glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_3D, noiseTex);

        // A. 渲染已放置物体 (alpha = 1.0)
        for (const auto& obj : worldObjects) {
            renderMeshes(shaderProgram, obj.meshes, obj.transform, 1.0f);
        }

        // B. 渲染预览物体 (alpha = previewAlpha)
        if (isPlacing && !previewMeshes.empty()) {
            glm::mat4 previewModel = glm::translate(glm::mat4(1.0f), previewPos);
            renderMeshes(shaderProgram, previewMeshes, previewModel, previewAlpha);
        }

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    // cleanup omitted for brevity
    glfwTerminate();
    return 0;
}
