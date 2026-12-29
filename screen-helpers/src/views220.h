/* views.h - where the per-head round filament icons live in /usr/bin/gui (sha256 bd2d80e9...).
 * Found by dumping the live LVGL object tree of the unmodified program under emulation and by the
 * code that stores those objects (see ADDRESSES.md). Two screens only:
 *   home strip      (home_view.c)            state block H = 0x26e3ab0
 *   Filament screen (filament_view.c root + filament_extruder_view.c panel)
 *                                             panel state E = 0x26e7bc0, filament_view root slot 0x26ed730
 * The panel of filament_extruder_view.c is also re-parented into the loading/unloading screens;
 * those are excluded by requiring its parent to be the Filament screen's root. */
#define MAX_SLOTS 8
#define ACE_GAP_Y 0

#define H_BASE        0x2682c00
#define H_STRIP       0x018      /* obj [120,52 350x82] holding the four icons */
#define H_TYPE0       0x0a0      /* type labels "PLA" ... head 1..4, +8 each */
#define H_CIRCLE0     0x1d0      /* canvas 36x36 round icon, head 1..4, +8 each */
#define E_BASE        0x2686d10
#define E_PANEL       0x2a0      /* obj [0,48 480x150] */
static const int E_HEAD[4] = { 0x8, 0x0, 0x10, 0x18 };  /* toolhead images, head 1..4 (x=55,153,251,349) */
#define FV_ROOT_SLOT  0x268c8a0  /* filament_view.c root object */
#define FONT_ROBOTO_MEDIUM_10 0x2681950
#define FONT_ROBOTO_MEDIUM_12 0x26813e0
#define LV_STYLE_TEXT_COLOR 88
#define LV_OBJ_FLAG_FLOATING (1u << 18)

typedef struct { lv_obj_t *anchor; lv_obj_t *color_from; const void *font; int head; int slot; } head_anchor_t;

static void *gptr(uintptr_t off) { return *(void **)(gbase + off); }

static int visible_on_active(lv_obj_t *o)
{
    lv_obj_t *scr = L.screen_active_of(0);
    if (!o || !scr) return 0;
    for (int d = 0; o && d < 32; d++) {
        if (L.has_flag(o, LV_OBJ_FLAG_HIDDEN)) return 0;
        lv_obj_t *p = L.get_parent(o);
        if (!p) return o == scr;
        o = p;
    }
    return 0;
}

static int class_is(lv_obj_t *o, const char *name) { return strcmp(class_name(o), name) == 0; }

static lv_obj_t *child_of_class(lv_obj_t *o, const char *cls, int want_non_digit_label)
{
    uint32_t n = L.get_child_count(o);
    for (uint32_t i = 0; i < n && i < 32; i++) {
        lv_obj_t *c = L.get_child(o, (int32_t)i);
        if (!c || !class_is(c, cls)) continue;
        if (want_non_digit_label) {
            const char *t = L.label_get_text(c);
            if (!t || (t[0] >= '0' && t[0] <= '9' && t[1] == 0)) continue;
            if (strcmp(t, "ACE") == 0) continue;
        }
        return c;
    }
    return 0;
}

static int find_head_anchors(head_anchor_t *out, int max)
{
    int n = 0;
    /* home strip */
    lv_obj_t *strip = gptr(H_BASE + H_STRIP);
    if (strip && visible_on_active(strip)) {
        for (int h = 0; h < 4 && n < max; h++) {
            lv_obj_t *c = gptr(H_BASE + H_CIRCLE0 + 8 * h);
            if (!c || L.get_parent(c) != strip || L.has_flag(c, LV_OBJ_FLAG_HIDDEN)) continue;
            out[n].anchor = c; out[n].color_from = gptr(H_BASE + H_TYPE0 + 8 * h);
            out[n].font = gptr(FONT_ROBOTO_MEDIUM_10); out[n].head = h; out[n].slot = h; n++;
        }
    }
    /* Filament screen */
    lv_obj_t *panel = gptr(E_BASE + E_PANEL), *root = gptr(FV_ROOT_SLOT);
    if (panel && root && L.get_parent(panel) == root && visible_on_active(panel)) {
        for (int h = 0; h < 4 && n < max; h++) {
            lv_obj_t *img = gptr(E_BASE + E_HEAD[h]);
            if (!img || L.get_parent(img) != panel || L.has_flag(img, LV_OBJ_FLAG_HIDDEN)) continue;
            lv_obj_t *c = child_of_class(img, "canvas", 0);
            if (!c) continue;
            out[n].anchor = c; out[n].color_from = child_of_class(img, "label", 1);
            out[n].font = gptr(FONT_ROBOTO_MEDIUM_12); out[n].head = h; out[n].slot = 4 + h; n++;
        }
    }
    return n;
}
