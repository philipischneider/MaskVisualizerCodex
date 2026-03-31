#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include "FolderPickerWin.h"

namespace fs = std::filesystem;

struct SliceImageRGBA {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> data;
};

struct SliceImageR8 {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> data;
};

struct GpuMaskStack {
    std::string name;
    std::string folder;
    GLuint texture = 0;
    int loadedLayers = 0;
    int missingLayers = 0;
};

struct GpuVolume {
    GLuint colorTex = 0;
    int width = 0;
    int height = 0;
    int depth = 0;
    std::string colorFolder;
    std::vector<GpuMaskStack> masks;

    void Clear() {
        if (colorTex != 0) {
            glDeleteTextures(1, &colorTex);
            colorTex = 0;
        }
        for (auto& mask : masks) {
            if (mask.texture != 0) {
                glDeleteTextures(1, &mask.texture);
                mask.texture = 0;
            }
        }
        masks.clear();
        width = 0;
        height = 0;
        depth = 0;
        colorFolder.clear();
    }
};

struct AppState {
    GLFWwindow* window = nullptr;
    GLuint shaderProgram = 0;
    GLuint vao = 0;
    GLuint vbo = 0;

    GpuVolume volume;
    std::string colorFolderPath;
    std::vector<std::string> maskFolders;

    float voxelXmm = 0.33f;
    float voxelYmm = 0.33f;
    float voxelZmm = 1.0f;

    int resolutionDivisor = 1;
    int activeMaskIndex = -1; // -1 = none
    float maskOpacity = 1.0f;

    float cameraYaw = 0.0f;
    float cameraPitch = 0.0f;
    float cameraDistance = 650.0f;
    bool rotating = false;
    double lastMouseX = 0.0;
    double lastMouseY = 0.0;

    std::string status = "Selecione uma pasta de imagens PNG.";
};

static AppState* gApp = nullptr;

std::string ToLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool IsPngFile(const fs::path& p) {
    if (!p.has_extension()) {
        return false;
    }
    return ToLower(p.extension().string()) == ".png";
}

std::optional<int> ParseTrailingNumber(const fs::path& p) {
    const std::string stem = p.stem().string();
    if (stem.empty()) {
        return std::nullopt;
    }

    int end = static_cast<int>(stem.size()) - 1;
    while (end >= 0 && !std::isdigit(static_cast<unsigned char>(stem[end]))) {
        --end;
    }
    if (end < 0) {
        return std::nullopt;
    }

    int begin = end;
    while (begin >= 0 && std::isdigit(static_cast<unsigned char>(stem[begin]))) {
        --begin;
    }
    ++begin;

    try {
        return std::stoi(stem.substr(static_cast<size_t>(begin), static_cast<size_t>(end - begin + 1)));
    } catch (...) {
        return std::nullopt;
    }
}

std::vector<fs::path> ListSortedPngFiles(const std::string& folder) {
    std::vector<fs::path> files;
    if (!fs::exists(folder) || !fs::is_directory(folder)) {
        return files;
    }

    for (const auto& entry : fs::directory_iterator(folder)) {
        if (!entry.is_regular_file()) {
            continue;
        }
        if (IsPngFile(entry.path())) {
            files.push_back(entry.path());
        }
    }

    std::sort(files.begin(), files.end(), [](const fs::path& a, const fs::path& b) {
        return a.filename().string() < b.filename().string();
    });
    return files;
}

SliceImageRGBA DownsampleRGBA(const SliceImageRGBA& src, int divisor) {
    if (divisor <= 1) {
        return src;
    }

    SliceImageRGBA dst;
    dst.width = std::max(1, src.width / divisor);
    dst.height = std::max(1, src.height / divisor);
    dst.data.resize(static_cast<size_t>(dst.width * dst.height * 4));

    for (int y = 0; y < dst.height; ++y) {
        const int sy = std::min(src.height - 1, y * divisor);
        for (int x = 0; x < dst.width; ++x) {
            const int sx = std::min(src.width - 1, x * divisor);
            const size_t srcIndex = static_cast<size_t>((sy * src.width + sx) * 4);
            const size_t dstIndex = static_cast<size_t>((y * dst.width + x) * 4);
            dst.data[dstIndex + 0] = src.data[srcIndex + 0];
            dst.data[dstIndex + 1] = src.data[srcIndex + 1];
            dst.data[dstIndex + 2] = src.data[srcIndex + 2];
            dst.data[dstIndex + 3] = 255;
        }
    }

    return dst;
}

