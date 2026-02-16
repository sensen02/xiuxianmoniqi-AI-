#define _CRT_SECURE_NO_WARNINGS
#define GLM_ENABLE_EXPERIMENTAL
#define NOMINMAX                // 解决 min/max 宏冲突
#define WIN32_LEAN_AND_MEAN     // 减少 windows.h 冲突
#define STB_IMAGE_IMPLEMENTATION
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#ifdef APIENTRY
#undef APIENTRY                 // 解决 APIENTRY 宏重定义
#endif
#include <nlohmann/json.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <iostream>
#include <vector>
#include <string>
#include <random>
#include <cmath>
#include <fstream>
#include <thread>
#include <chrono>
#include <curl/curl.h>
// Assimp
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>
#include <unordered_map>

//自定义头文件
#include "common.h"
#include "jpg.h"
#include "deepseek.h"
#include "terrain.h"
#include "player.h"
#include "attack.h"
#include "tripoAI.h"
#include "vegetation.h"
#include "editor.h" // 新增
// stb_image
#include "stb_image.h" 


 //1. 结构体定义 (必须放在最前面)
// 全局常量
const float DAY_LENGTH = 800.0f; // 5 分钟 = 300 秒
const unsigned int SHADOW_WIDTH = 1024;
const unsigned int SHADOW_HEIGHT = 1024;
const unsigned int SCR_WIDTH = 1280;
const unsigned int SCR_HEIGHT = 720;
const std::string TRIPO_API_KEY = "tsk_1Zk9rZOOYz0o23z2lSMP2HtZ2hQd0UYB4XhbG0GX_di";
const std::string DeepSeek_API_KEY = "sk-7014133e2a294982b280b898940b2883";

//全局变量
GLuint prog = 0; // 全局可访问
glm::vec3 sunPos;    // 太阳位置
glm::vec3 sunColor;  // 光照颜色
unsigned int simpleShader = 0;
float currentTime = 0.0f;
glm::vec3 lightDir = glm::normalize(glm::vec3(-0.5f, -1.0f, -0.3f));
GLuint cloudProg, cloudVAO;
double model_size;
float lastFrame = 0.0f;
std::string model_name;
glm::vec3 cameraPos = glm::vec3(0.0f, 50.0f, 100.0f);
glm::vec3 cameraFront = glm::vec3(0.0f, 0.0f, -1.0f);
glm::vec3 cameraUp = glm::vec3(0.0f, 1.0f, 0.0f);

// 2. 辅助函数实现
bool loadModel(const std::string& path, std::vector<Mesh>& outMeshes, glm::vec3& outMin, glm::vec3& outMax);
float lastX = SCR_WIDTH / 2.0f;
float lastY = SCR_HEIGHT / 2.0f;
bool firstMouse = true;
Player player(glm::vec3(0.0f, 0.5f, 0.0f));


size_t downloadWriteCallback(void* ptr, size_t size, size_t nmemb, FILE* stream) {
	return fwrite(ptr, size, nmemb, stream);
}

bool downloadFile(const std::string& url, const std::string& outPath) {
	CURL* curl = curl_easy_init();
	if (!curl) return false;
	FILE* fp = fopen(outPath.c_str(), "wb");
	if (!fp) { curl_easy_cleanup(curl); return false; }
	curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
	curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, downloadWriteCallback);
	curl_easy_setopt(curl, CURLOPT_WRITEDATA, fp);
	curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
	CURLcode res = curl_easy_perform(curl);
	fclose(fp);
	curl_easy_cleanup(curl);
	return (res == CURLE_OK);
}

bool CheckCollision(glm::vec3 pMin, glm::vec3 pMax, glm::vec3 oMin, glm::vec3 oMax) {
	return (pMin.x <= oMax.x && pMax.x >= oMin.x) &&
		(pMin.y <= oMax.y && pMax.y >= oMin.y) &&
		(pMin.z <= oMax.z && pMax.z >= oMin.z);
}
GLuint loadTextureFromFile(const std::string& path) {
	stbi_set_flip_vertically_on_load(true);

	int width, height, nrChannels;
	// 在 loadTextureFromFile 函数内修改
	unsigned char* data = stbi_load(path.c_str(), &width, &height, &nrChannels, 0);
	if (!data) {
		// ★★★ 新增下面这两行 ★★★
		std::cerr << "Failed to load texture: " << path << std::endl;
		std::cerr << "Reason: " << stbi_failure_reason() << std::endl; // <--- 这里会告诉你真相
		return 0;
	}

	GLuint textureID;
	glGenTextures(1, &textureID);
	glBindTexture(GL_TEXTURE_2D, textureID);

	GLenum format = GL_RGB;
	if (nrChannels == 1) format = GL_RED;
	else if (nrChannels == 3) format = GL_RGB;
	else if (nrChannels == 4) format = GL_RGBA;

	glTexImage2D(GL_TEXTURE_2D, 0, format, width, height, 0, format, GL_UNSIGNED_BYTE, data);
	glGenerateMipmap(GL_TEXTURE_2D);

	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

	stbi_image_free(data);
	return textureID;
}

// 专门针对玩家和世界物体的检测
bool isPlayerColliding(glm::vec3 nextPos, const std::vector<PlacedObject>& objects) {
	float pSize = 0.5f;
	glm::vec3 pMin = nextPos - glm::vec3(pSize, 0.0f, pSize);
	glm::vec3 pMax = nextPos + glm::vec3(pSize, 1.8f, pSize);
	for (const auto& obj : objects) {
		glm::vec3 oMin, oMax;
		obj.getTransformedAABB(oMin, oMax);
		glm::vec3 realMin = glm::min(oMin, oMax);
		glm::vec3 realMax = glm::max(oMin, oMax);
		if ((pMin.x <= realMax.x && pMax.x >= realMin.x) &&
			(pMin.y <= realMax.y && pMax.y >= realMin.y) &&
			(pMin.z <= realMax.z && pMax.z >= realMin.z)) return true;
	}
	return false;
}


