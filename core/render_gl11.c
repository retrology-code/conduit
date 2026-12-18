/* Conduit fixed-function OpenGL renderer. Uses only OpenGL 1.0 calls (immediate mode inside
 * display lists, glFrustum, no GLU), so the same file serves OS/2 Warp 4's OpenGL, Linux GLX and
 * the legacy profile on macOS. The caller owns the context and includes the right GL header via
 * CONDUIT_GL_HEADER (defaults to <GL/gl.h>). MIT licence. */
#include "conduit.h"
#include "render_gl11.h"
#ifdef CONDUIT_GL_HEADER
#include CONDUIT_GL_HEADER
#else
#include <GL/gl.h>
#endif
#include <stdlib.h>
#include <math.h>

struct cgl {
    GLuint *lists;      /* one display list per item: body, then brass */
    int nlists, cap;
    int w, h;
};

cgl *conduit_gl_new(void)
{
    cgl *g = (cgl *)calloc(1, sizeof *g);
    return g;
}

static void drop_lists(cgl *g)
{
    int i;
    for (i = 0; i < g->nlists; i++) if (g->lists[i]) glDeleteLists(g->lists[i], 2);
    g->nlists = 0;
}

void conduit_gl_free(cgl *g)
{
    if (!g) return;
    drop_lists(g);
    free(g->lists);
    free(g);
}

void conduit_gl_resize(cgl *g, int w, int h) { g->w = w > 0 ? w : 1; g->h = h > 0 ? h : 1; }

static void tris(const float *v, int n)
{
    int i;
    glBegin(GL_TRIANGLES);
    for (i = 0; i < n; i++, v += 6) { glNormal3f(v[3], v[4], v[5]); glVertex3f(v[0], v[1], v[2]); }
    glEnd();
}

static void background(void)
{
    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glDisable(GL_LIGHTING); glDisable(GL_DEPTH_TEST);
    glBegin(GL_QUADS);
    glColor3f(conduit_bg_bottom[0], conduit_bg_bottom[1], conduit_bg_bottom[2]);
    glVertex2f(-1, -1); glVertex2f(1, -1);
    glColor3f(conduit_bg_top[0], conduit_bg_top[1], conduit_bg_top[2]);
    glVertex2f(1, 1); glVertex2f(-1, 1);
    glEnd();
}

void conduit_gl_draw(cgl *g, const cscene *s, int metal)
{
    static const GLfloat light_pos[4] = { -0.45f, 0.75f, 0.55f, 0.0f };   /* directional, upper left front */
    static const GLfloat fill_pos[4] = { 0.6f, -0.3f, 0.4f, 0.0f };
    static const GLfloat white[4] = { 1, 1, 1, 1 };
    static const GLfloat fill[4] = { 0.25f, 0.27f, 0.32f, 1 };
    static const GLfloat amb[4] = { 0.22f, 0.22f, 0.25f, 1 };
    GLfloat spec[4];
    int i, n = conduit_scene_item_count(s);
    double aspect = (double)g->w / g->h, near_ = 1.0, far_ = 400.0;
    double top = near_ * tan(conduit_scene_fovy() * 3.14159265 / 360.0), right = top * aspect;

    glViewport(0, 0, g->w, g->h);
    glClearColor(conduit_bg_bottom[0], conduit_bg_bottom[1], conduit_bg_bottom[2], 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    background();

    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    glFrustum(-right, right, -top, top, near_, far_);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glLightfv(GL_LIGHT0, GL_POSITION, light_pos);
    glLightfv(GL_LIGHT1, GL_POSITION, fill_pos);
    glTranslatef(0, 0, -conduit_scene_eye_distance());
    glRotatef(conduit_scene_world_yaw(s), 0, 1, 0);

    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL);
    glEnable(GL_LIGHTING); glEnable(GL_LIGHT0); glEnable(GL_LIGHT1);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, white); glLightfv(GL_LIGHT0, GL_SPECULAR, white);
    glLightfv(GL_LIGHT1, GL_DIFFUSE, fill);
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, amb);
    glLightModeli(GL_LIGHT_MODEL_TWO_SIDE, GL_FALSE);   /* normals are explicit and correct; two-sided flips mis-wound caps dark */
    glEnable(GL_NORMALIZE);
    glShadeModel(GL_SMOOTH);
    glEnable(GL_COLOR_MATERIAL);
    glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
    spec[0] = spec[1] = spec[2] = metal ? 0.9f : 0.45f; spec[3] = 1;
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, spec);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, metal ? 60.0f : 28.0f);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    /* Display lists are per item; a screen change empties the scene, so rebuild from scratch. */
    if (n < g->nlists) drop_lists(g);
    if (n > g->cap) {
        int nc = n * 2 + 64;
        GLuint *nl = (GLuint *)realloc(g->lists, (size_t)nc * sizeof(GLuint));
        if (!nl) return;
        g->lists = nl; g->cap = nc;
    }
    for (i = g->nlists; i < n; i++) {
        citem it;
        conduit_scene_item(s, i, &it);
        g->lists[i] = glGenLists(2);
        if (!g->lists[i]) continue;
        glNewList(g->lists[i], GL_COMPILE); tris(it.v, it.count); glEndList();
        glNewList(g->lists[i] + 1, GL_COMPILE); if (it.bcount) tris(it.bv, it.bcount); glEndList();
    }
    g->nlists = n;

    for (i = 0; i < n; i++) {
        citem it;
        conduit_scene_item(s, i, &it);
        if (it.alpha <= 0.001f || !g->lists[i]) continue;
        glColor4f(it.r, it.g, it.b, it.alpha);
        glCallList(g->lists[i]);
        if (it.bcount) {
            glColor4f(conduit_brass_rgb[0], conduit_brass_rgb[1], conduit_brass_rgb[2], it.alpha);
            glCallList(g->lists[i] + 1);
        }
    }
}
