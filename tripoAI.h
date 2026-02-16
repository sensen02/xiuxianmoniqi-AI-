#pragma once
#define _CRT_SECURE_NO_WARNINGS  // 避免 fopen 安全报错
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <string>

// 提交任务，返回任务 ID
std::string tripo_submit_system(const std::string& apiKey, const std::string& prompt);

// 获取任务状态，返回原始 JSON 字符串
std::string tripo_status_system(const std::string& apiKey, const std::string& taskId);

// 下载文件，url 为下载链接，savePath 为保存路径
// 返回 true 表示下载成功
bool tripo_download_system(const std::string& url, const std::string& savePath);