GLuint loadTextureFromAssimp(const aiTexture* embeddedTexture) {
	if (!embeddedTexture) return 0;
	stbi_set_flip_vertically_on_load(false);

	GLuint textureID;
	glGenTextures(1, &textureID);
	glBindTexture(GL_TEXTURE_2D, textureID);

	int width, height, nrComponents;
	unsigned char* data = nullptr;
	if (embeddedTexture->mHeight == 0) { // 压缩格式
		data = stbi_load_from_memory(reinterpret_cast<unsigned char*>(embeddedTexture->pcData),
			embeddedTexture->mWidth, &width, &height, &nrComponents, 4);
	}
	else { // 非压缩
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

bool loadModel(const std::string& path, std::vector<Mesh>& outMeshes, glm::vec3& outMin, glm::vec3& outMax) {
	std::unordered_map<std::string, int> boneMapping;
	std::vector<glm::mat4> boneOffsets;

	Assimp::Importer importer;
	const aiScene* scene = importer.ReadFile(path,
		aiProcess_Triangulate |
		aiProcess_FlipUVs |
		aiProcess_GenSmoothNormals);


	if (!scene || scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE || !scene->mRootNode) {
		std::cerr << "Assimp Error: " << importer.GetErrorString() << std::endl;
		return false;
	}

	outMin = glm::vec3(FLT_MAX);
	outMax = glm::vec3(-FLT_MAX);
	outMeshes.clear();

	// --- 第一步：计算整个场景的包围盒 (遍历网格 mNumMeshes) ---
	for (unsigned int i = 0; i < scene->mNumMeshes; i++) {
		aiMesh* paiMesh = scene->mMeshes[i];
		for (unsigned int j = 0; j < paiMesh->mNumVertices; j++) {
			glm::vec3 v(paiMesh->mVertices[j].x, paiMesh->mVertices[j].y, paiMesh->mVertices[j].z);
			outMin = glm::min(outMin, v);
			outMax = glm::max(outMax, v);
		}
	}

	// --- 第二步：加载所有材质的纹理 (遍历材质 mNumMaterials) ---
	std::vector<GLuint> textures(scene->mNumMaterials, 0);
	for (unsigned int i = 0; i < scene->mNumMaterials; i++) {
		aiString str;
		if (scene->mMaterials[i]->GetTexture(aiTextureType_DIFFUSE, 0, &str) == AI_SUCCESS) {
			const aiTexture* embeddedTex = scene->GetEmbeddedTexture(str.C_Str());
			if (embeddedTex) {
				textures[i] = loadTextureFromAssimp(embeddedTex);
			}
		}
	}

	// --- 第三步：构建渲染用的 Mesh 对象 (遍历网格 mNumMeshes) ---
	for (unsigned int i = 0; i < scene->mNumMeshes; i++) {
		aiMesh* paiMesh = scene->mMeshes[i];
		Mesh m;
		m.baseColor = glm::vec3(1.0f);

		// 遍历顶点并填充顶点数据
		for (unsigned int j = 0; j < paiMesh->mNumVertices; j++) {
			Vertex v;
			v.pos = glm::vec3(paiMesh->mVertices[j].x, paiMesh->mVertices[j].y, paiMesh->mVertices[j].z);
			v.normal = paiMesh->HasNormals() ?
				glm::vec3(paiMesh->mNormals[j].x, paiMesh->mNormals[j].y, paiMesh->mNormals[j].z) : glm::vec3(0.0f);
			v.uv = paiMesh->HasTextureCoords(0) ?
				glm::vec2(paiMesh->mTextureCoords[0][j].x, paiMesh->mTextureCoords[0][j].y) : glm::vec2(0.0f);
			v.color = paiMesh->HasVertexColors(0) ?
				glm::vec3(paiMesh->mColors[0][j].r, paiMesh->mColors[0][j].g, paiMesh->mColors[0][j].b) : glm::vec3(1.0f);

			// 初始化骨骼数据
			for (int i = 0; i < MAX_BONE_INFLUENCE; i++) {
				v.m_BoneIDs[i] = -1;
				v.m_Weights[i] = 0.0f;
			}

			m.vertices.push_back(v);
		}

		// === 骨骼数据处理 ===
		for (unsigned int b = 0; b < paiMesh->mNumBones; b++) {
			aiBone* aiBone = paiMesh->mBones[b];
			std::string boneName = aiBone->mName.C_Str();

			int boneIndex;
			if (boneMapping.count(boneName) == 0) {
				boneIndex = (int)boneMapping.size();
				boneMapping[boneName] = boneIndex;

				// 使用转置矩阵来获取骨骼偏移
				glm::mat4 offset = glm::transpose(glm::make_mat4(&aiBone->mOffsetMatrix.a1));
				boneOffsets.push_back(offset);
			}
			else {
				boneIndex = boneMapping[boneName];
			}

			// 权重写入顶点
			for (unsigned int w = 0; w < aiBone->mNumWeights; w++) {
				aiVertexWeight vw = aiBone->mWeights[w];
				int vertexID = vw.mVertexId;
				float weight = vw.mWeight;

				// 获取影响该顶点的权重并填入到 boneIDs 和 weights 数组
				Vertex& v = m.vertices[vertexID];
				for (int i = 0; i < MAX_BONE_INFLUENCE; i++) {
					if (v.m_BoneIDs[i] == -1) {
						v.m_BoneIDs[i] = boneIndex;
						v.m_Weights[i] = weight;
						break;
					}
				}
			}
		}
		// 处理索引数据（将所有面转为连续三角形）
		std::vector<Vertex> triangleVertices;
		for (unsigned int j = 0; j < paiMesh->mNumFaces; j++) {
			aiFace& face = paiMesh->mFaces[j];
			for (unsigned int k = 0; k < face.mNumIndices; k++) {
				triangleVertices.push_back(m.vertices[face.mIndices[k]]);
			}
		}
		m.vertices = triangleVertices;

		// 绑定材质对应的纹理
		m.texture = textures[paiMesh->mMaterialIndex];
		m.hasTexture = (m.texture != 0);

		// 上传到 GPU (VAO/VBO)
		glGenVertexArrays(1, &m.VAO);
		glGenBuffers(1, &m.VBO);
		glBindVertexArray(m.VAO);
		glBindBuffer(GL_ARRAY_BUFFER, m.VBO);
		glBufferData(GL_ARRAY_BUFFER, m.vertices.size() * sizeof(Vertex), m.vertices.data(), GL_STATIC_DRAW);

		// 顶点属性指针 (pos, normal, uv, color)
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)0);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)sizeof(glm::vec3));
		glEnableVertexAttribArray(1);
		glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)(2 * sizeof(glm::vec3)));
		glEnableVertexAttribArray(2);
		glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)(3 * sizeof(glm::vec3)));
		glEnableVertexAttribArray(3);
		glVertexAttribIPointer(4, 4, GL_INT, sizeof(Vertex), (void*)offsetof(Vertex, m_BoneIDs));
		glEnableVertexAttribArray(4);
		glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, m_Weights));
		glEnableVertexAttribArray(5);

		outMeshes.push_back(m);
	}


	return true;
}

// 3. 渲染与相机逻辑
// 放置系统
std::vector<PlacedObject> worldObjects;
std::vector<Mesh> previewMeshes;
glm::vec3 previewPos = glm::vec3(0.0f);
bool isPlacing = false;
float previewAlpha = 0.5f;

void mouse_callback(GLFWwindow* window, double xposIn, double yposIn) {
	float xpos = (float)xposIn, ypos = (float)yposIn;
	if (firstMouse) { lastX = xpos; lastY = ypos; firstMouse = false; }
	float xoffset = (xpos - lastX) * 0.1f;
	float yoffset = (lastY - ypos) * 0.1f;
	lastX = xpos; lastY = ypos;

	player.yaw += xoffset;
	player.pitch += yoffset;

	if (player.pitch > 89.0f) player.pitch = 89.0f;
	if (player.pitch < -89.0f) player.pitch = -89.0f;
}

