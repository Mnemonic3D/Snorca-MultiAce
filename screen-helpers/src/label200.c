/* libace-label.so - shows "ACE" under a toolhead's round filament icon on the Snapmaker U1's own
 * touch screen, for every head that multiACE drives from a connected ACE unit.
 *
 * Loaded into the stock screen program (/usr/bin/gui) by LD_PRELOAD from an lmd hook.
 * It never changes /usr/bin/gui on disk, never writes to Moonraker/Klipper, sends no G-code and
 * never touches print_task_config or any filament field.  Read-only: one Moonraker subscription
 * to the `ace` object.
 *
 * Safety gates (any one fails -> the library does nothing at all):
 *   1. kill switch file  /home/lava/printer_data/config/extended/ace-label.disabled  (checked at
 *      start and every cycle; creating it while running removes the labels and stops)
 *   2. /proc/self/exe must be the exact screen program it was built for (SHA-256 below)
 *   3. Two GUI crashes while this helper is active disable it until reboot.
 */
#include "../common/mini.h"

#define GUI_SHA256 "bd2d80e9084c6709161fd9ca4130f06c57e89b00ffa596bc6c5706c4f1aebda4"

/* Firmware paths */
static const char *P_KILL  = "/home/lava/printer_data/config/extended/ace-label.disabled";


static const char *P_SOCK  = "/home/lava/printer_data/comms/moonraker.sock";
static const char *P_EXE   = "/proc/self/exe";


/* ---------------------------------------------------------------- libc bits not in mini.h */
struct k_sigaction { void (*handler)(int); unsigned long mask[16]; int flags; void (*restorer)(void); };
int sigaction(int sig, const struct k_sigaction *act, struct k_sigaction *old);
int raise(int sig);
unsigned long getauxval(unsigned long type);
#define AT_PHDR 3
#define SA_NODEFER   0x40000000
#define SA_RESETHAND 0x80000000

/* ---------------------------------------------------------------- logging */
#include "../common/diagnostics.h"

