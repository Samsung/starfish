/*
 * Copyright (c) 2026 Samsung Electronics Co., Ltd.
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */
#ifndef __StarfishCairoRecording__
#define __StarfishCairoRecording__

#include <cairo.h>

namespace Starfish {
class WebView;
class Canvas;
class Compositor;

Canvas* createCairoRecordingCanvas(WebView*, cairo_surface_t*, int, int);
Compositor* createCairoRecordingCompositor(WebView*, cairo_surface_t*, int,
                                           int);
} // namespace Starfish
#endif