// 优化后的 renderMeshes
void renderMeshes(GLuint shader, const std::vector<Mesh>& meshes, const glm::mat4& model, float alpha) {
	glUseProgram(shader);

	// 缓存位置
	static GLuint lastShader = 0;
	static GLint mLoc, hLoc, bLoc, aLoc;
	if (shader != lastShader) {
		mLoc = glGetUniformLocation(shader, "model");
		hLoc = glGetUniformLocation(shader, "uHasTexture");
		bLoc = glGetUniformLocation(shader, "uBaseColor");
		aLoc = glGetUniformLocation(shader, "uAlpha");
		lastShader = shader;
	}

	glUniformMatrix4fv(mLoc, 1, GL_FALSE, glm::value_ptr(model));
	glUniform1f(aLoc, alpha);

	for (const auto& m : meshes) {
		glUniform1i(hLoc, m.hasTexture ? 1 : 0);
		glUniform3fv(bLoc, 1, glm::value_ptr(m.baseColor));

		if (m.hasTexture) {
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, m.texture);
		}
		glBindVertexArray(m.VAO);
		glDrawArrays(GL_TRIANGLES, 0, (GLsizei)m.vertices.size());
	}
}
void processKeyboard(GLFWwindow* window, float deltaTime, Terrain& terrain, std::vector<PlacedObject>& objects) {
	if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
		glfwSetWindowShouldClose(window, true);

	player.handleInput(window, deltaTime, terrain, objects);

	static bool nPressed = false;
	if (glfwGetKey(window, GLFW_KEY_N) == GLFW_PRESS && !nPressed) {
		nPressed = true;
		glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
		std::cout << "\n1: Local | 2: AI\nChoice: ";
		int choice; std::cin >> choice;

		std::string path = "";
		if (choice == 1) {
			std::string fn; std::cin >> fn;
			path = "C:/Users/sense/Desktop/" + fn;
		}
		else if (choice == 2) {
			std::string prompt;
			std::cout << "输入 AI 生成描述: ";
			std::cin.ignore();
			std::getline(std::cin, prompt);

			std::string size_index_str = deepseek_chat(DeepSeek_API_KEY,
				prompt + " 根据用户需要的模型返回名称+缩放参数,确保返回的值和真实比例对应,实例:人物:1.00,实例2:山峰:300.0 只能返回缩放参数, 其余不要");

			size_t colon = size_index_str.find(':');
			if (colon != std::string::npos) {
				std::string val_str = size_index_str.substr(colon + 1);
				try { model_size = std::stod(val_str); }
				catch (...) { std::cout << "DeepSeek 返回值异常" << std::endl; }
			}

			std::string taskId = tripo_submit_system(TRIPO_API_KEY, prompt);
			if (taskId != "error" && !taskId.empty()) {
				bool success = false;
				for (int i = 0; i < 100; i++) {
					std::this_thread::sleep_for(std::chrono::seconds(3));
					std::string res = tripo_status_system(TRIPO_API_KEY, taskId);
					if (res.empty()) continue;

					try {
						auto j = nlohmann::json::parse(res);
						if (j.contains("data") && !j["data"].is_null()) {
							std::string status = j["data"].value("status", "unknown");
							if (status == "success") {
								if (j["data"].contains("result") && j["data"]["result"].contains("pbr_model")) {
									std::string downloadUrl = j["data"]["result"]["pbr_model"].value("url", "");
									if (!downloadUrl.empty()) {
										path = "./ai.glb";
										if (downloadFile(downloadUrl, path)) {
											std::cout << "[Success] 模型已保存" << std::endl;
											success = true;
										}
									}
								}
								break;
							}
							else if (status == "failed") {
								std::cout << "[Error] AI 生成失败" << std::endl;
								break;
							}
						}
					}
					catch (const std::exception& e) {
						std::cout << "[Exception] 解析错误: " << e.what() << std::endl;
					}
				}
			}
		}

		if (!path.empty()) {
			glm::vec3 minBound, maxBound;
			if (loadModel(path, previewMeshes, minBound, maxBound)) {
				previewPos = cameraPos + cameraFront * 3.0f;
				isPlacing = true;
			}
		}

		glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
	}

	if (glfwGetKey(window, GLFW_KEY_N) == GLFW_RELEASE)
		nPressed = false;
}

// 4. 着色器源码与主循环

const char* uiVertexShader = R"(#version 330 core
layout (location = 0) in vec2 aPos;
layout (location = 1) in vec2 aTexCoords;
uniform mat4 uModel;
uniform mat4 uProjection;
out vec2 TexCoords;
void main() {
    TexCoords = aTexCoords;
    gl_Position = uProjection * uModel * vec4(aPos, 0.0, 1.0);
})";

const char* uiFragmentShader = R"(#version 330 core
out vec4 FragColor;
in vec2 TexCoords;
uniform sampler2D image;
void main() {
    FragColor = texture(image, TexCoords);
})";

const char* vertexShaderSource = R"(#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aColor;
layout(location = 3) in vec2 aUV;
layout(location = 4) in ivec4 boneIds;
layout(location = 5) in vec4 weights;

uniform mat4 finalBonesMatrices[150];
uniform bool uIsAnimated;
uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;
uniform mat4 lightSpace;

out vec3 Normal;
out vec3 FragPos;
out vec3 Color;
out vec2 UV;
out vec4 FragPosLightSpace;

void main() {
    vec4 totalPosition = vec4(0.0);
    if(uIsAnimated) {
        for(int i = 0 ; i < 4 ; i++) {
            if(boneIds[i] == -1) continue;
            if(boneIds[i] >= 150) break;
            vec4 localPosition = finalBonesMatrices[boneIds[i]] * vec4(aPos, 1.0);
            totalPosition += localPosition * weights[i];
        }
        // 如果权重和为0，防止模型消失
        if(totalPosition.w < 0.01) totalPosition = vec4(aPos, 1.0);
    } else {
        totalPosition = vec4(aPos, 1.0);
    }
    
    FragPos = vec3(model * totalPosition);
    Normal = mat3(transpose(inverse(model))) * aNormal;
    Color = aColor;
    UV = aUV;
    FragPosLightSpace = lightSpace * vec4(FragPos, 1.0);
    gl_Position = projection * view * vec4(FragPos, 1.0);
})";

const char* fragmentShaderSource = R"(#version 330 core
in vec3 Normal;
in vec3 FragPos;
in vec3 Color;
in vec2 UV;
in vec4 FragPosLightSpace;

uniform bool uIsGlow;
uniform vec3 lightDir;
uniform sampler2D shadowMap;
uniform int uHasTexture;
uniform vec3 uBaseColor;
uniform float uAlpha;
uniform float time;
uniform bool uIsTerrain; // <--- 新增：区分地形和普通物体
uniform sampler2D baseColorTex; 
uniform sampler2D grassMap;     
uniform sampler2D rockMap;      
uniform sampler2D snowMap;      
uniform vec3 cameraPos;
uniform vec3 uLightColor; // 阳光颜色

