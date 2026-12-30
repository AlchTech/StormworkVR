// Contexte OpenGL separe de celui du jeu, dont l'etat reste ainsi intact. Partage par les deux casques.
#pragma once
#include <windows.h>
#include <GL/gl.h>
#include <string>

class OwnContext {
public:
    static constexpr GLenum READ = 0x8CA8, DRAW = 0x8CA9;
    void create(HDC dc, int width, int height);
    void resize(HDC dc, int width, int height);  // la fenetre du jeu a change
    HGLRC handle() const { return context_; }
    // Rend notre contexte actif le temps d'un bloc, puis remet celui du jeu.
    class Use {
        HDC dc_ = wglGetCurrentDC();
        HGLRC context_ = wglGetCurrentContext();
    public:
        Use(HDC dc, const OwnContext& own);
        ~Use() { wglMakeCurrent(dc_, context_); }
        Use(const Use&) = delete;
        Use& operator=(const Use&) = delete;
    };
    void bind(GLenum target, GLuint framebuffer) const;
    void copy_window_to(GLuint texture, SIZE window, SIZE to) const;  // laisse l'image de destination prete a dessiner
    // Ecrit en BMP l'image en cours : celle du casque apres copy_window_to, ou celle de la fenetre.
    void save(const std::wstring& path, SIZE size, bool copied) const;
    static SIZE window_size(HDC dc);
private:
    HGLRC context_ = nullptr;
    GLuint framebuffer_ = 0, depth_ = 0;
    int width_ = 0, height_ = 0;
};
