#include "GhostRenderer.hpp"

#ifdef __ANDROID__
#include <GLES3/gl3.h>
#endif

#include <cmath>
#include <vector>

namespace litematica::render {

namespace {

struct Vertex {
    float x, y, z;
    float r, g, b, a;
};

#ifdef __ANDROID__
constexpr const char* kVertSrc = R"(#version 300 es
precision highp float;
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aColor;
uniform mat4 uViewProj;
out vec4 vColor;
void main() {
    gl_Position = uViewProj * vec4(aPos, 1.0);
    vColor = aColor;
}
)";

constexpr const char* kFragSrc = R"(#version 300 es
precision mediump float;
in vec4 vColor;
out vec4 FragColor;
void main() {
    FragColor = vColor;
}
)";

GLuint compileShader(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        glDeleteShader(s);
        return 0;
    }
    return s;
}
#endif

void appendCubeFaces(std::vector<Vertex>& out, float x, float y, float z,
                     float r, float g, float b, float a) {
    // Slightly inset (0.04..0.96) so ghost blocks don't z-fight with placed world blocks.
    const float x0 = x + 0.04f, y0 = y + 0.04f, z0 = z + 0.04f;
    const float x1 = x + 0.96f, y1 = y + 0.96f, z1 = z + 0.96f;

    auto quad = [&](float ax, float ay, float az,
                    float bx, float by, float bz,
                    float cx, float cy, float cz,
                    float dx, float dy, float dz) {
        out.push_back({ax, ay, az, r, g, b, a});
        out.push_back({bx, by, bz, r, g, b, a});
        out.push_back({cx, cy, cz, r, g, b, a});
        out.push_back({ax, ay, az, r, g, b, a});
        out.push_back({cx, cy, cz, r, g, b, a});
        out.push_back({dx, dy, dz, r, g, b, a});
    };

    quad(x0, y0, z1, x1, y0, z1, x1, y1, z1, x0, y1, z1); // +Z
    quad(x1, y0, z0, x0, y0, z0, x0, y1, z0, x1, y1, z0); // -Z
    quad(x1, y0, z1, x1, y0, z0, x1, y1, z0, x1, y1, z1); // +X
    quad(x0, y0, z0, x0, y0, z1, x0, y1, z1, x0, y1, z0); // -X
    quad(x0, y1, z1, x1, y1, z1, x1, y1, z0, x0, y1, z0); // +Y
    quad(x0, y0, z0, x1, y0, z0, x1, y0, z1, x0, y0, z1); // -Y
}

void appendBoxWireframe(std::vector<Vertex>& out,
                        float x0, float y0, float z0,
                        float x1, float y1, float z1,
                        float r, float g, float b, float a) {
    auto edge = [&](float ax, float ay, float az, float bx, float by, float bz) {
        out.push_back({ax, ay, az, r, g, b, a});
        out.push_back({bx, by, bz, r, g, b, a});
    };
    edge(x0, y0, z0, x1, y0, z0); edge(x1, y0, z0, x1, y0, z1);
    edge(x1, y0, z1, x0, y0, z1); edge(x0, y0, z1, x0, y0, z0);
    edge(x0, y1, z0, x1, y1, z0); edge(x1, y1, z0, x1, y1, z1);
    edge(x1, y1, z1, x0, y1, z1); edge(x0, y1, z1, x0, y1, z0);
    edge(x0, y0, z0, x0, y1, z0); edge(x1, y0, z0, x1, y1, z0);
    edge(x1, y0, z1, x1, y1, z1); edge(x0, y0, z1, x0, y1, z1);
}

} // namespace

GhostRenderer::~GhostRenderer() {
    shutdown();
}

bool GhostRenderer::ensurePrograms() {
#ifdef __ANDROID__
    if (initialized_) return program_ != 0;
    initialized_ = true;

    GLuint vs = compileShader(GL_VERTEX_SHADER, kVertSrc);
    GLuint fs = compileShader(GL_FRAGMENT_SHADER, kFragSrc);
    if (!vs || !fs) return false;

    program_ = glCreateProgram();
    glAttachShader(program_, vs);
    glAttachShader(program_, fs);
    glLinkProgram(program_);
    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint linked = 0;
    glGetProgramiv(program_, GL_LINK_STATUS, &linked);
    if (!linked) {
        glDeleteProgram(program_);
        program_ = 0;
        return false;
    }

    loc_mvp_ = glGetUniformLocation(program_, "uViewProj");
    glGenBuffers(1, &vbo_);
    glGenBuffers(1, &line_vbo_);
    return true;
#else
    return false;
#endif
}

void GhostRenderer::shutdown() {
#ifdef __ANDROID__
    if (vbo_) { glDeleteBuffers(1, &vbo_); vbo_ = 0; }
    if (line_vbo_) { glDeleteBuffers(1, &line_vbo_); line_vbo_ = 0; }
    if (program_) { glDeleteProgram(program_); program_ = 0; }
    initialized_ = false;
#endif
}