out vec4 FragColor;

float hash(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453123);
}

float noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i + vec2(0,0)), hash(i + vec2(1,0)), u.x),
               mix(hash(i + vec2(0,1)), hash(i + vec2(1,1)), u.x), u.y);
}

float fbm(vec2 p) {
    float v = 0.0; float a = 0.5;
    for (int i = 0; i < 5; i++) {
        v += a * noise(p);
        p *= 2.0; a *= 0.5;
    }
    return v;
}

float ShadowCalculation(vec4 fragPosLightSpace)
{
    vec3 projCoords = fragPosLightSpace.xyz / fragPosLightSpace.w;
    projCoords = projCoords * 0.5 + 0.5;
    if(projCoords.z > 1.0) return 0.0;

    // 不做任何距离优化，固定 texel
    vec2 texelSize = 1.0 / textureSize(shadowMap, 0);
    float shadow = 0.0;
    for(int x=-1; x<=1; ++x)
    {
        for(int y=-1; y<=1; ++y)
        {
            float pcfDepth = texture(shadowMap, projCoords.xy + vec2(x,y)*texelSize).r;
            shadow += (projCoords.z - 0.0005) > pcfDepth ? 1.0 : 0.0;
        }
    }
    return shadow / 9.0;
}

void main() {
    vec3 base;
   if(uHasTexture == 1) {
        vec3 satellite = texture(baseColorTex, UV).rgb;

        // 只有当地形模式开启时，才进行草地/岩石混合
        if (uIsTerrain) { 
            vec2 detailUV = UV * 25000.0; 
            vec3 dGrass = texture(grassMap, detailUV).rgb;
            vec3 dRock  = texture(rockMap, detailUV).rgb;
            vec3 dSnow  = texture(snowMap, detailUV).rgb;

            float brightness = (satellite.r + satellite.g + satellite.b) / 3.0;
            float greenness = satellite.g - (satellite.r + satellite.b) * 0.5;
            float snowWeight  = smoothstep(0.7, 0.9, brightness);
            float grassWeight = smoothstep(0.02, 0.15, greenness);
            float rockWeight  = clamp(1.0 - snowWeight - grassWeight, 0.0, 1.0);
            vec3 combinedDetail = dGrass * grassWeight + dRock * rockWeight + dSnow * snowWeight;

            float dist = length(FragPos - cameraPos);
            float detailAlpha = smoothstep(1500.0, 200.0, dist); 
            base = mix(satellite, satellite * combinedDetail * 2.0, detailAlpha);
        } else {
            // 普通物体（玩家、AI模型）：直接显示原本的贴图颜色
            base = satellite; 
        }
    } else {
        base = uBaseColor * Color;
    }

    if (uIsGlow) {
        FragColor = vec4(base, uAlpha);
        return;
    }

    vec3 norm = normalize(Normal);
    vec3 L = normalize(-lightDir);
    float shadow = ShadowCalculation(FragPosLightSpace);
    float shadowFactor = 1.0 - (shadow * 0.5); // 降低阴影遮挡比例，使其更透亮

    // 计算环境补光（Ambient）
    float upFactor = dot(norm, vec3(0,1,0)) * 0.5 + 0.5;
    vec3 skyAmbient = vec3(0.5, 0.6, 0.8) * 0.3 * upFactor;    // 顶部蓝光
    vec3 groundAmbient = vec3(0.4, 0.3, 0.2) * 0.1 * (1.0 - upFactor); // 底部黄光
    vec3 ambient = (skyAmbient + groundAmbient + 0.25) * base;

    // 漫反射叠加阳光颜色
    float diff = max(dot(norm, L), 0.0);
    vec3 diffuse = diff * shadowFactor * base * uLightColor;

    FragColor = vec4(ambient + diffuse, uAlpha);
}
)";

// 云的顶点着色器 (全屏矩形或巨型平面)
const char* cloudVertexShader = R"(#version 330 core
layout (location = 0) in vec3 aPos;
uniform mat4 view;
uniform mat4 projection;
out vec3 WorldPos;
void main() {
    mat4 invProj = inverse(projection);
    mat4 invView = inverse(view);
    // 将 Z 设为 1.0，使其位于远平面
    vec4 clipPos = vec4(aPos.x, aPos.y, 1.0, 1.0); 
    vec4 viewPos = invProj * clipPos;
    viewPos /= viewPos.w;
    WorldPos = (invView * viewPos).xyz;
    gl_Position = clipPos; 
})";

// 阴影顶点着色器：必须处理骨骼动画，否则玩家阴影会乱跳
const char* shadowVS = R"(#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 4) in ivec4 boneIds; 
layout (location = 5) in vec4 weights;  

uniform mat4 lightSpaceMatrix;
uniform mat4 model;
uniform mat4 finalBonesMatrices[150];
uniform bool uIsAnimated;

void main() {
    vec4 totalPosition = vec4(0.0);
    if(uIsAnimated) {
        for(int i = 0 ; i < 4 ; i++) {
            if(boneIds[i] >= 0 && boneIds[i] < 150) {
                totalPosition += (finalBonesMatrices[boneIds[i]] * vec4(aPos, 1.0)) * weights[i];
            }
        }
        if(totalPosition.w < 0.01) totalPosition = vec4(aPos, 1.0);
    } else {
        totalPosition = vec4(aPos, 1.0);
    }
    gl_Position = lightSpaceMatrix * model * totalPosition;
})";

const char* shadowFS = R"(#version 330 core
void main() {
    // 深度值会自动写入
})";

const char* cloudFragmentShader = R"(#version 330 core
out vec4 FragColor;
in vec3 WorldPos;
uniform vec3 cameraPos;
uniform vec3 lightDir; 
uniform float time;


// 噪声函数保持不变
float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453123); }
float noise(vec2 p) {
    vec2 i = floor(p); vec2 f = fract(p);
    vec2 u = f*f*(3.0-2.0*f);
    return mix(mix(hash(i + vec2(0,0)), hash(i + vec2(1,0)), u.x),
               mix(hash(i + vec2(0,1)), hash(i + vec2(1,1)), u.x), u.y);
}
float fbm(vec2 p) {
    float v = 0.0; float a = 0.5;
    for (int i = 0; i < 5; i++) {
        v += a * noise(p + time * 0.05);
        p *= 2.0; a *= 0.5;
    }
    return v;
}

