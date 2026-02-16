cmake_minimum_required(VERSION 3.15)
project(ConsoleApplication4)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)

# --- GLM ---
message(STATUS "Fetching GLM...")
FetchContent_Declare(
    glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG        0.9.9.8
)
FetchContent_MakeAvailable(glm)

# --- GLFW ---
message(STATUS "Fetching GLFW...")
FetchContent_Declare(
    glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG        3.3.8
)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(glfw)

# --- nlohmann_json ---
message(STATUS "Fetching nlohmann_json...")
FetchContent_Declare(
    json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG        v3.11.2
)
set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(json)

# --- GLAD ---
# Manually defining glad target since libigl-glad might not be a cmake project
message(STATUS "Fetching GLAD...")
FetchContent_Declare(
    glad
    GIT_REPOSITORY https://github.com/libigl/libigl-glad.git
    GIT_TAG        master
)
FetchContent_GetProperties(glad)
if(NOT glad_POPULATED)
    FetchContent_Populate(glad)
    # Check if CMakeLists.txt exists, if not, define library manually
    if(EXISTS "${glad_SOURCE_DIR}/CMakeLists.txt")
        add_subdirectory(${glad_SOURCE_DIR} ${glad_BINARY_DIR})
    else()
        add_library(glad STATIC ${glad_SOURCE_DIR}/src/glad.c)
        target_include_directories(glad PUBLIC ${glad_SOURCE_DIR}/include)
    endif()
endif()

# --- Assimp ---
message(STATUS "Fetching Assimp...")
FetchContent_Declare(
    assimp
    GIT_REPOSITORY https://github.com/assimp/assimp.git
    GIT_TAG        v5.2.5
)
set(ASSIMP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_ASSIMP_TOOLS OFF CACHE BOOL "" FORCE)
set(ASSIMP_INJECT_DEBUG_POSTFIX OFF CACHE BOOL "" FORCE)
# Assimp builds can be slow and problematic on Windows without tools, but we try.
FetchContent_MakeAvailable(assimp)

# --- CURL ---
message(STATUS "Fetching CURL...")
FetchContent_Declare(
    curl
    GIT_REPOSITORY https://github.com/curl/curl.git
    GIT_TAG        curl-8_4_0
)
set(BUILD_CURL_EXE OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(curl)

# --- Source Files ---
file(GLOB SOURCES "*.cpp")
# Exclude stb_image_impl.cpp to avoid duplicate symbols if main cpp has implementation
# list(FILTER SOURCES EXCLUDE REGEX "stb_image_impl\\.cpp$")

# --- Executable ---
add_executable(ConsoleApplication4 ${SOURCES})

# --- Include Directories ---
target_include_directories(ConsoleApplication4 PUBLIC 
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${glm_SOURCE_DIR}
    ${glfw_SOURCE_DIR}/include
    ${json_SOURCE_DIR}/include
    ${glad_SOURCE_DIR}/include
    ${assimp_SOURCE_DIR}/include
    ${assimp_BINARY_DIR}/include
    ${curl_SOURCE_DIR}/include
    ${curl_BINARY_DIR}/include
)

# --- Link Libraries ---
target_link_libraries(ConsoleApplication4 PRIVATE
    glm
    glfw
    nlohmann_json::nlohmann_json
    glad
    assimp
    libcurl
)

# Copy DLLs to output directory (Windows specific)
if(WIN32)
    add_custom_command(TARGET ConsoleApplication4 POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:assimp>
        $<TARGET_FILE_DIR:ConsoleApplication4>
    )
endif()