void GhostRenderer::draw(const pl::render::RenderContext& ctx,
                         const SchematicPlacement& placement,
                         float ghostAlpha,
                         bool drawWireframe,
                         int maxDistanceBlocks) {
#ifdef __ANDROID__
    if (!placement.visible || !placement.hasSchematic() || !ctx.hasViewProjection) return;
    if (!ensurePrograms()) return;

    const float maxDistSq = static_cast<float>(maxDistanceBlocks * maxDistanceBlocks);
    const auto blocks = placement.collectVisibleBlocks();
    if (blocks.empty()) return;

    std::vector<Vertex> tris;
    std::vector<Vertex> lines;
    tris.reserve(std::min<size_t>(blocks.size(), 8192) * 36);

    for (const auto& pb : blocks) {
        if (ctx.hasCameraPosition) {
            const float dx = static_cast<float>(pb.world_pos.x) + 0.5f - ctx.cameraPosition.x;
            const float dy = static_cast<float>(pb.world_pos.y) + 0.5f - ctx.cameraPosition.y;
            const float dz = static_cast<float>(pb.world_pos.z) + 0.5f - ctx.cameraPosition.z;
            if ((dx * dx + dy * dy + dz * dz) > maxDistSq) continue;
        }
        const uint32_t rgb = pb.entry->color_rgb;
        const float r = static_cast<float>((rgb >> 16) & 0xFF) / 255.0f;
        const float g = static_cast<float>((rgb >> 8) & 0xFF) / 255.0f;
        const float b = static_cast<float>(rgb & 0xFF) / 255.0f;

        appendCubeFaces(tris,
                        static_cast<float>(pb.world_pos.x),
                        static_cast<float>(pb.world_pos.y),
                        static_cast<float>(pb.world_pos.z),
                        r, g, b, ghostAlpha);

        if (drawWireframe) {
            appendBoxWireframe(lines,
                               static_cast<float>(pb.world_pos.x) + 0.03f,
                               static_cast<float>(pb.world_pos.y) + 0.03f,
                               static_cast<float>(pb.world_pos.z) + 0.03f,
                               static_cast<float>(pb.world_pos.x) + 0.97f,
                               static_cast<float>(pb.world_pos.y) + 0.97f,
                               static_cast<float>(pb.world_pos.z) + 0.97f,
                               0.25f, 0.85f, 1.0f, 0.80f);
        }
    }

    // Draw bounding box of first region
    for (const auto& reg : placement.schematic().regions) {
        BlockPos p0 = placement.transformLocalToWorld(reg, 0, 0, 0);
        BlockPos p1 = placement.transformLocalToWorld(reg, reg.dimX() - 1, reg.dimY() - 1, reg.dimZ() - 1);
        float minX = static_cast<float>(std::min(p0.x, p1.x));
        float minY = static_cast<float>(std::min(p0.y, p1.y));
        float minZ = static_cast<float>(std::min(p0.z, p1.z));
        float maxX = static_cast<float>(std::max(p0.x, p1.x) + 1);
        float maxY = static_cast<float>(std::max(p0.y, p1.y) + 1);
        float maxZ = static_cast<float>(std::max(p0.z, p1.z) + 1);
        appendBoxWireframe(lines, minX, minY, minZ, maxX, maxY, maxZ, 0.1f, 0.95f, 1.0f, 0.95f);
    }

    GLboolean prevBlend = glIsEnabled(GL_BLEND);
    GLboolean prevDepth = glIsEnabled(GL_DEPTH_TEST);
    GLboolean prevDepthMask = GL_TRUE;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &prevDepthMask);

    glUseProgram(program_);
    glUniformMatrix4fv(loc_mvp_, 1, GL_FALSE, ctx.viewProjection.m);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);

    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);

    if (!tris.empty()) {
        glBindBuffer(GL_ARRAY_BUFFER, vbo_);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(tris.size() * sizeof(Vertex)),
                     tris.data(), GL_DYNAMIC_DRAW);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(0));
        glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(12));
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(tris.size()));
    }

    if (!lines.empty()) {
        glBindBuffer(GL_ARRAY_BUFFER, line_vbo_);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(lines.size() * sizeof(Vertex)),
                     lines.data(), GL_DYNAMIC_DRAW);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(0));
        glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(12));
        glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(lines.size()));
    }

    glDisableVertexAttribArray(0);
    glDisableVertexAttribArray(1);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    glDepthMask(prevDepthMask);
    if (!prevDepth) glDisable(GL_DEPTH_TEST);
    if (!prevBlend) glDisable(GL_BLEND);
#else
    (void)ctx; (void)placement; (void)ghostAlpha; (void)drawWireframe; (void)maxDistanceBlocks;
#endif
}

} // namespace litematica::render
