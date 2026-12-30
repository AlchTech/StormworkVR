#include "own_context.hpp"
#include <cstdio>
#include <stdexcept>
#include <vector>

namespace {
constexpr GLenum COLOR0 = 0x8CE0, DEPTH_ATTACHMENT = 0x8D00, RENDERBUFFER = 0x8D41, DEPTH24 = 0x81A6;
void(APIENTRY* glGenFramebuffers)(GLsizei, GLuint*);
void(APIENTRY* glBindFramebuffer)(GLenum, GLuint);
void(APIENTRY* glFramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint);
void(APIENTRY* glGenRenderbuffers)(GLsizei, GLuint*);
void(APIENTRY* glBindRenderbuffer)(GLenum, GLuint);
void(APIENTRY* glRenderbufferStorage)(GLenum, GLenum, GLsizei, GLsizei);
void(APIENTRY* glFramebufferRenderbuffer)(GLenum, GLenum, GLenum, GLuint);
void(APIENTRY* glBlitFramebuffer)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);
}  // namespace

OwnContext::Use::Use(HDC dc, const OwnContext& own) {
    if (own.context_ && wglMakeCurrent(dc, own.context_)) return;
    wglMakeCurrent(dc_, context_);  // un echec retire aussi celui du jeu : il se figeait en quittant SteamVR (essai du 30/12)
    throw std::runtime_error("contexte OpenGL");
}

SIZE OwnContext::window_size(HDC dc) {
    RECT area{};
    GetClientRect(WindowFromDC(dc), &area);
    return {area.right > 0 ? area.right : 1280, area.bottom > 0 ? area.bottom : 720};
}

void OwnContext::create(HDC dc, int width, int height) {
    width_ = width;
    height_ = height;
    context_ = wglCreateContext(dc);
    Use use(dc, *this);
#define LOAD_GL(name) \
    name = reinterpret_cast<decltype(name)>(wglGetProcAddress(#name)); \
    if (!name) throw std::runtime_error("fonction OpenGL manquante : " #name);
    LOAD_GL(glGenFramebuffers) LOAD_GL(glBindFramebuffer) LOAD_GL(glFramebufferTexture2D) LOAD_GL(glBlitFramebuffer)
    LOAD_GL(glGenRenderbuffers) LOAD_GL(glBindRenderbuffer) LOAD_GL(glRenderbufferStorage) LOAD_GL(glFramebufferRenderbuffer)
    glGenFramebuffers(1, &framebuffer_);
    glGenRenderbuffers(1, &depth_);
    glBindRenderbuffer(RENDERBUFFER, depth_);
    glRenderbufferStorage(RENDERBUFFER, DEPTH24, width, height);
    glBindFramebuffer(DRAW, framebuffer_);
    glFramebufferRenderbuffer(DRAW, DEPTH_ATTACHMENT, RENDERBUFFER, depth_);
    glBindFramebuffer(DRAW, 0);
}

void OwnContext::resize(HDC dc, int width, int height) {
    if (width == width_ && height == height_) return;
    width_ = width;
    height_ = height;
    Use use(dc, *this);
    glBindRenderbuffer(RENDERBUFFER, depth_);
    glRenderbufferStorage(RENDERBUFFER, DEPTH24, width, height);
}

void OwnContext::bind(GLenum target, GLuint framebuffer) const { glBindFramebuffer(target, framebuffer); }

void OwnContext::copy_window_to(GLuint texture, SIZE window, SIZE to) const {
    glBindFramebuffer(READ, 0);
    glReadBuffer(GL_BACK);
    glBindFramebuffer(DRAW, framebuffer_);
    glFramebufferTexture2D(DRAW, COLOR0, GL_TEXTURE_2D, texture, 0);
    glBlitFramebuffer(0, 0, window.cx, window.cy, 0, 0, to.cx, to.cy, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    glViewport(0, 0, to.cx, to.cy);
}

void OwnContext::save(const std::wstring& path, SIZE size, bool copied) const {
    const int stride = (size.cx * 3 + 3) & ~3;
    std::vector<BYTE> pixels(size_t(stride) * size.cy);
    glBindFramebuffer(READ, copied ? framebuffer_ : 0);
    glReadBuffer(copied ? COLOR0 : GL_BACK);
    glReadPixels(0, 0, size.cx, size.cy, 0x80E0 /* GL_BGR */, GL_UNSIGNED_BYTE, pixels.data());
    glBindFramebuffer(READ, 0);
    BITMAPFILEHEADER file{0x4D42, DWORD(sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER) + pixels.size()), 0, 0, sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER)};
    BITMAPINFOHEADER info{sizeof(info), size.cx, size.cy, 1, 24, BI_RGB, DWORD(pixels.size())};
    FILE* out = nullptr;
    if (_wfopen_s(&out, path.c_str(), L"wb") || !out) return;
    std::fwrite(&file, sizeof(file), 1, out);
    std::fwrite(&info, sizeof(info), 1, out);
    std::fwrite(pixels.data(), 1, pixels.size(), out);
    std::fclose(out);
}
