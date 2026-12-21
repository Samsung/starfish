/*
 * Copyright (c) 2026 Samsung Electronics Co., Ltd
 *
 * This library is free software; you can redistribute it and/or modify it under
 * the terms of the GNU Lesser General Public License as published by the Free
 * Software Foundation; either version 2.1 of the License, or (at your option)
 * any later version. This library is distributed without any warranty.
 */
#ifndef __StarfishGLRenderTargetCallbacks__
#define __StarfishGLRenderTargetCallbacks__

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>

namespace Starfish {
struct GLRenderTarget {
    unsigned width;
    unsigned height;
    int clipX;
    int clipY;
    unsigned clipWidth;
    unsigned clipHeight;
    double matrix[9];
    float opacity;
    float color[3];
    unsigned framebuffer;
    bool preserveContents;
    bool sharedLayerTextures = false;
};

struct SoftwareRenderTarget {
    void* pixels;
    size_t stride;
    unsigned width;
    unsigned height;
};

struct GLRenderTargetCallbacks {
    std::function<bool(GLRenderTarget&)> acquire;
    std::function<void(bool)> release;
};
struct CompositorCommandCallbacks {
    std::function<std::function<unsigned()>(unsigned, uintptr_t)>
        prepareTexture;
    std::function<void(const std::function<void()>&)> submit;
};

struct GLFrameCommandCallbacks {
    decltype(CompositorCommandCallbacks::prepareTexture) prepareTexture;
    std::function<void(const std::function<void()>&, bool)> submit;
};

// Borrowed only for the synchronous replay call.
struct GLReplayStorage {
    std::shared_ptr<void>& state;
    void (*&release)(void*);
};

struct GLReplayCallbacks {
    using Replay = std::function<void(GLReplayStorage&)>;
    decltype(CompositorCommandCallbacks::prepareTexture) prepareTexture;
    std::function<std::function<void()>(const Replay&, bool)> submit;
};

struct SoftwareRenderTargetCallbacks {
    std::function<bool(SoftwareRenderTarget&)> acquire;
    std::function<void(bool)> release;
};
} // namespace Starfish

#endif
