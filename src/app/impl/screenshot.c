// LLM maintained
#include "app/screenshot.h"

// this file is compiled as Objective-C on macOS, like everything which uses the sokol headers
#if defined(SOKOL_METAL)
#include <stdio.h>
#include <stdint.h>
#import <Metal/Metal.h>
#include "sokol_app.h"

static struct {
    sg_image color;
    sg_pass pass;
} state;

const sg_pass* screenshot_pass(void) {
    const sg_environment_defaults env = sg_query_desc().environment.defaults;
    state.color = sg_make_image(&(sg_image_desc){
        .usage.color_attachment = true,
        .width = sapp_width(),
        .height = sapp_height(),
        .pixel_format = env.color_format,
        .sample_count = env.sample_count,
        .label = "screenshot-color",
    });
    const sg_image depth = sg_make_image(&(sg_image_desc){
        .usage.depth_stencil_attachment = true,
        .width = sapp_width(),
        .height = sapp_height(),
        .pixel_format = env.depth_format,
        .sample_count = env.sample_count,
        .label = "screenshot-depth",
    });
    state.pass = (sg_pass){
        .attachments = {
            .colors[0] = sg_make_view(&(sg_view_desc){
                .color_attachment.image = state.color,
                .label = "screenshot-color",
            }),
            .depth_stencil = sg_make_view(&(sg_view_desc){
                .depth_stencil_attachment.image = depth,
                .label = "screenshot-depth",
            }),
        },
        .label = "screenshot-pass",
    };
    return &state.pass;
}

void screenshot_write(const char* path) {
    const NSUInteger w = (NSUInteger)sapp_width(), h = (NSUInteger)sapp_height();
    // the texture isn't visible for the CPU, so it's copied into a buffer first
    id<MTLDevice> device = (__bridge id<MTLDevice>)sg_mtl_device();
    id<MTLCommandQueue> queue = (__bridge id<MTLCommandQueue>)sg_mtl_command_queue();
    const sg_mtl_image_info info = sg_mtl_query_image_info(state.color);
    id<MTLTexture> tex = (__bridge id<MTLTexture>)info.tex[info.active_slot];
    id<MTLBuffer> buf = [device newBufferWithLength:w * h * 4 options:MTLResourceStorageModeShared];
    id<MTLCommandBuffer> cmd = [queue commandBuffer];
    id<MTLBlitCommandEncoder> blit = [cmd blitCommandEncoder];
    [blit copyFromTexture:tex
        sourceSlice:0
        sourceLevel:0
        sourceOrigin:MTLOriginMake(0, 0, 0)
        sourceSize:MTLSizeMake(w, h, 1)
        toBuffer:buf
        destinationOffset:0
        destinationBytesPerRow:w * 4
        destinationBytesPerImage:w * h * 4];
    [blit endEncoding];
    [cmd commit];
    [cmd waitUntilCompleted];
    FILE* f = fopen(path, "wb");
    if (f) {
        // BGRA, the first row is at the top
        const uint8_t header[18] = {
            [2] = 2,   [12] = (uint8_t)w, [13] = (uint8_t)(w >> 8), [14] = (uint8_t)h, [15] = (uint8_t)(h >> 8),
            [16] = 32, [17] = 0x20,
        };
        fwrite(header, 1, sizeof(header), f);
        fwrite([buf contents], 4, w * h, f);
        fclose(f);
    }
#if !__has_feature(objc_arc)
    [buf release];
#endif
}
#else
const sg_pass* screenshot_pass(void) {
    return 0;
}

void screenshot_write(const char* path) {
    (void)path;
}
#endif
