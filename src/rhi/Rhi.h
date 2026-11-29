#pragma once

#include <SDL2/SDL.h>

// A small rendering-hardware interface. The first backend is OpenGL ES 2/3,
// sharing SDL's window and GL context; SDL_Renderer keeps the interface until
// terrain and water move over.
namespace RHI {

class Device {
public:
    // Borrow SDL's current GL context. False when the renderer is not GL.
    bool Init(SDL_Window* window);
    void Shutdown();

    // Match the window's drawable size, in physical pixels.
    void Begin(int width, int height);
    // A whole-texture quad, in window pixels. False when the texture cannot
    // be bound or GL reports an error: the caller draws it through SDL.
    bool Draw(SDL_Texture* texture, const SDL_FRect& dst);
    void End();

    bool Ready() const { return ready_; }

private:
    bool ready_ = false;
    SDL_Window* window_ = nullptr;
    unsigned program_ = 0;
    unsigned vbo_ = 0;
    int width_ = 0;
    int height_ = 0;
    int saved_viewport_[4] = {0, 0, 0, 0};
    int saved_scissor_[4] = {0, 0, 0, 0};
    unsigned saved_program_ = 0;
    unsigned saved_vbo_ = 0;
    unsigned saved_texture_ = 0;
    unsigned saved_fbo_ = 0;
    unsigned target_fbo_ = 0;
    unsigned target_tex_ = 0;
    int saved_active_texture_ = 0;
    unsigned char saved_blend_ = 0;
    unsigned char saved_scissor_enable_ = 0;
    int saved_blend_src_ = 0;
    int saved_blend_dst_ = 0;
};

} // namespace RHI
