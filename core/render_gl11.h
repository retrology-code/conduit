/* Conduit fixed-function OpenGL renderer (OpenGL 1.0 calls only). MIT licence. */
#ifndef CONDUIT_RENDER_GL11_H
#define CONDUIT_RENDER_GL11_H
#include "conduit.h"

typedef struct cgl cgl;
cgl *conduit_gl_new(void);          /* call with the GL context current */
void conduit_gl_free(cgl *g);
void conduit_gl_resize(cgl *g, int w, int h);
void conduit_gl_draw(cgl *g, const cscene *s, int metal);

#endif