SliceImageR8 DownsampleR8(const SliceImageR8& src, int divisor) {
    if (divisor <= 1) {
        return src;
    }

    SliceImageR8 dst;
    dst.width = std::max(1, src.width / divisor);
    dst.height = std::max(1, src.height / divisor);
    dst.data.resize(static_cast<size_t>(dst.width * dst.height));

    for (int y = 0; y < dst.height; ++y) {
        const int sy = std::min(src.height - 1, y * divisor);
        for (int x = 0; x < dst.width; ++x) {
            const int sx = std::min(src.width - 1, x * divisor);
            const size_t srcIndex = static_cast<size_t>(sy * src.width + sx);
            const size_t dstIndex = static_cast<size_t>(y * dst.width + x);
            dst.data[dstIndex] = src.data[srcIndex];
        }
    }

    return dst;
}

std::optional<SliceImageRGBA> LoadColorSlice(const fs::path& file, int divisor) {
    int w = 0;
    int h = 0;
    int ch = 0;
    stbi_uc* pixels = stbi_load(file.string().c_str(), &w, &h, &ch, 4);
    if (!pixels) {
        return std::nullopt;
    }

    SliceImageRGBA img;
    img.width = w;
    img.height = h;
    img.data.assign(pixels, pixels + static_cast<size_t>(w * h * 4));
    stbi_image_free(pixels);

    // Base images may be RGBA, but alpha channel is intentionally ignored.
    for (size_t i = 3; i < img.data.size(); i += 4) {
        img.data[i] = 255;
    }

    return DownsampleRGBA(img, divisor);
}

std::optional<SliceImageR8> LoadMaskSlice(const fs::path& file, int targetW, int targetH, int divisor) {
    int w = 0;
    int h = 0;
    int ch = 0;
    stbi_uc* pixels = stbi_load(file.string().c_str(), &w, &h, &ch, 0);
    if (!pixels) {
        return std::nullopt;
    }

    SliceImageR8 img;
    img.width = w;
    img.height = h;
    img.data.resize(static_cast<size_t>(w * h));

    for (int i = 0; i < w * h; ++i) {
        if (ch == 1 || ch == 2) {
            img.data[static_cast<size_t>(i)] = pixels[static_cast<size_t>(i * ch)];
        } else {
            const float r = static_cast<float>(pixels[static_cast<size_t>(i * ch + 0)]);
            const float g = static_cast<float>(pixels[static_cast<size_t>(i * ch + 1)]);
            const float b = static_cast<float>(pixels[static_cast<size_t>(i * ch + 2)]);
            const float lum = 0.2126f * r + 0.7152f * g + 0.0722f * b;
            img.data[static_cast<size_t>(i)] = static_cast<uint8_t>(std::clamp(lum, 0.0f, 255.0f));
        }
    }

    stbi_image_free(pixels);

    img = DownsampleR8(img, divisor);

    if (img.width == targetW && img.height == targetH) {
        return img;
    }

    // If mask dimensions differ, resize once more to match color slice dimensions.
    SliceImageR8 resized;
    resized.width = targetW;
    resized.height = targetH;
    resized.data.resize(static_cast<size_t>(targetW * targetH));

    const float sx = static_cast<float>(img.width) / static_cast<float>(targetW);
    const float sy = static_cast<float>(img.height) / static_cast<float>(targetH);

    for (int y = 0; y < targetH; ++y) {
        const int srcY = std::min(img.height - 1, static_cast<int>(y * sy));
        for (int x = 0; x < targetW; ++x) {
            const int srcX = std::min(img.width - 1, static_cast<int>(x * sx));
            resized.data[static_cast<size_t>(y * targetW + x)] = img.data[static_cast<size_t>(srcY * img.width + srcX)];
        }
    }

    return resized;
}

