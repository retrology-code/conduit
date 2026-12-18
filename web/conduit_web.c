/* WebAssembly exports for the browser front end (web/conduit.js). MIT licence. */
#include "../core/conduit.h"

#define EXPORT(name) __attribute__((export_name(#name)))

static cscene *scene;
static cconfig cfg;
static citem cur;

EXPORT(cw_init)
void cw_init(double aspect, unsigned seed, int classic, int joints, int multiple, double speed, int odds, int rare)
{
    if (scene) conduit_scene_free(scene);
    conduit_default_config(&cfg);
    cfg.rules = classic ? CR_CLASSIC : CR_NT4;
    cfg.joints = (cjoint_mode)joints;
    cfg.multiple = multiple;
    cfg.steps_per_second = (float)speed;
    cfg.rarity_odds = odds > 0 ? odds : 1000;
    cfg.rare = (crare)rare;
    scene = conduit_scene_new(&cfg, aspect, seed);
}

EXPORT(cw_aspect) void cw_aspect(double a) { if (scene) conduit_scene_set_aspect(scene, a); }
EXPORT(cw_tick) void cw_tick(double dt) { if (scene) conduit_scene_tick(scene, dt); }
EXPORT(cw_count) int cw_count(void) { return scene ? conduit_scene_item_count(scene) : 0; }
EXPORT(cw_yaw) float cw_yaw(void) { return scene ? conduit_scene_world_yaw(scene) : 0; }
EXPORT(cw_gen) unsigned cw_gen(void) { return scene ? (unsigned)conduit_scene_generation(scene) : 0; }
EXPORT(cw_item) void cw_item(int i) { conduit_scene_item(scene, i, &cur); }
EXPORT(cw_v) const float *cw_v(void) { return cur.v; }
EXPORT(cw_n) int cw_n(void) { return cur.count; }
EXPORT(cw_bv) const float *cw_bv(void) { return cur.bv; }
EXPORT(cw_bn) int cw_bn(void) { return cur.bcount; }
EXPORT(cw_r) float cw_r(void) { return cur.r; }
EXPORT(cw_g) float cw_g(void) { return cur.g; }
EXPORT(cw_b) float cw_b(void) { return cur.b; }
EXPORT(cw_a) float cw_a(void) { return cur.alpha; }