/* ---------------------------------------------------------------- SHA-256 (FIPS 180-4) */
typedef struct { uint32_t h[8]; uint64_t len; uint8_t buf[64]; size_t n; } sha256_t;
static const uint32_t K256[64] = {
 0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,
 0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
 0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,
 0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
 0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,
 0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
#define ROR(x,n) (((x)>>(n))|((x)<<(32-(n))))
static void sha_block(sha256_t *s, const uint8_t *p)
{
    uint32_t w[64], a,b,c,d,e,f,g,h;
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[4*i]<<24 | (uint32_t)p[4*i+1]<<16 | (uint32_t)p[4*i+2]<<8 | p[4*i+3];
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = ROR(w[i-15],7) ^ ROR(w[i-15],18) ^ (w[i-15]>>3), s1 = ROR(w[i-2],17) ^ ROR(w[i-2],19) ^ (w[i-2]>>10);
        w[i] = w[i-16] + s0 + w[i-7] + s1;
    }
    a=s->h[0];b=s->h[1];c=s->h[2];d=s->h[3];e=s->h[4];f=s->h[5];g=s->h[6];h=s->h[7];
    for (int i = 0; i < 64; i++) {
        uint32_t t1 = h + (ROR(e,6)^ROR(e,11)^ROR(e,25)) + ((e&f)^(~e&g)) + K256[i] + w[i];
        uint32_t t2 = (ROR(a,2)^ROR(a,13)^ROR(a,22)) + ((a&b)^(a&c)^(b&c));
        h=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
    }
    s->h[0]+=a;s->h[1]+=b;s->h[2]+=c;s->h[3]+=d;s->h[4]+=e;s->h[5]+=f;s->h[6]+=g;s->h[7]+=h;
}
static void sha_init(sha256_t *s)
{
    static const uint32_t iv[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    memcpy(s->h, iv, sizeof iv); s->len = 0; s->n = 0;
}
static void sha_update(sha256_t *s, const uint8_t *p, size_t n)
{
    s->len += n;
    while (n) {
        size_t k = 64 - s->n; if (k > n) k = n;
        memcpy(s->buf + s->n, p, k); s->n += k; p += k; n -= k;
        if (s->n == 64) { sha_block(s, s->buf); s->n = 0; }
    }
}
static void sha_final_hex(sha256_t *s, char out[65])
{
    uint64_t bits = s->len * 8; uint8_t pad = 0x80, z = 0;
    sha_update(s, &pad, 1);
    while (s->n != 56) sha_update(s, &z, 1);
    uint8_t L[8]; for (int i = 0; i < 8; i++) L[i] = (uint8_t)(bits >> (56 - 8*i));
    sha_update(s, L, 8);
    static const char hx[] = "0123456789abcdef";
    for (int i = 0; i < 8; i++) for (int j = 0; j < 4; j++) {
        uint8_t v = (uint8_t)(s->h[i] >> (24 - 8*j));
        out[i*8+j*2] = hx[v>>4]; out[i*8+j*2+1] = hx[v&15];
    }
    out[64] = 0;
}
static int file_sha256(const char *path, char out[65])
{
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    sha256_t s; sha_init(&s);
    uint8_t *b = malloc(65536); if (!b) { close(fd); return -1; }
    ssize_t r;
    while ((r = read(fd, b, 65536)) > 0) sha_update(&s, b, (size_t)r);
    free(b); close(fd);
    if (r < 0) return -1;
    sha_final_hex(&s, out);
    return 0;
}

/* ---------------------------------------------------------------- small file helpers */
static int file_exists(const char *p) { return access(p, 0) == 0; }
static void install_crash_handlers(void)
{
    static const int sigs[] = {4 /*ILL*/, 5 /*TRAP*/, 6 /*ABRT*/, 7 /*BUS*/, 8 /*FPE*/, 11 /*SEGV*/};
    for (unsigned i = 0; i < sizeof sigs / sizeof *sigs; i++) {
        struct k_sigaction sa; memset(&sa, 0, sizeof sa);
        sa.handler = crash_handler; sa.flags = SA_RESETHAND | SA_NODEFER;
        sigaction(sigs[i], &sa, 0);
    }
    crash_armed = 1;
}

/* ---------------------------------------------------------------- the screen program's LVGL (v9.2.0)
 * Offsets inside /usr/bin/gui (sha256 GUI_SHA256). Evidence for each: see ADDRESSES.md. */
typedef void lv_obj_t;
typedef struct { int32_t x1, y1, x2, y2; } lv_area_t;
typedef void (*lv_timer_cb_t)(void *timer);
typedef void (*lv_event_cb_t)(void *e);

#define OFF_lv_lock                    0x06cfb0
#define OFF_lv_unlock                  0x06cfd0
#define OFF_lv_timer_create            0x079ed0
#define OFF_lv_obj_get_parent          0x07fcc0
#define OFF_lv_obj_get_screen          0x07fd90
#define OFF_lv_obj_get_child           0x080030
#define OFF_lv_obj_get_child_count     0x0803d0
#define OFF_lv_obj_delete              0x080bc0
#define OFF_lv_obj_add_event_cb        0x0866c0
#define OFF_lv_obj_get_coords          0x088e00
#define OFF_lv_obj_align_to            0x08beb0
#define OFF_lv_obj_remove_flag         0x08d240
#define OFF_lv_obj_has_flag            0x08db00
#define OFF_lv_obj_add_flag            0x08e930
#define OFF_lv_obj_set_style_text_color 0x08f710
#define OFF_lv_obj_set_style_text_font  0x08f760
#define OFF_lv_obj_get_style_prop      0x0913e0
#define OFF_lv_label_create            0x0e3e30
#define OFF_lv_label_get_text          0x0e4080
#define OFF_lv_label_set_text          0x0e56a0
#define OFF_lv_display_get_screen_active 0x0f8140
#define OFF_lv_label_class             0x69e7b8   /* data: const lv_obj_class_t lv_label_class */
#define OFF_GOT_lv_global              0x69ff40   /* GOT slot holding &lv_global */
#define LVG_disp_default               0x28       /* lv_global_t.disp_default */
#define OBJCLASS_name                  0x28       /* lv_obj_class_t.name (LV_USE_OBJ_PROPERTY=0) */
/* code bytes checked at start in addition to the whole-file hash */
#define CHECK_OFF_label_create 0x0e3e30
static const uint32_t CHECK_label_create[4] = {0xa9be7bfd, 0xaa0003e1, 0xf0002dc2, 0x910003fd};

#define LV_OBJ_FLAG_HIDDEN 1u
#define LV_OBJ_FLAG_CLICKABLE (1u << 1)
#define LV_ALIGN_OUT_BOTTOM_MID 15
#define LV_STYLE_TEXT_FONT 90
#define LV_EVENT_DELETE 38

static uintptr_t gbase;
static struct {
    void (*lock)(void); void (*unlock)(void);
    void *(*timer_create)(lv_timer_cb_t, uint32_t, void *);
    lv_obj_t *(*get_parent)(lv_obj_t *); lv_obj_t *(*get_screen)(lv_obj_t *);
    lv_obj_t *(*get_child)(lv_obj_t *, int32_t); uint32_t (*get_child_count)(lv_obj_t *);
    void (*del)(lv_obj_t *);
    void *(*add_event_cb)(lv_obj_t *, lv_event_cb_t, int, void *);
    void (*get_coords)(lv_obj_t *, lv_area_t *);
    void (*align_to)(lv_obj_t *, lv_obj_t *, int, int32_t, int32_t);
    void (*remove_flag)(lv_obj_t *, uint32_t); bool (*has_flag)(lv_obj_t *, uint32_t);
    void (*add_flag)(lv_obj_t *, uint32_t);
    void (*set_text_color)(lv_obj_t *, uint32_t, uint32_t);
    void (*set_text_font)(lv_obj_t *, const void *, uint32_t);
    uint64_t (*get_style_prop)(lv_obj_t *, uint32_t, uint32_t);
    lv_obj_t *(*label_create)(lv_obj_t *); const char *(*label_get_text)(lv_obj_t *);
    void (*label_set_text)(lv_obj_t *, const char *);
    lv_obj_t *(*screen_active_of)(void *disp);
    const void *label_class;
    void **lv_global_slot;
} L;

static void bind_lvgl(void)
{
#define B(f, o) *(void **)&L.f = (void *)(gbase + (o))
    B(lock, OFF_lv_lock); B(unlock, OFF_lv_unlock); B(timer_create, OFF_lv_timer_create);
    B(get_parent, OFF_lv_obj_get_parent); B(get_screen, OFF_lv_obj_get_screen);
    B(get_child, OFF_lv_obj_get_child); B(get_child_count, OFF_lv_obj_get_child_count);
    B(del, OFF_lv_obj_delete); B(add_event_cb, OFF_lv_obj_add_event_cb);
    B(get_coords, OFF_lv_obj_get_coords); B(align_to, OFF_lv_obj_align_to);
    B(remove_flag, OFF_lv_obj_remove_flag); B(has_flag, OFF_lv_obj_has_flag); B(add_flag, OFF_lv_obj_add_flag);
    B(set_text_color, OFF_lv_obj_set_style_text_color); B(set_text_font, OFF_lv_obj_set_style_text_font);
    B(get_style_prop, OFF_lv_obj_get_style_prop);
    B(label_create, OFF_lv_label_create); B(label_get_text, OFF_lv_label_get_text); B(label_set_text, OFF_lv_label_set_text);
    B(screen_active_of, OFF_lv_display_get_screen_active);
#undef B
    L.label_class = (const void *)(gbase + OFF_lv_label_class);
    L.lv_global_slot = (void **)(gbase + OFF_GOT_lv_global);
}
static void *lv_global(void) { return *L.lv_global_slot; }
static void *disp_default(void) { char *g = lv_global(); return g ? *(void **)(g + LVG_disp_default) : 0; }
static const void *obj_class(lv_obj_t *o) { return *(const void **)o; }
static const char *class_name(lv_obj_t *o)
{
    const char *c = obj_class(o); const char *n = c ? *(const char **)(c + OBJCLASS_name) : 0;
    return n ? n : "?";
}
static int is_label(lv_obj_t *o) { return obj_class(o) == L.label_class; }

/* ---------------------------------------------------------------- shared state from Moonraker */
static pthread_mutex_t st_mx = PTHREAD_MUTEX_INITIALIZER;
static struct {
    int valid;              /* 1 when the ace object has been read since the last (re)connect */
    unsigned heads_mask;    /* bit h = head h is in ace_heads */
    int head_ace[4];        /* -1 = unknown */
    unsigned connected;     /* bit i = aces[i].connected */
    int have_heads, have_map, have_aces;
    unsigned seq;
} S = { 0, 0, {-1,-1,-1,-1}, 0, 0, 0, 0, 0 };

static unsigned wanted_mask(void)
{
    unsigned m = 0;
    pthread_mutex_lock(&st_mx);
    if (S.valid && S.have_heads && S.have_map && S.have_aces)
        for (int h = 0; h < 4; h++)
            if ((S.heads_mask >> h & 1) && S.head_ace[h] >= 0 && S.head_ace[h] < 32 && (S.connected >> S.head_ace[h] & 1))
                m |= 1u << h;
    pthread_mutex_unlock(&st_mx);
    return m;
}

/* ---------------------------------------------------------------- tiny JSON reader (navigation only) */
typedef struct { const char *p, *e; } js_t;
static void js_ws(js_t *j) { while (j->p < j->e && (*j->p == ' ' || *j->p == '\n' || *j->p == '\r' || *j->p == '\t')) j->p++; }
static int js_skip(js_t *j);
static int js_str(js_t *j, const char **s, int *n)
{
    js_ws(j); if (j->p >= j->e || *j->p != '"') return -1;
    const char *b = ++j->p;
    while (j->p < j->e && *j->p != '"') { if (*j->p == '\\') j->p++; j->p++; }
    if (j->p >= j->e) return -1;
    if (s) *s = b; if (n) *n = (int)(j->p - b);
    j->p++; return 0;
}
static int js_skip(js_t *j)
{
    js_ws(j); if (j->p >= j->e) return -1;
    char c = *j->p;
    if (c == '"') return js_str(j, 0, 0);
    if (c == '{' || c == '[') {
        char close_c = c == '{' ? '}' : ']'; j->p++; js_ws(j);
        if (j->p < j->e && *j->p == close_c) { j->p++; return 0; }
        for (;;) {
            if (c == '{') { if (js_str(j, 0, 0)) return -1; js_ws(j); if (j->p >= j->e || *j->p != ':') return -1; j->p++; }
            if (js_skip(j)) return -1;
            js_ws(j); if (j->p >= j->e) return -1;
            if (*j->p == ',') { j->p++; continue; }
            if (*j->p == close_c) { j->p++; return 0; }
            return -1;
        }
    }
    while (j->p < j->e && *j->p != ',' && *j->p != '}' && *j->p != ']' && *j->p != ' ' && *j->p != '\n') j->p++;
    return 0;
}
/* position j at the value of key `k` inside the object at j; returns 0 on success */
static int js_key(js_t *j, const char *k)
{
    js_ws(j); if (j->p >= j->e || *j->p != '{') return -1;
    j->p++; size_t kl = strlen(k);
    for (;;) {
        js_ws(j); if (j->p < j->e && *j->p == '}') return -1;
        const char *s; int n; if (js_str(j, &s, &n)) return -1;
        js_ws(j); if (j->p >= j->e || *j->p != ':') return -1; j->p++;
        if ((size_t)n == kl && memcmp(s, k, kl) == 0) { js_ws(j); return 0; }
        if (js_skip(j)) return -1;
        js_ws(j); if (j->p < j->e && *j->p == ',') { j->p++; continue; }
        return -1;
    }
}
static int js_int(js_t *j, long *v)
{
    js_ws(j); char b[24]; int n = 0;
    while (j->p < j->e && n < 23 && ((*j->p >= '0' && *j->p <= '9') || *j->p == '-')) b[n++] = *j->p++;
    if (!n) return -1; b[n] = 0; *v = strtol(b, 0, 10); return 0;
}

/* apply an `ace` status object (full or partial) */
static void apply_ace(js_t obj)
{
    js_t j;
    pthread_mutex_lock(&st_mx);
    j = obj;
    if (js_key(&j, "ace_heads") == 0 && *j.p == '[') {
        unsigned m = 0; j.p++;
        for (;;) { js_ws(&j); if (*j.p == ']') break; long v; if (js_int(&j, &v)) break; if (v >= 0 && v < 4) m |= 1u << v; js_ws(&j); if (*j.p == ',') j.p++; }
        S.heads_mask = m; S.have_heads = 1;
    }
    j = obj;
    if (js_key(&j, "head_ace") == 0 && *j.p == '{') {
        for (int h = 0; h < 4; h++) {
            js_t q = j; char k[2] = {(char)('0' + h), 0}; long v;
            S.head_ace[h] = (js_key(&q, k) == 0 && js_int(&q, &v) == 0) ? (int)v : -1;
        }
        S.have_map = 1;
    }
    j = obj;
    if (js_key(&j, "aces") == 0 && *j.p == '[') {
        unsigned c = 0; j.p++;
        for (;;) {
            js_ws(&j); if (j.p >= j.e || *j.p == ']') break;
            js_t el = j; long idx = -1; int conn = 0;
            js_t q = el; if (js_key(&q, "idx") == 0) js_int(&q, &idx);
            q = el; if (js_key(&q, "connected") == 0) conn = (q.e - q.p >= 4 && memcmp(q.p, "true", 4) == 0);
            if (idx >= 0 && idx < 32 && conn) c |= 1u << idx;
            if (js_skip(&j)) break;
            js_ws(&j); if (j.p < j.e && *j.p == ',') j.p++;
        }
        S.connected = c; S.have_aces = 1;
    }
    S.valid = 1; S.seq++;
    pthread_mutex_unlock(&st_mx);
}
static void invalidate_state(const char *why)
{
    pthread_mutex_lock(&st_mx);
    S.valid = 0; S.have_heads = S.have_map = S.have_aces = 0; S.seq++;
    pthread_mutex_unlock(&st_mx);
    logf_("state cleared (%s): no labels until ace is read again", why);
}

static int need_resub;
static void handle_msg(const char *m, int n)
{
    js_t j = { m, m + n }, q;
    q = j;
    if (js_key(&q, "result") == 0) {
        js_t s = q; if (js_key(&s, "status") == 0) { js_t a = s; if (js_key(&a, "ace") == 0) { apply_ace(a); return; } }
        if (js_key(&s, "status") != 0) return;
        return;
    }
    q = j;
    if (js_key(&q, "method") == 0) {
        const char *s; int l; js_t mm = q;
        if (js_str(&mm, &s, &l)) return;
        if (l == 20 && memcmp(s, "notify_status_update", 20) == 0) {
            js_t p = j; if (js_key(&p, "params") == 0 && *p.p == '[') { p.p++; js_t a = p; if (js_key(&a, "ace") == 0) apply_ace(a); }
        } else if ((l == 26 && memcmp(s, "notify_klippy_disconnected", 26) == 0) || (l == 22 && memcmp(s, "notify_klippy_shutdown", 22) == 0)) {
            invalidate_state("klippy not ready");
        } else if (l == 19 && memcmp(s, "notify_klippy_ready", 19) == 0) {
            invalidate_state("klippy ready again, resubscribing");
            need_resub = 1;
        }
    }
}

static int send_subscribe(int fd, int id)
{
    char b[256];
    int n = snprintf(b, sizeof b,
        "{\"jsonrpc\":\"2.0\",\"method\":\"printer.objects.subscribe\",\"params\":{\"objects\":{\"ace\":[\"ace_heads\",\"head_ace\",\"aces\"]}},\"id\":%d}\x03", id);
    return write(fd, b, n) == n ? 0 : -1;
}

static volatile int stop_all;
static void *mr_thread(void *arg)
{
    int id = 7000;
    char *buf = malloc(1 << 20); size_t cap = 1 << 20;
    if (!buf) return 0;
    while (!stop_all) {
        int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        struct sockaddr_un a; memset(&a, 0, sizeof a); a.sun_family = AF_UNIX;
        memcpy(a.sun_path, P_SOCK, strlen(P_SOCK) + 1);
        if (fd < 0 || connect(fd, &a, sizeof a) != 0) { if (fd >= 0) close(fd); sleep(5); continue; }
        logf_("connected to Moonraker (read-only subscription to ace)");
        if (send_subscribe(fd, ++id)) { close(fd); sleep(5); continue; }
        size_t len = 0;
        need_resub = 0;
        for (;;) {
            struct pollfd pf = { fd, POLLIN, 0 };
            int pr = poll(&pf, 1, 1000);
            if (stop_all) break;
            if (need_resub) { need_resub = 0; if (send_subscribe(fd, ++id)) break; }
            if (pr <= 0) continue;
            ssize_t r = read(fd, buf + len, cap - len - 1);
            if (r <= 0) break;
            len += (size_t)r;
            size_t start = 0;
            for (size_t i = 0; i < len; i++) if (buf[i] == 0x03) { handle_msg(buf + start, (int)(i - start)); start = i + 1; }
            if (need_resub) { need_resub = 0; if (send_subscribe(fd, ++id)) break; }
            if (start) { memmove(buf, buf + start, len - start); len -= start; }
            if (len >= cap - 1) len = 0; /* oversize message: drop */
        }
        close(fd);
        invalidate_state("Moonraker connection closed");
        sleep(5);
    }
    free(buf);
    return 0;
}

/* ---------------------------------------------------------------- finding the head icons */
/* filled in from the emulator object-tree study: see ADDRESSES.md */
#include "views200.h"

/* ---------------------------------------------------------------- label management */
typedef struct { lv_obj_t *label; lv_obj_t *anchor; int32_t dx, dy; int shown; } slot_t;
static slot_t slots[MAX_SLOTS];
static int disabled_runtime;

static void on_label_deleted(void *e)
{
    /* lv_event_get_user_data inlined: e->user_data is at offset 0x18 in lv_event_t (v9.2.0) */
    slot_t *s = *(slot_t **)((char *)e + 0x18);
    if (s && s->label) { logf_("label deleted together with its screen (slot %d)", (int)(s - slots)); s->label = 0; s->anchor = 0; }
}

static void drop_slot(slot_t *s)
{
    if (s->label) { lv_obj_t *l = s->label; s->label = 0; s->anchor = 0; L.del(l); logf_("label removed (slot %d)", (int)(s - slots)); }
}
static void drop_all(void) { for (int i = 0; i < MAX_SLOTS; i++) drop_slot(&slots[i]); }

static void place(slot_t *s, const head_anchor_t *a)
{
    if (s->label && s->anchor != a->anchor) drop_slot(s);
    if (!s->label) {
        lv_obj_t *parent = L.get_parent(a->anchor);
        if (!parent) return;
        lv_obj_t *l = L.label_create(parent);
        if (!l) return;
        L.add_flag(l, LV_OBJ_FLAG_HIDDEN);             /* stays hidden until it sits in the right place */
        L.add_flag(l, LV_OBJ_FLAG_FLOATING);           /* never changes the parent's scroll area */
        L.remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
        L.label_set_text(l, "ACE");
        if (a->font) L.set_text_font(l, a->font, 0);
        if (a->color_from) {
            uint64_t c = L.get_style_prop(a->color_from, 0, LV_STYLE_TEXT_COLOR);
            L.set_text_color(l, (uint32_t)(c & 0xffffff), 0);
        } else {
            L.set_text_color(l, 0xffffff, 0);
        }
        L.add_event_cb(l, on_label_deleted, LV_EVENT_DELETE, s);
        s->label = l; s->anchor = a->anchor; s->dx = 0; s->dy = 0; s->shown = 0;
    }
    /* Align centred under the icon. The label is FLOATING (so it never makes the stock container
     * scrollable); LVGL's align_to does not account for that the same way, so measure the result and
     * keep a small per-label correction until the label sits exactly centred, ACE_GAP_Y below. */
    L.align_to(s->label, a->anchor, LV_ALIGN_OUT_BOTTOM_MID, s->dx, ACE_GAP_Y + s->dy);
    lv_area_t la, aa;
    L.get_coords(s->label, &la); L.get_coords(a->anchor, &aa);
    int32_t ex = ((aa.x1 + aa.x2) - (la.x1 + la.x2)) / 2;
    int32_t ey = (aa.y2 + 1 + ACE_GAP_Y) - la.y1;
    if (la.x2 <= la.x1) return;                        /* size not laid out yet: try next tick */
    if ((ex || ey) && ex > -64 && ex < 64 && ey > -64 && ey < 64) {
        s->dx += ex; s->dy += ey;
        L.align_to(s->label, a->anchor, LV_ALIGN_OUT_BOTTOM_MID, s->dx, ACE_GAP_Y + s->dy);
        L.get_coords(s->label, &la);
        ex = ((aa.x1 + aa.x2) - (la.x1 + la.x2)) / 2;
        ey = (aa.y2 + 1 + ACE_GAP_Y) - la.y1;
    }
    if (!s->shown && ex >= -1 && ex <= 1 && ey >= -1 && ey <= 1) {
        L.remove_flag(s->label, LV_OBJ_FLAG_HIDDEN);
        s->shown = 1;
        logf_("label shown under head %d (%s) at x=%d y=%d", a->head + 1, a->slot < 4 ? "home" : "Filament screen", (int)la.x1, (int)la.y1);
    }
}

static uint32_t tick;
static void timer_cb(void *t)
{
    tick++;
    if (disabled_runtime) return;
    if ((tick % 4) == 0 && file_exists(P_KILL)) {
        logf_("kill switch %s present: removing labels and stopping", P_KILL);
        drop_all(); disabled_runtime = 1; stop_all = 1; return;
    }
    unsigned want = wanted_mask();
    head_anchor_t found[MAX_SLOTS];
    int n = find_head_anchors(found, MAX_SLOTS);
    int used[MAX_SLOTS] = {0};
    for (int i = 0; i < n; i++) {
        int si = found[i].slot;
        if (si < 0 || si >= MAX_SLOTS) continue;
        if (want >> found[i].head & 1) { place(&slots[si], &found[i]); used[si] = 1; }
    }
    for (int i = 0; i < MAX_SLOTS; i++) if (!used[i]) drop_slot(&slots[i]);
}

/* ---------------------------------------------------------------- start-up */
static void *start_thread(void *arg)
{
    char hex[65];
    if (file_sha256(P_EXE, hex) != 0) { logf_("cannot read %s - staying off", P_EXE); return 0; }
    if (strcmp(hex, GUI_SHA256) != 0) { logf_("screen program sha256 %s is not the one this add-on was built for - staying off", hex); return 0; }
    gbase = (uintptr_t)getauxval(AT_PHDR) - 64;
    if (memcmp((void *)(gbase + CHECK_OFF_label_create), CHECK_label_create, sizeof CHECK_label_create) != 0) {
        logf_("code check failed at base %p - staying off", (void *)gbase); return 0;
    }
    install_crash_handlers();
    bind_lvgl();
    logf_("screen program verified (sha256 ok, base %p); waiting for the display", (void *)gbase);
    for (int i = 0; i < 600 && !disp_default(); i++) usleep(200000);
    if (!disp_default()) { logf_("no display after 120 s - staying off"); return 0; }
    sleep(2);
    if (file_exists(P_KILL)) { logf_("kill switch present - staying off"); return 0; }
    pthread_t t; pthread_create(&t, 0, mr_thread, 0); pthread_detach(t);
    L.lock();
    void *tm = L.timer_create(timer_cb, 250, 0);
    L.unlock();
    logf_("running (timer %p)", tm);
    return 0;
}

__attribute__((constructor)) static void ace_label_init(void)
{
    /* lmd passes LD_PRELOAD to every program it starts; act only inside the screen program. */
    char self[64] = {0};
    ssize_t sl = readlink("/proc/self/exe", self, sizeof self - 1);
    if (sl <= 0 || strcmp(self, "/usr/bin/gui") != 0) return;
    if (file_exists(P_KILL)) { logf_("kill switch %s present - not loading", P_KILL); return; }
    if (file_exists(CRASH_TWO)) return;
    pthread_t t;
    if (pthread_create(&t, 0, start_thread, 0) == 0) pthread_detach(t);
}