GLuint BuildColorTextureArray(const std::vector<SliceImageRGBA>& slices) {
    if (slices.empty()) {
        return 0;
    }

    const int w = slices[0].width;
    const int h = slices[0].height;
    const int d = static_cast<int>(slices.size());

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D_ARRAY, tex);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, w, h, d, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

    for (int layer = 0; layer < d; ++layer) {
        glTexSubImage3D(
            GL_TEXTURE_2D_ARRAY, 0, 0, 0, layer, w, h, 1,
            GL_RGBA, GL_UNSIGNED_BYTE, slices[static_cast<size_t>(layer)].data.data()
        );
    }

    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    return tex;
}

GLuint BuildMaskTextureArray(const std::vector<SliceImageR8>& slices) {
    if (slices.empty()) {
        return 0;
    }

    const int w = slices[0].width;
    const int h = slices[0].height;
    const int d = static_cast<int>(slices.size());

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D_ARRAY, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_R8, w, h, d, 0, GL_RED, GL_UNSIGNED_BYTE, nullptr);

    for (int layer = 0; layer < d; ++layer) {
        glTexSubImage3D(
            GL_TEXTURE_2D_ARRAY, 0, 0, 0, layer, w, h, 1,
            GL_RED, GL_UNSIGNED_BYTE, slices[static_cast<size_t>(layer)].data.data()
        );
    }

    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    return tex;
}

std::string ReadTextFile(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return {};
    }
    return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

GLuint CompileShader(GLenum type, const std::string& source) {
    GLuint shader = glCreateShader(type);
    const char* src = source.c_str();
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);

    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        GLint len = 0;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &len);
        std::string log(static_cast<size_t>(len), '\0');
        glGetShaderInfoLog(shader, len, nullptr, log.data());
        std::cerr << "Shader compile error:\n" << log << '\n';
        glDeleteShader(shader);
        return 0;
    }

    return shader;
}

GLuint BuildShaderProgram(const std::string& vertPath, const std::string& fragPath) {
    const std::string vertSrc = ReadTextFile(vertPath);
    const std::string fragSrc = ReadTextFile(fragPath);
    if (vertSrc.empty() || fragSrc.empty()) {
        std::cerr << "Could not load shader files from " << vertPath << " and " << fragPath << '\n';
        return 0;
    }

    GLuint vs = CompileShader(GL_VERTEX_SHADER, vertSrc);
    GLuint fs = CompileShader(GL_FRAGMENT_SHADER, fragSrc);
    if (vs == 0 || fs == 0) {
        if (vs) glDeleteShader(vs);
        if (fs) glDeleteShader(fs);
        return 0;
    }

    GLuint program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);

    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint ok = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (ok != GL_TRUE) {
        GLint len = 0;
        glGetProgramiv(program, GL_INFO_LOG_LENGTH, &len);
        std::string log(static_cast<size_t>(len), '\0');
        glGetProgramInfoLog(program, len, nullptr, log.data());
        std::cerr << "Program link error:\n" << log << '\n';
        glDeleteProgram(program);
        return 0;
    }

    return program;
}

void BuildQuad(AppState& app) {
    constexpr float verts[] = {
        -0.5f, -0.5f, 0.0f, 0.0f,
         0.5f, -0.5f, 1.0f, 0.0f,
        -0.5f,  0.5f, 0.0f, 1.0f,
         0.5f,  0.5f, 1.0f, 1.0f
    };

    glGenVertexArrays(1, &app.vao);
    glGenBuffers(1, &app.vbo);

    glBindVertexArray(app.vao);
    glBindBuffer(GL_ARRAY_BUFFER, app.vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 4, reinterpret_cast<void*>(0));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 4, reinterpret_cast<void*>(sizeof(float) * 2));

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void OnScroll(GLFWwindow* window, double, double yoffset) {
    AppState* app = static_cast<AppState*>(glfwGetWindowUserPointer(window));
    if (!app) {
        return;
    }

    ImGuiIO& io = ImGui::GetIO();
    if (io.WantCaptureMouse) {
        return;
    }

    const float factor = std::exp(static_cast<float>(-yoffset) * 0.08f);
    app->cameraDistance = std::clamp(app->cameraDistance * factor, 20.0f, 5000.0f);
}