void main() {
    vec3 rayOri = cameraPos;
    vec3 rayDir = normalize(WorldPos - cameraPos);
    vec3 sunDir = normalize(-lightDir);

    // --- 1. 天空背景渐变 ---
    float skyHeight = max(rayDir.y, 0.0);
    vec3 daySky = mix(vec3(0.5, 0.7, 0.9), vec3(0.1, 0.4, 0.8), skyHeight);
    vec3 sunsetSky = mix(vec3(1.0, 0.4, 0.2), vec3(0.1, 0.1, 0.2), skyHeight);
    vec3 nightSky = vec3(0.02, 0.02, 0.05);
    
    float sunY = sunDir.y;
    vec3 skyCol = mix(sunsetSky, daySky, smoothstep(-0.1, 0.3, sunY));
    skyCol = mix(nightSky, skyCol, smoothstep(-0.3, 0.0, sunY));

    // --- 2. 太阳绘制 ---
    float cosTheta = dot(rayDir, sunDir);
    float sunDisk = smoothstep(0.998, 0.999, cosTheta);
    float sunGlow = pow(max(cosTheta, 0.0), 64.0) * 0.8;
    vec3 sunColor = vec3(1.0, 0.9, 0.7) * sunDisk * 5.0 + vec3(1.0, 0.6, 0.3) * sunGlow;
    sunColor *= smoothstep(-0.1, 0.1, sunY);

    // --- 3. 绘制云层 (核心修改区) ---
    float transmittance = 1.0; // 透光率，1.0 是全透明
    vec3 cloudColor = vec3(0.0);
    float minY = 60.0; float maxY = 110.0; // 稍微抬高云层高度

    if (rayDir.y > 0.01) {
        float t1 = (minY - rayOri.y) / rayDir.y;
        float t2 = (maxY - rayOri.y) / rayDir.y;
        float tStart = max(0.0, min(t1, t2));
        float tEnd = max(0.0, max(t1, t2));

        if (tEnd > tStart && tStart < 8000.0) {
            // ★★★ 动态LOD：距离越远，采样步数越少 ★★★
            int steps = 12; // 近处高细节
            if (tStart > 1000.0) steps = 8;
            if (tStart > 3000.0) steps = 4;
            if (tStart > 6000.0) steps = 2;

            float stepSize = (tEnd - tStart) / float(steps);
            for (int i = 0; i < 12; i++) {
                if (i >= steps) break;
                
                vec3 p = rayOri + (tStart + float(i) * stepSize) * rayDir;
                float hFactor = smoothstep(minY, minY+15.0, p.y) * smoothstep(maxY, maxY-15.0, p.y);
                
                float d = fbm(p.xz * 0.008) * hFactor; // 降低频率使云更平滑

                if (d > 0.35) { // 稍微降低阈值 (原 0.4)
                    // ★ 核心调整：减小密度系数 (从 0.2 降到 0.04)
                    // 这样 exp(-density * stepSize) 就会接近 1.0，透过的光更多
                    float density = (d - 0.35) * 0.04; 
                    
                    float stepTransmittance = exp(-density * stepSize);
                    transmittance *= stepTransmittance;

                    // 计算光照：云层亮度由太阳位置决定
                    float sunHit = pow(max(dot(sunDir, vec3(0,1,0)), 0.0), 1.5);
                    // 增加基础环境亮度，防止云背面全黑
                    vec3 ambientCloud = vec3(0.8, 0.8, 0.9); 
                    cloudColor += (1.0 - stepTransmittance) * transmittance * ambientCloud * (1.2 + sunHit * 2.0);
                }
                if (transmittance < 0.2) break; // 提高最小透光阈值，不让云完全变黑
            }
        }
    }

    // 混合：云层颜色 + 天空颜色 * 剩余透光率
    vec3 finalCol = cloudColor + (skyCol + sunColor) * transmittance;

    FragColor = vec4(finalCol, 1.0);
}
)";
const char* motionBlurVertexShader = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
out vec2 TexCoords;
void main()
{
    TexCoords = (aPos.xy + 1.0) / 2.0;
    gl_Position = vec4(aPos, 1.0);
}
)";

const char* motionBlurFragmentShader = R"(
#version 330 core
out vec4 FragColor;
in vec2 TexCoords;

uniform sampler2D screenTexture;
uniform sampler2D depthTexture;
uniform mat4 inverseViewProjection;
uniform mat4 previousViewProjection;
uniform float velocityScale; // 控制模糊强度

void main()
{
    float z = texture(depthTexture, TexCoords).r;
    
    // HACK: 如果深度是 1.0 (天空/远平面)，我们直接认为没有速度，或者做特殊处理
    // 但通常天空也需要模糊（当相机旋转时）。
    // 这里的关键是 z * 2.0 - 1.0 会把 1.0 映射到 1.0 (远平面)
    
    vec4 clipPos = vec4(TexCoords * 2.0 - 1.0, z * 2.0 - 1.0, 1.0);
    vec4 worldPos = inverseViewProjection * clipPos;
    worldPos /= worldPos.w;

    vec4 prevClipPos = previousViewProjection * worldPos;
    prevClipPos /= prevClipPos.w;

    vec2 velocity = (clipPos.xy - prevClipPos.xy) / 2.0;
    
    // 如果是天空（深度接近1.0），或者是速度过大（可能是跳变），则忽略
    // 同时增加一个速度阈值，消除静止时的抖动
    if (z >= 0.9999 || length(velocity) > 0.1 || length(velocity) < 0.00001) {
        velocity = vec2(0.0);
    } else {
        // 限制最大速度，防止过度模糊
        velocity = clamp(velocity, -0.05, 0.05); 
        velocity *= velocityScale;
    }

    vec4 color = texture(screenTexture, TexCoords);
    vec2 coords = TexCoords;
    
    int samples = 12; // 提高采样率
    for(int i = 1; i < samples; ++i)
    {
        coords += velocity;
        color += texture(screenTexture, coords);
    }
    FragColor = color / float(samples);
}
)";

EditorSystem editorSystem;

