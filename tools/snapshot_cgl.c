/* Offscreen snapshot of the GL 1.x renderer on macOS (CGL legacy profile + FBO), for checking
 * pictures without a window. Usage: snapshot_cgl out.ppm [seconds] [seed] [w h] [rules] [odds]
 * Build: see tools/README or project CLAUDE.md. MIT licence. */
#define GL_SILENCE_DEPRECATION 1
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdio.h>
#include <stdlib.h>
#include "../core/conduit.h"
#include "../core/render_gl11.h"

int main(int argc, char **argv)
{
    const char *out = argc > 1 ? argv[1] : "snap.ppm";
    double secs = argc > 2 ? atof(argv[2]) : 20;
    unsigned long seed = argc > 3 ? strtoul(argv[3], 0, 10) : 1;
    int w = argc > 5 ? atoi(argv[4]) : 1280, h = argc > 5 ? atoi(argv[5]) : 720;
    int rules = argc > 6 ? atoi(argv[6]) : 0, odds = argc > 7 ? atoi(argv[7]) : 1000;
    CGLPixelFormatAttribute attrs[] = { kCGLPFAAccelerated, kCGLPFAOpenGLProfile,
        (CGLPixelFormatAttribute)kCGLOGLPVersion_Legacy, (CGLPixelFormatAttribute)0 };
    CGLPixelFormatObj pf; GLint npf; CGLContextObj ctx;
    GLuint fbo, rb[2];
    unsigned char *px; FILE *f; int y;
    cconfig cfg; cscene *sc; cgl *g; double t;

    if (CGLChoosePixelFormat(attrs, &pf, &npf) || !pf) { fprintf(stderr, "no pixel format\n"); return 1; }
    CGLCreateContext(pf, 0, &ctx); CGLSetCurrentContext(ctx);
    glGenFramebuffersEXT(1, &fbo); glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, fbo);
    glGenRenderbuffersEXT(2, rb);
    glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, rb[0]);
    glRenderbufferStorageMultisampleEXT(GL_RENDERBUFFER_EXT, 0, GL_RGBA8, w, h);
    glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_RENDERBUFFER_EXT, rb[0]);
    glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, rb[1]);
    glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, GL_DEPTH_COMPONENT24, w, h);
    glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_DEPTH_ATTACHMENT_EXT, GL_RENDERBUFFER_EXT, rb[1]);

    conduit_default_config(&cfg);
    cfg.rules = rules ? CR_CLASSIC : CR_NT4;
    cfg.rarity_odds = odds; cfg.rare = CRJ_BOTH;
    sc = conduit_scene_new(&cfg, (double)w / h, seed);
    g = conduit_gl_new(); conduit_gl_resize(g, w, h);
    for (t = 0; t < secs; t += 1.0 / 30) conduit_scene_tick(sc, 1.0 / 30);
    conduit_gl_draw(g, sc, 0);
    glFinish();
    px = malloc((size_t)w * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px);
    f = fopen(out, "wb");
    fprintf(f, "P6 %d %d 255\n", w, h);
    for (y = h - 1; y >= 0; y--) fwrite(px + (size_t)y * w * 3, 1, (size_t)w * 3, f);
    fclose(f);
    printf("%s: %d items, yaw %.2f, err 0x%x\n", out, conduit_scene_item_count(sc), conduit_scene_world_yaw(sc), glGetError());
    return 0;
}