void UpdateCameraInput(AppState& app) {
    ImGuiIO& io = ImGui::GetIO();
    if (io.WantCaptureMouse) {
        app.rotating = false;
        return;
    }

    const bool rightDown = glfwGetMouseButton(app.window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
    double mx = 0.0;
    double my = 0.0;
    glfwGetCursorPos(app.window, &mx, &my);

    if (rightDown && !app.rotating) {
        app.rotating = true;
        app.lastMouseX = mx;
        app.lastMouseY = my;
    } else if (!rightDown) {
        app.rotating = false;
    }

    if (app.rotating) {
        const float dx = static_cast<float>(mx - app.lastMouseX);
        const float dy = static_cast<float>(my - app.lastMouseY);
        app.lastMouseX = mx;
        app.lastMouseY = my;

        app.cameraYaw += dx * 0.005f;
        app.cameraPitch += dy * 0.005f;
        app.cameraPitch = std::clamp(app.cameraPitch, -1.5f, 1.5f);
    }
}

bool LoadVolume(AppState& app) {
    if (app.colorFolderPath.empty()) {
        app.status = "Selecione primeiro a pasta da pilha de imagens de cor.";
        return false;
    }

    const auto colorFiles = ListSortedPngFiles(app.colorFolderPath);
    if (colorFiles.empty()) {
        app.status = "Nenhum PNG encontrado na pasta de cor.";
        return false;
    }

    std::vector<SliceImageRGBA> colorSlices;
    colorSlices.reserve(colorFiles.size());

    for (const auto& file : colorFiles) {
        auto image = LoadColorSlice(file, app.resolutionDivisor);
        if (!image.has_value()) {
            app.status = "Falha ao carregar imagem de cor: " + file.filename().string();
            return false;
        }
        if (!colorSlices.empty()) {
            if (image->width != colorSlices[0].width || image->height != colorSlices[0].height) {
                app.status = "As imagens de cor precisam ter dimensoes consistentes.";
                return false;
            }
        }
        colorSlices.push_back(std::move(image.value()));
    }

    const int depth = static_cast<int>(colorSlices.size());
    const int width = colorSlices[0].width;
    const int height = colorSlices[0].height;

    std::vector<GpuMaskStack> loadedMasks;

    for (const std::string& maskFolder : app.maskFolders) {
        const auto maskFiles = ListSortedPngFiles(maskFolder);

        std::vector<fs::path> layerFiles(static_cast<size_t>(depth));
        std::vector<bool> layerHasFile(static_cast<size_t>(depth), false);

        bool usedNumberedMap = false;
        if (!maskFiles.empty()) {
            std::unordered_map<int, fs::path> maskByNumber;
            bool allMaskNumbers = true;
            int minMaskNumber = std::numeric_limits<int>::max();

            for (const auto& mf : maskFiles) {
                auto n = ParseTrailingNumber(mf);
                if (!n.has_value()) {
                    allMaskNumbers = false;
                    break;
                }
                maskByNumber[*n] = mf;
                minMaskNumber = std::min(minMaskNumber, *n);
            }

            if (allMaskNumbers && !maskByNumber.empty()) {
                usedNumberedMap = true;
                for (int i = 0; i < depth; ++i) {
                    // Match by color-stack index. If mask numbering has gaps
                    // (e.g. 005, 007), missing indices become zero-mask layers.
                    const int expected = minMaskNumber + i;

                    auto it = maskByNumber.find(expected);
                    if (it != maskByNumber.end()) {
                        layerFiles[static_cast<size_t>(i)] = it->second;
                        layerHasFile[static_cast<size_t>(i)] = true;
                    }
                }
            }
        }

        if (!usedNumberedMap) {
            for (int i = 0; i < depth; ++i) {
                if (i < static_cast<int>(maskFiles.size())) {
                    layerFiles[static_cast<size_t>(i)] = maskFiles[static_cast<size_t>(i)];
                    layerHasFile[static_cast<size_t>(i)] = true;
                }
            }
        }

        std::vector<SliceImageR8> maskSlices;
        maskSlices.reserve(static_cast<size_t>(depth));

        int loaded = 0;
        int missing = 0;
        for (int i = 0; i < depth; ++i) {
            if (layerHasFile[static_cast<size_t>(i)]) {
                auto ms = LoadMaskSlice(layerFiles[static_cast<size_t>(i)], width, height, app.resolutionDivisor);
                if (ms.has_value()) {
                    maskSlices.push_back(std::move(ms.value()));
                    ++loaded;
                    continue;
                }
            }

            // Missing mask layer -> fully transparent layer (all zeros).
            SliceImageR8 empty;
            empty.width = width;
            empty.height = height;
            empty.data.resize(static_cast<size_t>(width * height), 0);
            maskSlices.push_back(std::move(empty));
            ++missing;
        }

        GLuint maskTex = BuildMaskTextureArray(maskSlices);
        GpuMaskStack gpuMask;
        gpuMask.name = fs::path(maskFolder).filename().string();
        gpuMask.folder = maskFolder;
        gpuMask.texture = maskTex;
        gpuMask.loadedLayers = loaded;
        gpuMask.missingLayers = missing;

        loadedMasks.push_back(std::move(gpuMask));
    }

    GLuint colorTex = BuildColorTextureArray(colorSlices);

    app.volume.Clear();
    app.volume.colorTex = colorTex;
    app.volume.width = width;
    app.volume.height = height;
    app.volume.depth = depth;
    app.volume.colorFolder = app.colorFolderPath;
    app.volume.masks = std::move(loadedMasks);

    if (app.activeMaskIndex >= static_cast<int>(app.volume.masks.size())) {
        app.activeMaskIndex = app.volume.masks.empty() ? -1 : 0;
    }

    app.status = "Pilha carregada: " + std::to_string(depth) + " slices, " +
        std::to_string(width) + "x" + std::to_string(height) + " px.";
    return true;
}

void DrawScene(const AppState& app, int fbWidth, int fbHeight) {
    glViewport(0, 0, fbWidth, fbHeight);
    glClearColor(0.06f, 0.08f, 0.1f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    if (app.volume.colorTex == 0 || app.volume.depth <= 0 || app.shaderProgram == 0) {
        return;
    }

    // Downsample changes pixel count, so adjust effective in-plane voxel size
    // to preserve physical world scale and proportions.
    const float effectiveVoxelX = app.voxelXmm * static_cast<float>(app.resolutionDivisor);
    const float effectiveVoxelY = app.voxelYmm * static_cast<float>(app.resolutionDivisor);

    const float worldW = static_cast<float>(app.volume.width) * effectiveVoxelX;
    const float worldH = static_cast<float>(app.volume.height) * effectiveVoxelY;
    const float worldD = std::max(1, app.volume.depth - 1) * app.voxelZmm;
    const float radius = 0.5f * std::sqrt(worldW * worldW + worldH * worldH + worldD * worldD);

    const float yaw = app.cameraYaw;
    const float pitch = app.cameraPitch;

    glm::vec3 center(0.0f, 0.0f, 0.0f);
    glm::vec3 eye;
    // Orbit camera with Z as vertical axis.
    eye.x = center.x + app.cameraDistance * std::cos(pitch) * std::cos(yaw);
    eye.y = center.y + app.cameraDistance * std::cos(pitch) * std::sin(yaw);
    eye.z = center.z + app.cameraDistance * std::sin(pitch);

    const glm::mat4 view = glm::lookAt(eye, center, glm::vec3(0.0f, 0.0f, 1.0f));
    const float aspect = fbHeight > 0 ? static_cast<float>(fbWidth) / static_cast<float>(fbHeight) : 1.0f;
    const glm::mat4 proj = glm::perspective(glm::radians(45.0f), aspect, 0.1f, radius * 20.0f + 1000.0f);
    const glm::mat4 vp = proj * view;

    glUseProgram(app.shaderProgram);
    glUniformMatrix4fv(glGetUniformLocation(app.shaderProgram, "uViewProj"), 1, GL_FALSE, glm::value_ptr(vp));
    glUniform2f(glGetUniformLocation(app.shaderProgram, "uPlaneSize"), worldW, worldH);
    glUniform1f(glGetUniformLocation(app.shaderProgram, "uVoxelZ"), app.voxelZmm);
    glUniform1i(glGetUniformLocation(app.shaderProgram, "uSliceCount"), app.volume.depth);
    glUniform1f(glGetUniformLocation(app.shaderProgram, "uMaskOpacity"), app.maskOpacity);

    glUniform1i(glGetUniformLocation(app.shaderProgram, "uColorTex"), 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, app.volume.colorTex);

    bool useMask = false;
    if (app.activeMaskIndex >= 0 && app.activeMaskIndex < static_cast<int>(app.volume.masks.size())) {
        const auto& mask = app.volume.masks[static_cast<size_t>(app.activeMaskIndex)];
        if (mask.texture != 0) {
            useMask = true;
            glUniform1i(glGetUniformLocation(app.shaderProgram, "uMaskTex"), 1);
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D_ARRAY, mask.texture);
        }
    }

    glUniform1i(glGetUniformLocation(app.shaderProgram, "uUseMask"), useMask ? 1 : 0);

    glBindVertexArray(app.vao);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, app.volume.depth);
    glBindVertexArray(0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
}

void DrawUi(AppState& app) {
    ImGui::Begin("Mask Visualizer");

    ImGui::TextWrapped("Carregue a pilha de cor e uma ou mais pilhas de mascara. "
                       "O render usa planos texturizados + alpha dithering.");

    if (ImGui::Button("Selecionar Pilha de Cor")) {
        const auto folder = PickFolderDialog();
        if (folder.has_value()) {
            app.colorFolderPath = *folder;
            LoadVolume(app);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Recarregar")) {
        LoadVolume(app);
    }

    if (!app.colorFolderPath.empty()) {
        ImGui::TextWrapped("Cor: %s", app.colorFolderPath.c_str());
    }

    ImGui::Separator();

    if (ImGui::Button("Adicionar Pilha de Mascara")) {
        const auto folder = PickFolderDialog();
        if (folder.has_value()) {
            app.maskFolders.push_back(*folder);
            LoadVolume(app);
        }
    }

    if (!app.maskFolders.empty()) {
        static int selectedMaskFolder = 0;
        selectedMaskFolder = std::clamp(selectedMaskFolder, 0, static_cast<int>(app.maskFolders.size()) - 1);

        if (ImGui::BeginListBox("Pastas de Mascaras")) {
            for (int i = 0; i < static_cast<int>(app.maskFolders.size()); ++i) {
                const bool selected = i == selectedMaskFolder;
                if (ImGui::Selectable(app.maskFolders[static_cast<size_t>(i)].c_str(), selected)) {
                    selectedMaskFolder = i;
                }
            }
            ImGui::EndListBox();
        }

        if (ImGui::Button("Remover Pilha Selecionada")) {
            app.maskFolders.erase(app.maskFolders.begin() + selectedMaskFolder);
            if (app.maskFolders.empty()) {
                app.activeMaskIndex = -1;
            }
            selectedMaskFolder = std::max(0, selectedMaskFolder - 1);
            LoadVolume(app);
        }
    }

    const std::array<int, 7> divisors = {1, 2, 3, 4, 6, 8, 10};
    std::array<const char*, 7> labels = {
        "1x (original)", "1/2", "1/3", "1/4", "1/6", "1/8", "1/10"
    };

    int currentResIndex = 0;
    for (int i = 0; i < static_cast<int>(divisors.size()); ++i) {
        if (divisors[static_cast<size_t>(i)] == app.resolutionDivisor) {
            currentResIndex = i;
            break;
        }
    }

    if (ImGui::Combo("Reducao de resolucao", &currentResIndex, labels.data(), static_cast<int>(labels.size()))) {
        app.resolutionDivisor = divisors[static_cast<size_t>(currentResIndex)];
        LoadVolume(app);
    }

    ImGui::InputFloat("Voxel X (mm)", &app.voxelXmm, 0.01f, 0.1f, "%.3f");
    ImGui::InputFloat("Voxel Y (mm)", &app.voxelYmm, 0.01f, 0.1f, "%.3f");
    ImGui::InputFloat("Voxel Z (mm)", &app.voxelZmm, 0.01f, 0.1f, "%.3f");

    app.voxelXmm = std::max(0.001f, app.voxelXmm);
    app.voxelYmm = std::max(0.001f, app.voxelYmm);
    app.voxelZmm = std::max(0.001f, app.voxelZmm);

    std::vector<std::string> activeMaskNames;
    activeMaskNames.push_back("Nenhuma");
    for (const auto& m : app.volume.masks) {
        activeMaskNames.push_back(m.name);
    }

    std::vector<const char*> comboNames;
    comboNames.reserve(activeMaskNames.size());
    for (const auto& n : activeMaskNames) {
        comboNames.push_back(n.c_str());
    }

    int comboMaskIndex = app.activeMaskIndex + 1;
    if (ImGui::Combo("Mascara ativa", &comboMaskIndex, comboNames.data(), static_cast<int>(comboNames.size()))) {
        app.activeMaskIndex = comboMaskIndex - 1;
    }

    ImGui::SliderFloat("Opacidade da mascara", &app.maskOpacity, 0.0f, 1.0f, "%.2f");

    ImGui::Separator();
    ImGui::TextWrapped("Status: %s", app.status.c_str());
    ImGui::Text("Slices: %d | Dim: %dx%d", app.volume.depth, app.volume.width, app.volume.height);

    if (app.activeMaskIndex >= 0 && app.activeMaskIndex < static_cast<int>(app.volume.masks.size())) {
        const auto& m = app.volume.masks[static_cast<size_t>(app.activeMaskIndex)];
        ImGui::Text("Mascara ativa: %s | Carregadas: %d | Faltantes: %d",
                    m.name.c_str(), m.loadedLayers, m.missingLayers);
    }

    ImGui::TextWrapped("Controles 3D: botao direito rotaciona, scroll aproxima/afasta.");

    ImGui::End();
}

int main() {
    if (!glfwInit()) {
        std::cerr << "Failed to initialize GLFW\n";
        return 1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    AppState app;

    app.window = glfwCreateWindow(1600, 900, "Mask Visualizer", nullptr, nullptr);
    if (!app.window) {
        std::cerr << "Failed to create GLFW window\n";
        glfwTerminate();
        return 1;
    }

    glfwMakeContextCurrent(app.window);
    glfwSwapInterval(1);
    glfwSetWindowUserPointer(app.window, &app);
    glfwSetScrollCallback(app.window, OnScroll);

    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress))) {
        std::cerr << "Failed to initialize GLAD\n";
        glfwDestroyWindow(app.window);
        glfwTerminate();
        return 1;
    }

    glEnable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);

    app.shaderProgram = BuildShaderProgram("shaders/volume_planes.vert", "shaders/volume_planes.frag");
    if (app.shaderProgram == 0) {
        glfwDestroyWindow(app.window);
        glfwTerminate();
        return 1;
    }

    BuildQuad(app);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    (void)io;
    ImGui::StyleColorsDark();

    if (!ImGui_ImplGlfw_InitForOpenGL(app.window, true)) {
        std::cerr << "Failed to init ImGui GLFW backend\n";
        return 1;
    }
    if (!ImGui_ImplOpenGL3_Init("#version 330")) {
        std::cerr << "Failed to init ImGui OpenGL backend\n";
        return 1;
    }

    while (!glfwWindowShouldClose(app.window)) {
        glfwPollEvents();
        UpdateCameraInput(app);

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        DrawUi(app);

        ImGui::Render();

        int fbW = 0;
        int fbH = 0;
        glfwGetFramebufferSize(app.window, &fbW, &fbH);
        DrawScene(app, fbW, fbH);

        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(app.window);
    }

    app.volume.Clear();

    if (app.vbo != 0) {
        glDeleteBuffers(1, &app.vbo);
    }
    if (app.vao != 0) {
        glDeleteVertexArrays(1, &app.vao);
    }
    if (app.shaderProgram != 0) {
        glDeleteProgram(app.shaderProgram);
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    glfwDestroyWindow(app.window);
    glfwTerminate();
    return 0;
}