int main() {
	curl_global_init(CURL_GLOBAL_ALL);
	if (!glfwInit()) return -1;
	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3); glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
	GLFWwindow* window = glfwCreateWindow(SCR_WIDTH, SCR_HEIGHT, "Assimp AI Model Viewer", nullptr, nullptr);
	glfwMakeContextCurrent(window);
	glfwSetCursorPosCallback(window, mouse_callback);
	glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
	gladLoadGLLoader((GLADloadproc)glfwGetProcAddress);
	glEnable(GL_DEPTH_TEST); glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glEnable(GL_CULL_FACE);
	glCullFace(GL_BACK);    // 只剔除背面


	// 编译 Shader
	auto compile = [](GLenum type, const char* src) {
		GLuint s = glCreateShader(type);
		glShaderSource(s, 1, &src, nullptr);
		glCompileShader(s);

		int success;
		char infoLog[512];
		glGetShaderiv(s, GL_COMPILE_STATUS, &success);
		if (!success) {
			glGetShaderInfoLog(s, 512, NULL, infoLog);
			std::cout << (type == GL_VERTEX_SHADER ? "Vertex" : "Fragment") << " Shader Error:\n" << infoLog << std::endl;
		}
		return s;
		};
	prog = glCreateProgram();
	GLuint vs = compile(GL_VERTEX_SHADER, vertexShaderSource);
	GLuint fs = compile(GL_FRAGMENT_SHADER, fragmentShaderSource);
	glAttachShader(prog, vs);
	glAttachShader(prog, fs);
	glLinkProgram(prog);

	int linkSuccess;
	glGetProgramiv(prog, GL_LINK_STATUS, &linkSuccess);
	if (!linkSuccess) {
		char infoLog[512];
		glGetProgramInfoLog(prog, 512, NULL, infoLog);
		std::cout << "Shader Program Link Error:\n" << infoLog << std::endl;
	}

	// --- 增加 Program 链接检查 ---
	int success;
	glGetProgramiv(prog, GL_LINK_STATUS, &success);
	if (!success) {
		char infoLog[512];
		glGetProgramInfoLog(prog, 512, NULL, infoLog);
		std::cout << "Shader Program Link Error:\n" << infoLog << std::endl;
	}

	// ================= UI Shader（技能盘） =================
	simpleShader = glCreateProgram();
	GLuint uivs = compile(GL_VERTEX_SHADER, uiVertexShader);
	GLuint uifs = compile(GL_FRAGMENT_SHADER, uiFragmentShader);
	glAttachShader(simpleShader, uivs);
	glAttachShader(simpleShader, uifs);
	glLinkProgram(simpleShader);

	//技能盘加载
	Texture2D img = loadTexture("C:/Users/sense/Desktop/skill.jpg");
	// 初始模型加载
	std::vector<Mesh> initMeshes;
	std::string initialPath = "C:/Users/sense/Desktop/model2.glb";
	glm::vec3 bMin, bMax;

	if (loadModel(initialPath, initMeshes, bMin, bMax)) {
		PlacedObject o;
		o.meshes = initMeshes;
		o.minBound = bMin;
		o.maxBound = bMax;

		glm::vec3 initialPos(100.0f, 23.0f, -200.0f);
		// ⭐ 修复：显式定义矩阵
		glm::mat4 scaleMat = glm::scale(glm::mat4(1.0f), glm::vec3(80.0f));
		glm::mat4 rotateMat = glm::rotate(glm::mat4(1.0f), glm::radians(100.0f), glm::vec3(0, 1, 0));
		glm::mat4 translateMat = glm::translate(glm::mat4(1.0f), initialPos);

		o.transform = translateMat * rotateMat * scaleMat;
		worldObjects.push_back(o);
	}
	else {
		std::cout << "Failed to load initial model at: " << initialPath << std::endl;
	}
	player.loadPlayerModel("C:/Users/sense/Desktop/player5.glb");

	player.shaderProgram = prog;

	Terrain worldTerrain("C:/Users/sense/Desktop/world_map.png"); // 传入卫星切片文件夹路径
	VegetationSystem grassSystem;

	// 1. 创建 FBO
	GLuint depthMapFBO;
	glGenFramebuffers(1, &depthMapFBO);

	// 2. 创建深度纹理
	GLuint depthMap;
	glGenTextures(1, &depthMap);
	glBindTexture(GL_TEXTURE_2D, depthMap);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT, SHADOW_WIDTH, SHADOW_HEIGHT, 0, GL_DEPTH_COMPONENT, GL_FLOAT, NULL);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
	float borderColor[] = { 1.0, 1.0, 1.0, 1.0 };
	glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, borderColor);

	// 3. 附加到 FBO
	glBindFramebuffer(GL_FRAMEBUFFER, depthMapFBO);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depthMap, 0);
	glDrawBuffer(GL_NONE); // 不渲染颜色颜色
	glReadBuffer(GL_NONE);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);

	// 编译阴影着色器
	GLuint shadowProg = glCreateProgram();
	GLuint svs = compile(GL_VERTEX_SHADER, shadowVS);
	GLuint sfs = compile(GL_FRAGMENT_SHADER, shadowFS);
	glAttachShader(shadowProg, svs); glAttachShader(shadowProg, sfs); glLinkProgram(shadowProg);

	// 在 main 函数内编译 Shader 处添加：
	cloudProg = glCreateProgram();
	GLuint cvs = compile(GL_VERTEX_SHADER, cloudVertexShader);
	GLuint cfs = compile(GL_FRAGMENT_SHADER, cloudFragmentShader);
	glAttachShader(cloudProg, cvs); glAttachShader(cloudProg, cfs); glLinkProgram(cloudProg);

	// 全屏四边形 VAO/VBO
	float quadVertices[] = {
	-1.0f,  1.0f, 1.0f,
	-1.0f, -1.0f, 1.0f,
	 1.0f, -1.0f, 1.0f,
	-1.0f,  1.0f, 1.0f,
	 1.0f, -1.0f, 1.0f,
	 1.0f,  1.0f, 1.0f
	};
	GLuint qVBO;
	glGenVertexArrays(1, &cloudVAO); glGenBuffers(1, &qVBO);
	glBindVertexArray(cloudVAO);
	glBindBuffer(GL_ARRAY_BUFFER, qVBO);

	glBufferData(GL_ARRAY_BUFFER, sizeof(quadVertices), quadVertices, GL_STATIC_DRAW);
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
	glEnableVertexAttribArray(0);

	GLuint grassTex = loadTextureFromFile("C:/Users/sense/Desktop/grass.png");
	GLuint rockTex = loadTextureFromFile("C:/Users/sense/Desktop/rock.png");
	GLuint snowTex = loadTextureFromFile("C:/Users/sense/Desktop/snow.png");

	// 设置 Shader 的纹理单元索引 (只用设置一次)
	glUseProgram(prog);
	glUniform1i(glGetUniformLocation(prog, "baseColorTex"), 0); // 卫星图
	glUniform1i(glGetUniformLocation(prog, "shadowMap"), 1);    // 阴影
	glUniform1i(glGetUniformLocation(prog, "grassMap"), 2);     // 草地 -> 单元 2
	glUniform1i(glGetUniformLocation(prog, "rockMap"), 3);      // 岩石 -> 单元 3
	glUniform1i(glGetUniformLocation(prog, "snowMap"), 4);      // 雪地 -> 单元 4

	CombatSystem& combat = CombatSystem::getInstance();

	// 1. 加载符文模型（GLB/GLTF）
	if (!combat.loadRuneMesh("C:/Users/sense/Desktop/rune1.glb")) {
		std::cout << "Failed to load rune model!" << std::endl;
	}
	// 在 main 函数初始化部分
	grassSystem.Init(
		"C:/Users/sense/Desktop/tree.glb",  // 低模路径 (远)
		"C:/Users/sense/Desktop/tree2.glb"  // 高模路径 (近)
	);

    // === 初始化编辑器 ===
    editorSystem.Init();

    // === 动态模糊 FBO 初始化 ===
    GLuint sceneFBO;
    glGenFramebuffers(1, &sceneFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, sceneFBO);

    // 颜色纹理
    GLuint sceneColorTex;
    glGenTextures(1, &sceneColorTex);
    glBindTexture(GL_TEXTURE_2D, sceneColorTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, SCR_WIDTH, SCR_HEIGHT, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); // 防止边缘采样问题
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sceneColorTex, 0);

    // 深度纹理 (用于重构位置)
    GLuint sceneDepthTex;
    glGenTextures(1, &sceneDepthTex);
    glBindTexture(GL_TEXTURE_2D, sceneDepthTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, SCR_WIDTH, SCR_HEIGHT, 0, GL_DEPTH_COMPONENT, GL_FLOAT, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, sceneDepthTex, 0);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        std::cout << "Scene FBO not complete!" << std::endl;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    // 编译动态模糊 Shader
    GLuint motionBlurProg = glCreateProgram();
    GLuint mbvs = compile(GL_VERTEX_SHADER, motionBlurVertexShader);
    GLuint mbfs = compile(GL_FRAGMENT_SHADER, motionBlurFragmentShader);
    glAttachShader(motionBlurProg, mbvs); glAttachShader(motionBlurProg, mbfs); glLinkProgram(motionBlurProg);

    // Initialize prevViewProj with the first frame's camera data to avoid jump
    glm::mat4 projectionInit = glm::perspective(glm::radians(45.0f), (float)SCR_WIDTH / SCR_HEIGHT, 0.1f, 10000.0f);
    glm::mat4 viewInit = glm::lookAt(cameraPos, cameraPos + cameraFront, cameraUp);
    glm::mat4 prevViewProj = projectionInit * viewInit;

	while (!glfwWindowShouldClose(window)) {
		// 1. 时间与帧间隔
		float time = (float)glfwGetTime();
		float dt = time - lastFrame;
		lastFrame = time;

		// 更新战斗系统
		CombatSystem::getInstance().update(dt, player.position, player.front);
		// 2. 日夜循环
		float dayProgress = fmod(time, DAY_LENGTH) / DAY_LENGTH; // 0~1
		float theta = dayProgress * 2.0f * glm::pi<float>();
		constexpr float phi = glm::pi<float>() / 4.0f;

		glm::vec3 sunPos(
			cos(theta) * cos(phi) * 500.0f,
			sin(theta) * 500.0f,
			cos(theta) * sin(phi) * 500.0f
		);

		lightDir = -glm::normalize(sunPos);

		float intensity = glm::clamp(sunPos.y / 500.0f, 0.0f, 1.0f);
		sunColor = glm::mix(glm::vec3(0.05f, 0.05f, 0.1f), glm::vec3(1.0f, 0.95f, 0.8f), intensity);

		// 3. 玩家输入 & 相机
		processKeyboard(window, dt, worldTerrain, worldObjects);
		player.updateCamera(cameraPos, cameraFront, cameraUp);

		worldTerrain.update(player.position);
		grassSystem.Update(dt, player.position, worldTerrain);
        editorSystem.Update(window, dt, cameraPos, cameraFront, worldTerrain);

		// 4. 阴影 Pass
		glm::vec3 lightPos = cameraPos - lightDir * 500.0f;
		glm::mat4 lightView = glm::lookAt(lightPos, cameraPos, glm::vec3(0, 1, 0));
		float shadowOrthoSize = 800.0f;  // XY 平面扩大覆盖更大地图
		float shadowDistance = 3000.0f;  // 阴影渲染距离更远

		glm::mat4 lightProjection = glm::ortho(
			-shadowOrthoSize, shadowOrthoSize,
			-shadowOrthoSize, shadowOrthoSize,
			1.0f, shadowDistance
		);
		glm::mat4 lightSpaceMatrix = lightProjection * lightView;

		glBindFramebuffer(GL_FRAMEBUFFER, depthMapFBO);
		glViewport(0, 0, SHADOW_WIDTH, SHADOW_HEIGHT); // 这里必须是 8192
		glClear(GL_DEPTH_BUFFER_BIT); // 阴影 Pass 只需要清除深度

		glUseProgram(shadowProg);
		glUniformMatrix4fv(glGetUniformLocation(shadowProg, "lightSpaceMatrix"), 1, GL_FALSE, glm::value_ptr(lightSpaceMatrix));
		glActiveTexture(GL_TEXTURE2);
		glBindTexture(GL_TEXTURE_2D, grassTex);
		glActiveTexture(GL_TEXTURE3);
		glBindTexture(GL_TEXTURE_2D, rockTex);
		glActiveTexture(GL_TEXTURE4);
		glBindTexture(GL_TEXTURE_2D, snowTex);

		player.draw(shadowProg);
		for (auto& obj : worldObjects) renderMeshes(shadowProg, obj.meshes, obj.transform, 1.0f);
		glBindFramebuffer(GL_FRAMEBUFFER, 0);

		// 5. Color Pass
		glm::mat4 projection = glm::perspective(glm::radians(45.0f), (float)SCR_WIDTH / SCR_HEIGHT, 0.1f, 10000.0f);
		glm::mat4 view = glm::lookAt(cameraPos, cameraPos + cameraFront, cameraUp);
        glm::mat4 currentViewProj = projection * view;

        // ★★★ 绑定场景 FBO ★★★
        glBindFramebuffer(GL_FRAMEBUFFER, sceneFBO);
		glViewport(0, 0, SCR_WIDTH, SCR_HEIGHT);
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

		glUseProgram(prog);
		glUniform3fv(glGetUniformLocation(prog, "uLightColor"), 1, glm::value_ptr(sunColor));
		glUniform3fv(glGetUniformLocation(prog, "cameraPos"), 1, glm::value_ptr(cameraPos));


		// --- 修复：传递阴影相关的矩阵 ---
		glUniformMatrix4fv(glGetUniformLocation(prog, "lightSpace"), 1, GL_FALSE, glm::value_ptr(lightSpaceMatrix));

		// --- 修复：传递光照方向（注意：主着色器里的名字是 lightDir） ---
		glUniform3fv(glGetUniformLocation(prog, "lightDir"), 1, glm::value_ptr(lightDir));

		// --- 修复：绑定阴影贴图 ---
		glActiveTexture(GL_TEXTURE1); // 使用纹理单元 1
		glBindTexture(GL_TEXTURE_2D, depthMap);
		glUniform1i(glGetUniformLocation(prog, "shadowMap"), 1); // 告诉 sampler2D 使用单元 1

		// --- 修复：传递时间（云层阴影需要用到 time） ---
		glUniform1f(glGetUniformLocation(prog, "time"), time);

		// 其他 Uniform 保持不变
		glUniform1i(glGetUniformLocation(prog, "uIsGlow"), 0);
		glUniform1i(glGetUniformLocation(prog, "uIsAnimated"), 0);
		glUniform1f(glGetUniformLocation(prog, "uAlpha"), 1.0f);
		glUniformMatrix4fv(glGetUniformLocation(prog, "projection"), 1, GL_FALSE, glm::value_ptr(projection));
		glUniformMatrix4fv(glGetUniformLocation(prog, "view"), 1, GL_FALSE, glm::value_ptr(view));

		// 渲染物体开始
		glEnable(GL_DEPTH_TEST);
		glDepthMask(GL_TRUE);
		glDisable(GL_BLEND);

		// 1. 绘制地形 (开启地形特殊混合)
		glUniform1i(glGetUniformLocation(prog, "uIsTerrain"), 1); // <--- 设为 true
		worldTerrain.draw(prog, lightDir);
		grassSystem.Draw(view, projection, time, cameraPos);

		// 2. 绘制玩家和其他物体 (关闭地形混合)
		glUniform1i(glGetUniformLocation(prog, "uIsTerrain"), 0); // <--- 设为 false

		player.draw(prog);
		for (auto& obj : worldObjects) renderMeshes(prog, obj.meshes, obj.transform, 1.0f);


		glEnable(GL_BLEND);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
		glDepthFunc(GL_LEQUAL);  // 允许在远平面绘制
		glDepthMask(GL_FALSE);   // 不写入深度，防止遮挡后续特效

		glUseProgram(cloudProg);
		glUniformMatrix4fv(glGetUniformLocation(cloudProg, "view"), 1, GL_FALSE, glm::value_ptr(view));
		glUniformMatrix4fv(glGetUniformLocation(cloudProg, "projection"), 1, GL_FALSE, glm::value_ptr(projection));
		glUniform3fv(glGetUniformLocation(cloudProg, "cameraPos"), 1, glm::value_ptr(cameraPos));
		glUniform3fv(glGetUniformLocation(cloudProg, "lightDir"), 1, glm::value_ptr(lightDir));
		glUniform1f(glGetUniformLocation(cloudProg, "time"), time);

		glBindVertexArray(cloudVAO);
		glDrawArrays(GL_TRIANGLES, 0, 6);

        // 恢复深度写入，确保后续实体物体（战斗、编辑器）能正确写入深度
        // 否则动态模糊会使用错误的深度值（背景地形的深度），导致画面错位
        glDepthMask(GL_TRUE);
        glEnable(GL_DEPTH_TEST);

		CombatSystem::getInstance().drawRuneRing(prog, player.position, player.front, 2.0f, 12);
		CombatSystem::getInstance().draw(prog, player.position, player.front);

        // ★★★ 编辑器渲染 ★★★
        editorSystem.Draw(prog); // 需要在 Draw 里实现具体的模型绘制
        // 这里我们通过 EditorSystem 获取数据并在外部画，或者 EditorSystem 内部调用
        // 目前 EditorSystem::Draw 是空的，我们需要补充一下
        // 为了能在 Main 中画，我们暂时在 Main 中遍历 EditorSystem 的数据
        // 但是为了封装性，我们应该把渲染逻辑放在 EditorSystem，但这需要传递模型加载器
        // 简单起见，我们在 EditorSystem::Draw 里做一些 debug 绘制，
        // 而真正的模型绘制我们在下面补充：
        
        // HACK: 临时在 Main 里画 Editor 的物体
        if (editorSystem.IsEditMode()) {
            // 画预览
            if (editorSystem.HasHit()) {
                // 简单的画个位置指示器 (用 runeMesh 代替)
                glm::mat4 model = glm::mat4(1.0f);
                model = glm::translate(model, editorSystem.GetPreviewPos());
                model = glm::rotate(model, glm::radians(editorSystem.GetCurrentRotation()), glm::vec3(0, 1, 0));
                model = glm::scale(model, glm::vec3(1.2f)); // 稍微大一点表示预览
                
                // 这里我们没有独立的 shader 给预览，就用 prog
                // 设置半透明效果
                glUniform1f(glGetUniformLocation(prog, "uAlpha"), 0.5f);
                
                // 假设当前选中的是 rune (index 0)
                // 实际应该根据 GetCurrentModelPath 判断
                if (editorSystem.GetCurrentModelPath().find("rune") != std::string::npos) {
                     CombatSystem::getInstance().drawRuneMeshOnly(prog, model);
                } else {
                     // 树的预览... 暂时没有树的 mesh 引用，先用 rune 代替
                     CombatSystem::getInstance().drawRuneMeshOnly(prog, model);
                }
                glUniform1f(glGetUniformLocation(prog, "uAlpha"), 1.0f);
            }
        }

        // 画所有已放置的物体
        for (const auto& b : editorSystem.GetBuildings()) {
            glm::mat4 model = glm::mat4(1.0f);
            model = glm::translate(model, b.position);
            model = glm::rotate(model, glm::radians(b.rotationY), glm::vec3(0, 1, 0));
            model = glm::scale(model, b.scale);
            
            if (b.modelPath.find("rune") != std::string::npos) {
                 CombatSystem::getInstance().drawRuneMeshOnly(prog, model);
            } else {
                 // 这里的树我们用 GrassSystem 的 render 或者...
                 // 实际上 GrassSystem 是画实例化的草，不是单棵树
                 // 简单起见，所有物体暂时都用 RuneMesh 显示，或者需要加载树的模型
                 // 为了演示，我们统一用 RuneMesh
                 CombatSystem::getInstance().drawRuneMeshOnly(prog, model);
            }
        }

        // ★★★ 动态模糊处理 ★★★
        glBindFramebuffer(GL_FRAMEBUFFER, 0); // 切回默认帧缓冲
        glViewport(0, 0, SCR_WIDTH, SCR_HEIGHT);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); // 清除屏幕

        // 禁用深度测试，确保全屏 Quad 始终绘制
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE); // 禁用剔除，以防万一

        glUseProgram(motionBlurProg);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, sceneColorTex);
        glUniform1i(glGetUniformLocation(motionBlurProg, "screenTexture"), 0);
        
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, sceneDepthTex);
        glUniform1i(glGetUniformLocation(motionBlurProg, "depthTexture"), 1);

        glUniformMatrix4fv(glGetUniformLocation(motionBlurProg, "inverseViewProjection"), 1, GL_FALSE, glm::value_ptr(glm::inverse(currentViewProj)));
        glUniformMatrix4fv(glGetUniformLocation(motionBlurProg, "previousViewProjection"), 1, GL_FALSE, glm::value_ptr(prevViewProj));
        glUniform1f(glGetUniformLocation(motionBlurProg, "velocityScale"), 0.4f); // 调整模糊强度

        // 画全屏四边形 (复用 cloudVAO 因为它也是个 Quad)
        glBindVertexArray(cloudVAO);
        glDrawArrays(GL_TRIANGLES, 0, 6);

        prevViewProj = currentViewProj; // 更新上一帧矩阵

		// 状态恢复
        glEnable(GL_DEPTH_TEST);
		glDepthMask(GL_TRUE);
		glDepthFunc(GL_LESS);
        glEnable(GL_CULL_FACE);
        glEnable(GL_BLEND); // drawTexture 需要混合
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

		// === 8. 最后画 UI ===
		drawTexture(img, glm::vec2(100, 200), glm::vec2(128, 128));
		// 7. Swap
		glfwSwapBuffers(window);
		glfwPollEvents();
	}

	glfwTerminate();
	return 0;
}