/* Conduit portable core: the growth engine (docs/SPEC.md §4–§7, §13), the geometry for each
 * piece, and the screen sequencing (grow, hold, fade, turn 9.73°). Plain C89-compatible C99
 * subset so it builds with OpenWatcom for OS/2, gcc/clang for Linux and macOS, and Emscripten.
 * No rendering API here: a backend asks for the visible pieces and draws their triangles.
 * MIT licence, see LICENSE. */
#ifndef CONDUIT_H
#define CONDUIT_H

#ifdef __cplusplus
extern "C" {
#endif

/* Directions in opposite pairs, spec §4: +X -X +Y -Y +Z -Z. */
enum { CD_PX, CD_NX, CD_PY, CD_NY, CD_PZ, CD_NZ, CD_NONE = -1 };

typedef enum { CJ_ELBOW, CJ_BALL, CJ_VALVE, CJ_TEAPOT } cjoint;
typedef enum { CP_START, CP_STRAIGHT, CP_TURN, CP_END } cpiece_kind;
typedef enum { CR_NT4, CR_CLASSIC } crules;            /* NT 4.0 rules, or NT 3.51 (spec §13) */
typedef enum { CM_ELBOW, CM_BALL, CM_MIXED, CM_CYCLE } cjoint_mode;
typedef enum { CRJ_TEAPOT, CRJ_VALVE, CRJ_BOTH } crare;

typedef struct {
    int multiple;        /* several pipes at once (NT 4.0 rules only) */
    int max_at_once;     /* 2..8 */
    cjoint_mode joints;
    crules rules;
    int rarity_odds;     /* 1-in-N rare joint in Mixed; spec §6 says 1000 */
    crare rare;
    float steps_per_second;
    int metal;           /* finish: 0 enamel, 1 metal (backends may use it for specular) */
} cconfig;

void conduit_default_config(cconfig *c);

/* ---- Engine ---------------------------------------------------------------------------- */

typedef struct {
    cpiece_kind kind;
    int x, y, z;         /* the node this piece is drawn at */
    int din, dout;       /* incoming / outgoing direction (CD_NONE when not applicable) */
    cjoint joint;        /* for CP_TURN */
    int pipe, material;
} cevent;

typedef struct cscreen cscreen;

/* A screen of growth on an nx*ny*nz grid. cycle_index picks the joint type in Cycle mode. */
cscreen *conduit_screen_new(int nx, int ny, int nz, const cconfig *cfg, int cycle_index,
                            unsigned long seed_hi, unsigned long seed_lo);
void conduit_screen_free(cscreen *s);
/* Grow every live pipe one node. Writes up to max events; returns how many. */
int conduit_screen_step(cscreen *s, cevent *out, int max);
int conduit_screen_finished(const cscreen *s);
int conduit_screen_free_nodes(const cscreen *s);
int conduit_screen_pipes_drawn(const cscreen *s);
int conduit_screen_is_chase(const cscreen *s);
void conduit_grid_for_aspect(double aspect, int *nx, int *ny, int *nz);

/* ---- Geometry -------------------------------------------------------------------------- */

/* Interleaved non-indexed triangles: x y z nx ny nz per vertex. */
typedef struct { float *v; int count, cap; } cmesh;

void conduit_mesh_init(cmesh *m);
void conduit_mesh_free(cmesh *m);
/* Append the triangles for one piece. Brass parts (the valve wheel) go to `brass`. */
void conduit_piece_geometry(const cevent *e, int nx, int ny, int nz, cmesh *body, cmesh *brass);

/* ---- Scene: the screensaver as a whole -------------------------------------------------- */

typedef struct {
    const float *v; int count;     /* triangles of the body, in world units */
    const float *bv; int bcount;   /* brass triangles (may be 0) */
    float r, g, b, alpha;          /* enamel colour, 0..1, and fade */
} citem;

typedef struct cscene cscene;

cscene *conduit_scene_new(const cconfig *cfg, double aspect, unsigned long seed);
void conduit_scene_free(cscene *s);
void conduit_scene_set_aspect(cscene *s, double aspect);  /* takes effect next screen */
void conduit_scene_tick(cscene *s, double dt_seconds);
int conduit_scene_item_count(const cscene *s);
void conduit_scene_item(const cscene *s, int i, citem *out);
/* Camera: eye on +Z looking at the origin; world turned about Y by this many degrees. */
float conduit_scene_world_yaw(const cscene *s);
float conduit_scene_eye_distance(void);   /* 75 units, spec §4 */
float conduit_scene_fovy(void);           /* 90 degrees, spec §4 */
/* Monotonic counter bumped when items are added or removed, so backends can cache. */
unsigned long conduit_scene_generation(const cscene *s);

extern const unsigned long conduit_palette[16];
extern const float conduit_brass_rgb[3];
extern const float conduit_bg_top[3], conduit_bg_bottom[3];

#ifdef __cplusplus
}
#endif
#endif
