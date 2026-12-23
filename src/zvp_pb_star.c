#define _GNU_SOURCE
#include "zvp_pb_star.h"
#include "zvp_abi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(ZVP_HOST_TEST)
#include <dlfcn.h>
#include <pthread.h>
#include "zvp_i18n.h"
#include "zvp_menu_touch.h"
#include "zvp_runtime.h"
#include "hal/zvp_hal.h"
#if defined(__arm__)
__asm__(".symver dlopen, dlopen@GLIBC_2.4");
__asm__(".symver dlsym, dlsym@GLIBC_2.4");
__asm__(".symver pthread_create, pthread_create@GLIBC_2.4");
__asm__(".symver pthread_detach, pthread_detach@GLIBC_2.4");
__asm__(".symver pthread_attr_setstacksize, pthread_attr_setstacksize@GLIBC_2.4");
#endif
#endif

/* ============================================================================
 * 1. 纯逻辑：路径解析与长按状态机
 * ========================================================================== */

#define STAR_HOLD_IDLE    0u
#define STAR_HOLD_PENDING 1u
#define STAR_HOLD_OWNED   2u

static char star_upper(char c)
{
    return (c >= 'a' && c <= 'z') ? (char)(c - ('a' - 'A')) : c;
}

static bool star_is_digit(char c)
{
    return c >= '0' && c <= '9';
}

static bool star_streq_ci(const char *a, const char *b)
{
    while (*a && *b) {
        if (star_upper(*a) != star_upper(*b)) {
            return false;
        }
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

static bool star_strneq_ci(const char *a, const char *b, size_t n)
{
    for (size_t i = 0u; i < n; ++i) {
        if (star_upper(a[i]) != star_upper(b[i])) {
            return false;
        }
        if (a[i] == '\0') {
            return true;
        }
    }
    return true;
}

static bool star_copy_norm_path(const char *src, char *dst, size_t cap)
{
    if (!src || !dst || cap < 5u) {
        return false;
    }
    size_t i = 0u;
    while (src[i] != '\0') {
        if (i + 1u >= cap) {
            return false;
        }
        char c = src[i];
        if (c == '\\') {
            c = '/';
        }
        dst[i] = c;
        ++i;
    }
    dst[i] = '\0';
    return i >= 4u;
}

bool zvp_pb_star_resolve_path(const char *path, int open_mode, zvp_pb_star_item_t *out)
{
    if (!path || !out || open_mode >= 2) {
        return false;
    }
    char norm[ZVP_PB_STAR_PATH_MAX];
    if (!star_copy_norm_path(path, norm, sizeof(norm))) {
        return false;
    }
    char drv = star_upper(norm[0]);
    if (drv < 'A' || drv > 'Z' || norm[1] != ':' || norm[2] != '/') {
        return false;
    }
    norm[0] = drv;

    const char *rel = norm + 3;
    /* 拒绝 STARED 目录自身，避免递归/误判 */
    if (star_strneq_ci(rel, "STARED/", 7u) || star_streq_ci(rel, "STARED")) {
        return false;
    }

    const char *last_slash = strrchr(rel, '/');
    if (!last_slash || last_slash[1] == '\0') {
        return false;
    }
    const char *fname = last_slash + 1;
    const char *dot = strrchr(fname, '.');
    if (!dot || dot == fname || dot[1] == '\0') {
        return false;
    }
    size_t stem_len = (size_t)(dot - fname);
    if (stem_len == 0u || stem_len >= sizeof(out->stem)) {
        return false;
    }
    const char *ext = dot + 1;

    zvp_pb_star_item_t tmp;
    memset(&tmp, 0, sizeof(tmp));
    tmp.drive = drv;
    (void)snprintf(tmp.dst_dir, sizeof(tmp.dst_dir), "%c:/STARED", drv);

    /* A. DCIM/<subdir>/<stem>.(JPG|JPEG|JPE|ARW|HIF) -> 照片 */
    if (star_strneq_ci(rel, "DCIM/", 5u)) {
        const char *sub_start = rel + 5;
        const char *sub_slash = strchr(sub_start, '/');
        if (!sub_slash || sub_slash != last_slash) {
            return false;
        }
        size_t sub_len = (size_t)(sub_slash - sub_start);
        if (sub_len == 0u || sub_len >= 32u) {
            return false;
        }
        bool is_hif = star_streq_ci(ext, "HIF");
        bool is_jpg = star_streq_ci(ext, "JPG") || star_streq_ci(ext, "JPEG") ||
                      star_streq_ci(ext, "JPE");
        bool is_arw = star_streq_ci(ext, "ARW");
        if (!is_jpg && !is_arw && !is_hif) {
            return false;
        }

        char subdir[32];
        memcpy(subdir, sub_start, sub_len);
        subdir[sub_len] = '\0';
        memcpy(tmp.stem, fname, stem_len);
        tmp.stem[stem_len] = '\0';

        const char *prim_ext = is_hif ? "HIF" : "JPG";
        tmp.kind = ZVP_PB_STAR_MEDIA_PHOTO;
        int n1 = snprintf(tmp.src_primary, sizeof(tmp.src_primary),
                          "%c:/DCIM/%s/%s.%s", drv, subdir, tmp.stem, prim_ext);
        int n2 = snprintf(tmp.dst_primary, sizeof(tmp.dst_primary),
                          "%c:/STARED/%s.%s", drv, tmp.stem, prim_ext);
        int n3 = snprintf(tmp.src_raw, sizeof(tmp.src_raw),
                          "%c:/DCIM/%s/%s.ARW", drv, subdir, tmp.stem);
        int n4 = snprintf(tmp.dst_raw, sizeof(tmp.dst_raw),
                          "%c:/STARED/%s.ARW", drv, tmp.stem);
        if (n1 <= 0 || (size_t)n1 >= sizeof(tmp.src_primary) ||
            n2 <= 0 || (size_t)n2 >= sizeof(tmp.dst_primary) ||
            n3 <= 0 || (size_t)n3 >= sizeof(tmp.src_raw) ||
            n4 <= 0 || (size_t)n4 >= sizeof(tmp.dst_raw)) {
            return false;
        }
        *out = tmp;
        return true;
    }

    /* B. PRIVATE/M4ROOT/THMBNL/<stem>T01.JPG -> 视频 */
    if (star_strneq_ci(rel, "PRIVATE/M4ROOT/THMBNL/", 22u)) {
        if (rel + 22 != fname) {
            return false;
        }
        if (!star_streq_ci(ext, "JPG") && !star_streq_ci(ext, "JPEG")) {
            return false;
        }
        size_t clip_len = stem_len;
        if (clip_len > 3u && star_upper(fname[clip_len - 3u]) == 'T' &&
            star_is_digit(fname[clip_len - 2u]) && star_is_digit(fname[clip_len - 1u])) {
            clip_len -= 3u;
        }
        if (clip_len == 0u || clip_len >= sizeof(tmp.stem)) {
            return false;
        }
        memcpy(tmp.stem, fname, clip_len);
        tmp.stem[clip_len] = '\0';

        tmp.kind = ZVP_PB_STAR_MEDIA_VIDEO;
        int n1 = snprintf(tmp.src_primary, sizeof(tmp.src_primary),
                          "%c:/PRIVATE/M4ROOT/CLIP/%s.MP4", drv, tmp.stem);
        int n2 = snprintf(tmp.dst_primary, sizeof(tmp.dst_primary),
                          "%c:/STARED/%s.MP4", drv, tmp.stem);
        if (n1 <= 0 || (size_t)n1 >= sizeof(tmp.src_primary) ||
            n2 <= 0 || (size_t)n2 >= sizeof(tmp.dst_primary)) {
            return false;
        }
        *out = tmp;
        return true;
    }

    /* C. PRIVATE/M4ROOT/CLIP/<stem>.(MP4|MOV|MTS|M2TS) -> 视频 */
    if (star_strneq_ci(rel, "PRIVATE/M4ROOT/CLIP/", 20u)) {
        if (rel + 20 != fname) {
            return false;
        }
        const char *up_ext = NULL;
        if (star_streq_ci(ext, "MP4"))       up_ext = "MP4";
        else if (star_streq_ci(ext, "MOV"))  up_ext = "MOV";
        else if (star_streq_ci(ext, "MTS"))  up_ext = "MTS";
        else if (star_streq_ci(ext, "M2TS")) up_ext = "M2TS";
        if (!up_ext) {
            return false;
        }
        memcpy(tmp.stem, fname, stem_len);
        tmp.stem[stem_len] = '\0';

        tmp.kind = ZVP_PB_STAR_MEDIA_VIDEO;
        int n1 = snprintf(tmp.src_primary, sizeof(tmp.src_primary),
                          "%c:/PRIVATE/M4ROOT/CLIP/%s.%s", drv, tmp.stem, up_ext);
        int n2 = snprintf(tmp.dst_primary, sizeof(tmp.dst_primary),
                          "%c:/STARED/%s.%s", drv, tmp.stem, up_ext);
        if (n1 <= 0 || (size_t)n1 >= sizeof(tmp.src_primary) ||
            n2 <= 0 || (size_t)n2 >= sizeof(tmp.dst_primary)) {
            return false;
        }
        *out = tmp;
        return true;
    }

    return false;
}

static bool star_hold_due(const zvp_pb_star_hold_t *h, uint64_t now_ms)
{
    uint32_t start = __atomic_load_n(&h->started_ms, __ATOMIC_RELAXED);
    uint32_t elapsed = (uint32_t)now_ms - start;
    return elapsed >= ZVP_PB_STAR_HOLD_MS && elapsed < 0x80000000u;
}

void zvp_pb_star_hold_set_ready(zvp_pb_star_hold_t *h, bool ready)
{
    if (!h) {
        return;
    }
    __atomic_store_n(&h->ready, ready, __ATOMIC_RELEASE);
    if (!ready) {
        uint32_t pending = STAR_HOLD_PENDING;
        (void)__atomic_compare_exchange_n(&h->state, &pending, STAR_HOLD_OWNED, false,
                                          __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
    }
}

bool zvp_pb_star_hold_pending(const zvp_pb_star_hold_t *h)
{
    if (!h) {
        return false;
    }
    return __atomic_load_n(&h->state, __ATOMIC_ACQUIRE) == STAR_HOLD_PENDING;
}

bool zvp_pb_star_hold_tick(zvp_pb_star_hold_t *h, uint64_t now_ms)
{
    if (!h || !zvp_pb_star_hold_pending(h) || !star_hold_due(h, now_ms)) {
        return false;
    }
    uint32_t pending = STAR_HOLD_PENDING;
    return __atomic_compare_exchange_n(&h->state, &pending, STAR_HOLD_OWNED, false,
                                       __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE) &&
           __atomic_load_n(&h->ready, __ATOMIC_ACQUIRE);
}

zvp_center_action_t zvp_pb_star_hold_event(zvp_pb_star_hold_t *h,
                                           uint32_t event,
                                           uint64_t now_ms)
{
    if (!h) {
        return ZVP_CENTER_PASS;
    }
    uint32_t state = __atomic_load_n(&h->state, __ATOMIC_ACQUIRE);
    if (event == ZVP_EV_ENTER_PRESS) {
        if (state != STAR_HOLD_IDLE) {
            return ZVP_CENTER_CONSUME;
        }
        if (!__atomic_load_n(&h->ready, __ATOMIC_ACQUIRE)) {
            return ZVP_CENTER_PASS;
        }
        __atomic_store_n(&h->started_ms, (uint32_t)now_ms, __ATOMIC_RELAXED);
        __atomic_store_n(&h->state, STAR_HOLD_PENDING, __ATOMIC_RELEASE);
        return ZVP_CENTER_CONSUME;
    }
    if (state == STAR_HOLD_IDLE) {
        return ZVP_CENTER_PASS;
    }
    if (event == (ZVP_KEY_ENTER | 4u)) {
        return ZVP_CENTER_CONSUME;
    }
    if (event != ZVP_EV_ENTER_RELEASE) {
        return ZVP_CENTER_PASS;
    }
    state = __atomic_exchange_n(&h->state, STAR_HOLD_IDLE, __ATOMIC_ACQ_REL);
    if (state != STAR_HOLD_PENDING || !__atomic_load_n(&h->ready, __ATOMIC_ACQUIRE)) {
        return ZVP_CENTER_CONSUME;
    }
    return star_hold_due(h, now_ms) ? ZVP_CENTER_OPEN : ZVP_CENTER_REPLAY;
}

static bool star_same_item(const zvp_pb_star_item_t *a, const zvp_pb_star_item_t *b)
{
    return a->kind == b->kind &&
           a->drive == b->drive &&
           strcmp(a->stem, b->stem) == 0 &&
           strcmp(a->src_primary, b->src_primary) == 0;
}

int zvp_pb_star_queue_find(const zvp_pb_star_queue_t *q, const zvp_pb_star_item_t *it)
{
    if (!q || !it) {
        return -1;
    }
    uint32_t n = (q->count <= ZVP_PB_STAR_QUEUE_MAX) ? q->count : ZVP_PB_STAR_QUEUE_MAX;
    for (uint32_t i = 0u; i < n; ++i) {
        if (star_same_item(&q->items[i], it)) {
            return (int)i;
        }
    }
    return -1;
}

int zvp_pb_star_queue_toggle(zvp_pb_star_queue_t *q, const zvp_pb_star_item_t *it)
{
    if (!q || !it) {
        return -1;
    }
    int idx = zvp_pb_star_queue_find(q, it);
    if (idx >= 0) {
        uint32_t u = (uint32_t)idx;
        if (u + 1u < q->count) {
            memmove(&q->items[u], &q->items[u + 1u],
                    (size_t)(q->count - u - 1u) * sizeof(q->items[0]));
        }
        q->count--;
        return 0;
    }
    if (q->count >= ZVP_PB_STAR_QUEUE_MAX) {
        return -1;
    }
    q->items[q->count++] = *it;
    return 1;
}

void zvp_pb_star_queue_clear(zvp_pb_star_queue_t *q)
{
    if (!q) {
        return;
    }
    q->count = 0u;
    memset(q->items, 0, sizeof(q->items));
}

bool zvp_pb_star_pick_copy_file(const zvp_pb_star_item_t *it,
                                bool has_primary,
                                bool has_raw,
                                const char **out_src,
                                const char **out_dst,
                                bool *out_is_raw)
{
    if (!it) {
        return false;
    }
    if (it->kind == ZVP_PB_STAR_MEDIA_PHOTO) {
        if (has_raw && it->src_raw[0] != '\0' && it->dst_raw[0] != '\0') {
            if (out_src) *out_src = it->src_raw;
            if (out_dst) *out_dst = it->dst_raw;
            if (out_is_raw) *out_is_raw = true;
            return true;
        }
        if (has_primary && it->src_primary[0] != '\0' && it->dst_primary[0] != '\0') {
            if (out_src) *out_src = it->src_primary;
            if (out_dst) *out_dst = it->dst_primary;
            if (out_is_raw) *out_is_raw = false;
            return true;
        }
        return false;
    }
    if (it->kind == ZVP_PB_STAR_MEDIA_VIDEO) {
        if (has_primary && it->src_primary[0] != '\0' && it->dst_primary[0] != '\0') {
            if (out_src) *out_src = it->src_primary;
            if (out_dst) *out_dst = it->dst_primary;
            if (out_is_raw) *out_is_raw = false;
            return true;
        }
        return false;
    }
    return false;
}

/* ============================================================================
 * 2. 平台侧运行时实现（真机 ARM）
 * ========================================================================== */

#if !defined(ZVP_HOST_TEST)

typedef int (*star_fn_pb_open_t)(void);

typedef struct star_prog_ctx {
    uint32_t base_pct;
    uint32_t span_pct;
} star_prog_ctx_t;

typedef struct star_unstar_job {
    zvp_pb_star_item_t item;
} star_unstar_job_t;

typedef struct star_batch_job {
    uint32_t           count;
    zvp_pb_star_item_t items[];
} star_batch_job_t;

static volatile int      s_lock = 0;
static zvp_pb_star_item_t s_pending_item;
static bool              s_has_pending = false;
static uint64_t          s_quiet_until_ms = 0u;

static volatile int      s_pb_open_atomic = 0;
static bool              s_pb_open = false;
static bool              s_preview_visible = false;
static bool              s_preview_seen = false;
static uint64_t          s_last_poll_ms = 0u;

static zvp_pb_star_item_t s_cur;
static bool              s_has_cur = false;
static bool              s_cur_starred = false;
static bool              s_cur_checked = false;

static zvp_pb_star_queue_t s_queue;

static volatile int      s_busy = 0;
static volatile int      s_worker_done = 0;
static volatile int      s_progress_pct = 0;
static volatile int      s_batch_cur = 0;
static volatile int      s_batch_total = 0;
static int               s_last_seen_pct = -1;
static int               s_last_seen_batch_cur = -1;
static bool              s_worker_ok = false;
static bool              s_worker_is_batch = false;
static bool              s_worker_new_starred = false;
static zvp_pb_star_item_t s_worker_item;
static char              s_worker_toast[48];
static bool              s_worker_toast_err = false;
static bool              s_ui_dirty = false;

static char              s_toast[48];
static bool              s_toast_err = false;
static uint64_t          s_toast_until_ms = 0u;

static zvp_pb_star_hold_t s_hold;
static volatile int       s_pending_toggle = 0;

static star_fn_pb_open_t s_fn_pb_open = NULL;

static bool star_playback_open(void)
{
    if (!s_fn_pb_open) {
        s_fn_pb_open = (star_fn_pb_open_t)dlsym(RTLD_DEFAULT,
                                                "_ZN18WrapperSettingUtil14isPlaybackOpenEv");
    }
    if (!s_fn_pb_open) {
        return false;
    }
    return s_fn_pb_open() != 0;
}

static void star_clear_cur(void)
{
    memset(&s_cur, 0, sizeof(s_cur));
    s_has_cur = false;
    s_cur_starred = false;
    s_cur_checked = false;
}

static void star_clear_pending(void)
{
    while (__sync_lock_test_and_set(&s_lock, 1)) {
    }
    s_has_pending = false;
    memset(&s_pending_item, 0, sizeof(s_pending_item));
    __sync_synchronize();
    __sync_lock_release(&s_lock);
}

static bool star_check_item_starred(const zvp_pb_star_item_t *it)
{
    bool has_raw = (it->src_raw[0] != '\0') && (zvp_hal_file_exists(it->src_raw) != 0);
    bool has_prim = zvp_hal_file_exists(it->src_primary) != 0;
    const char *src = NULL;
    const char *dst = NULL;
    bool is_raw = false;
    if (!zvp_pb_star_pick_copy_file(it, has_prim, has_raw, &src, &dst, &is_raw)) {
        return false;
    }
    (void)src;
    (void)is_raw;
    return zvp_hal_file_exists(dst) != 0;
}

static void star_progress_cb(uint64_t done_bytes, uint64_t total_bytes, void *ud)
{
    const star_prog_ctx_t *pc = (const star_prog_ctx_t *)ud;
    if (!pc || total_bytes == 0u) {
        return;
    }
    uint64_t frac = (done_bytes >= total_bytes) ? 100u : ((done_bytes * 100u) / total_bytes);
    int pct = (int)(pc->base_pct + (pc->span_pct * (uint32_t)frac) / 100u);
    if (pct > 100) pct = 100;
    __atomic_store_n(&s_progress_pct, pct, __ATOMIC_RELEASE);
}

static void *pb_star_unstar_worker(void *arg)
{
    star_unstar_job_t *job = (star_unstar_job_t *)arg;
    zvp_pb_star_item_t it = job->item;
    free(job);

    bool ok = false;
    bool toast_err = false;
    char msg[48];
    int rc1 = 0;
    int rc2 = 0;
    if (zvp_hal_file_exists(it.dst_primary)) {
        rc1 = zvp_hal_remove_file(it.dst_primary);
    }
    if (it.dst_raw[0] != '\0' && zvp_hal_file_exists(it.dst_raw)) {
        rc2 = zvp_hal_remove_file(it.dst_raw);
    }
    if (rc1 == 0 && rc2 == 0) {
        ok = true;
        (void)snprintf(msg, sizeof(msg), "%s",
                       ZVP_TR("☆ 已取消收藏", "☆ Unstarred", "☆ Đã bỏ sao",
                              "☆ お気に入り解除", "☆ ยกเลิกติดดาว", "☆ Bintang Dihapus", "☆ 已取消精選"));
        zvp_logf("[pbstar] unstarred %s", it.stem);
    } else {
        toast_err = true;
        (void)snprintf(msg, sizeof(msg), "%s",
                       ZVP_TR("取消失败", "Remove failed", "Lỗi xóa",
                              "削除失敗", "ลบไม่สำเร็จ", "Gagal hapus", "取消唔到"));
        zvp_logf("[pbstar] unstar failed %s rc=(%d,%d)", it.stem, rc1, rc2);
    }

    s_worker_ok = ok;
    s_worker_is_batch = false;
    s_worker_new_starred = !ok;
    s_worker_item = it;
    (void)snprintf(s_worker_toast, sizeof(s_worker_toast), "%s", msg);
    s_worker_toast_err = toast_err;
    __atomic_store_n(&s_batch_cur, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&s_batch_total, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&s_progress_pct, 100, __ATOMIC_RELEASE);
    __atomic_store_n(&s_worker_done, 1, __ATOMIC_RELEASE);
    __atomic_store_n(&s_busy, 0, __ATOMIC_RELEASE);
    return NULL;
}

static void *pb_star_batch_worker(void *arg)
{
    star_batch_job_t *job = (star_batch_job_t *)arg;
    uint32_t total = job->count;
    uint32_t ok_cnt = 0u;
    uint32_t fail_cnt = 0u;

    for (uint32_t i = 0u; i < total; ++i) {
        if (zvp_runtime_is_power_quiescing()) {
            fail_cnt += (total - i);
            zvp_logf("[pbstar] batch aborted (power quiesce) at %u/%u",
                     (unsigned)(i + 1u), (unsigned)total);
            break;
        }
        __atomic_store_n(&s_batch_cur, (int)(i + 1u), __ATOMIC_RELEASE);
        __atomic_store_n(&s_progress_pct, 0, __ATOMIC_RELEASE);

        const zvp_pb_star_item_t *it = &job->items[i];
        bool has_raw = (it->src_raw[0] != '\0') && (zvp_hal_file_exists(it->src_raw) != 0);
        bool has_prim = zvp_hal_file_exists(it->src_primary) != 0;
        const char *src = NULL;
        const char *dst = NULL;
        bool is_raw = false;
        if (!zvp_pb_star_pick_copy_file(it, has_prim, has_raw, &src, &dst, &is_raw)) {
            fail_cnt++;
            zvp_logf("[pbstar] batch %u/%u %s missing (prim=%d raw=%d)",
                     (unsigned)(i + 1u), (unsigned)total, it->stem,
                     has_prim ? 1 : 0, has_raw ? 1 : 0);
            continue;
        }
        star_prog_ctx_t pc;
        pc.base_pct = 0u;
        pc.span_pct = 100u;
        int rc = zvp_hal_copy_sd_file(it->dst_dir, src, dst, star_progress_cb, &pc);
        if (rc == 0) {
            ok_cnt++;
        } else {
            fail_cnt++;
        }
        zvp_logf("[pbstar] batch %u/%u %s (%s) rc=%d",
                 (unsigned)(i + 1u), (unsigned)total, it->stem,
                 is_raw ? "RAW" : (it->kind == ZVP_PB_STAR_MEDIA_VIDEO ? "VID" : "JPG"),
                 rc);
    }

    free(job);

    char msg[48];
    bool toast_err = false;
    if (fail_cnt == 0u) {
        (void)snprintf(msg, sizeof(msg),
                       ZVP_TR("★ 已复制 %u 个", "★ Copied %u", "★ Đã chép %u",
                              "★ %u 件保存", "★ คัดลอก %u แล้ว", "★ Disalin %u", "★ 抄完 %u 個"),
                       (unsigned)ok_cnt);
    } else if (ok_cnt > 0u) {
        toast_err = true;
        (void)snprintf(msg, sizeof(msg),
                       ZVP_TR("完成 %u/%u (失败 %u)", "Done %u/%u (err %u)", "Xong %u/%u (lỗi %u)",
                              "完了 %u/%u (失敗 %u)", "เสร็จ %u/%u (พลาด %u)", "Selesai %u/%u (err %u)", "抄完 %u/%u (失敗 %u)"),
                       (unsigned)ok_cnt, (unsigned)total, (unsigned)fail_cnt);
    } else {
        toast_err = true;
        (void)snprintf(msg, sizeof(msg),
                       ZVP_TR("复制失败 (%u)", "Copy failed (%u)", "Lỗi sao chép (%u)",
                              "コピー失敗 (%u)", "คัดลอกพลาด (%u)", "Gagal salin (%u)", "複製失敗 (%u)"),
                       (unsigned)fail_cnt);
    }

    s_worker_ok = (ok_cnt > 0u);
    s_worker_is_batch = true;
    (void)snprintf(s_worker_toast, sizeof(s_worker_toast), "%s", msg);
    s_worker_toast_err = toast_err;
    __atomic_store_n(&s_batch_cur, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&s_batch_total, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&s_progress_pct, 100, __ATOMIC_RELEASE);
    __atomic_store_n(&s_worker_done, 1, __ATOMIC_RELEASE);
    __atomic_store_n(&s_busy, 0, __ATOMIC_RELEASE);
    return NULL;
}

void zvp_pb_star_note_open_ex(const char *path, int mode)
{
    if (!__atomic_load_n(&s_pb_open_atomic, __ATOMIC_ACQUIRE)) {
        return;
    }
    zvp_pb_star_item_t item;
    if (!zvp_pb_star_resolve_path(path, mode, &item)) {
        return;
    }
    while (__sync_lock_test_and_set(&s_lock, 1)) {
    }
    s_pending_item = item;
    s_has_pending = true;
    __sync_synchronize();
    __sync_lock_release(&s_lock);
}

void zvp_pb_star_note_remove(const char *path)
{
    if (!path || path[0] == '\0') {
        return;
    }
    if (strstr(path, "STARED") != NULL || strstr(path, "stared") != NULL) {
        return;
    }
    uint64_t now_ms = zvp_monotonic_ms();
    while (__sync_lock_test_and_set(&s_lock, 1)) {
    }
    s_has_pending = false;
    s_quiet_until_ms = now_ms + ZVP_PB_STAR_REMOVE_QUIET_MS;
    __sync_synchronize();
    __sync_lock_release(&s_lock);
}

void zvp_pb_star_request_toggle(const char *src_tag)
{
    if (!s_pb_open || !s_preview_visible || !s_has_cur) {
        return;
    }
    if (__atomic_load_n(&s_busy, __ATOMIC_ACQUIRE) != 0) {
        (void)snprintf(s_toast, sizeof(s_toast), "%s",
                       ZVP_TR("正在复制，请稍候", "Copying, wait", "Đang chép, chờ",
                              "コピー中...", "กำลังคัดลอก", "Menyalin...", "抄緊檔，等一等"));
        s_toast_err = false;
        s_toast_until_ms = zvp_monotonic_ms() + ZVP_PB_STAR_TOAST_MS;
        s_ui_dirty = true;
        return;
    }
    int idx = zvp_pb_star_queue_find(&s_queue, &s_cur);
    if (idx >= 0) {
        (void)zvp_pb_star_queue_toggle(&s_queue, &s_cur);
        s_ui_dirty = true;
        zvp_logf("[pbstar] queue remove(%s) %s (cnt=%u)",
                 src_tag ? src_tag : "?", s_cur.stem, (unsigned)s_queue.count);
        return;
    }
    if (s_cur_starred) {
        if (__atomic_exchange_n(&s_busy, 1, __ATOMIC_ACQ_REL) != 0) {
            return;
        }
        star_unstar_job_t *job = (star_unstar_job_t *)malloc(sizeof(*job));
        if (!job) {
            __atomic_store_n(&s_busy, 0, __ATOMIC_RELEASE);
            return;
        }
        job->item = s_cur;
        __atomic_store_n(&s_worker_done, 0, __ATOMIC_RELEASE);
        __atomic_store_n(&s_progress_pct, 0, __ATOMIC_RELEASE);
        __atomic_store_n(&s_batch_cur, 0, __ATOMIC_RELEASE);
        __atomic_store_n(&s_batch_total, 0, __ATOMIC_RELEASE);
        s_last_seen_pct = -1;
        s_last_seen_batch_cur = -1;

        pthread_attr_t attr;
        pthread_t th;
        int rc = -1;
        if (pthread_attr_init(&attr) == 0) {
            (void)pthread_attr_setstacksize(&attr, 65536u);
            rc = pthread_create(&th, &attr, pb_star_unstar_worker, job);
            (void)pthread_attr_destroy(&attr);
        }
        if (rc != 0) {
            free(job);
            __atomic_store_n(&s_busy, 0, __ATOMIC_RELEASE);
            zvp_logf("[pbstar] unstar pthread_create failed rc=%d (%s)", rc, src_tag ? src_tag : "?");
            return;
        }
        (void)pthread_detach(th);
        s_ui_dirty = true;
        zvp_logf("[pbstar] unstar(%s) %s", src_tag ? src_tag : "?", s_cur.stem);
        return;
    }
    int add_rc = zvp_pb_star_queue_toggle(&s_queue, &s_cur);
    if (add_rc < 0) {
        (void)snprintf(s_toast, sizeof(s_toast), "%s",
                       ZVP_TR("已选满 64 个，请先复制", "Queue full (64)", "Đầy 64 mục",
                              "上限64件です", "ครบ 64 รายการ", "Penuh (64)", "滿64個，先抄落卡"));
        s_toast_err = true;
        s_toast_until_ms = zvp_monotonic_ms() + ZVP_PB_STAR_TOAST_MS;
    } else {
        zvp_logf("[pbstar] queue add(%s) %s (cnt=%u)",
                 src_tag ? src_tag : "?", s_cur.stem, (unsigned)s_queue.count);
    }
    s_ui_dirty = true;
}

void zvp_pb_star_request_copy_all(const char *src_tag)
{
    uint32_t n = s_queue.count;
    if (n == 0u) {
        return;
    }
    if (__atomic_exchange_n(&s_busy, 1, __ATOMIC_ACQ_REL) != 0) {
        return;
    }
    size_t sz = sizeof(star_batch_job_t) + (size_t)n * sizeof(zvp_pb_star_item_t);
    star_batch_job_t *job = (star_batch_job_t *)malloc(sz);
    if (!job) {
        __atomic_store_n(&s_busy, 0, __ATOMIC_RELEASE);
        return;
    }
    job->count = n;
    memcpy(job->items, s_queue.items, (size_t)n * sizeof(zvp_pb_star_item_t));
    zvp_pb_star_queue_clear(&s_queue);

    __atomic_store_n(&s_worker_done, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&s_progress_pct, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&s_batch_cur, 1, __ATOMIC_RELEASE);
    __atomic_store_n(&s_batch_total, (int)n, __ATOMIC_RELEASE);
    s_last_seen_pct = -1;
    s_last_seen_batch_cur = -1;
    s_ui_dirty = true;

    pthread_attr_t attr;
    pthread_t th;
    int rc = -1;
    if (pthread_attr_init(&attr) == 0) {
        (void)pthread_attr_setstacksize(&attr, 65536u);
        rc = pthread_create(&th, &attr, pb_star_batch_worker, job);
        (void)pthread_attr_destroy(&attr);
    }
    if (rc != 0) {
        memcpy(s_queue.items, job->items, (size_t)n * sizeof(zvp_pb_star_item_t));
        s_queue.count = n;
        free(job);
        __atomic_store_n(&s_batch_cur, 0, __ATOMIC_RELEASE);
        __atomic_store_n(&s_batch_total, 0, __ATOMIC_RELEASE);
        __atomic_store_n(&s_busy, 0, __ATOMIC_RELEASE);
        zvp_logf("[pbstar] batch pthread_create failed rc=%d (%s)", rc, src_tag ? src_tag : "?");
        return;
    }
    (void)pthread_detach(th);
    zvp_logf("[pbstar] copy_all(%s) start count=%u", src_tag ? src_tag : "?", (unsigned)n);
}

void zvp_pb_star_request_toggle_async(void)
{
    __atomic_store_n(&s_pending_toggle, 1, __ATOMIC_RELEASE);
}

bool zvp_pb_star_tick(uint64_t now_ms)
{
    bool changed = false;

    if (s_ui_dirty) {
        s_ui_dirty = false;
        changed = true;
    }

    /* 1. 消费后台批量复制/删除任务完成通知 */
    if (__atomic_exchange_n(&s_worker_done, 0, __ATOMIC_ACQ_REL) != 0) {
        if (s_worker_is_batch) {
            if (s_has_cur) {
                s_cur_starred = star_check_item_starred(&s_cur);
                s_cur_checked = true;
            }
        } else if (s_worker_ok && s_has_cur && star_same_item(&s_cur, &s_worker_item)) {
            s_cur_starred = s_worker_new_starred;
            s_cur_checked = true;
        }
        (void)snprintf(s_toast, sizeof(s_toast), "%s", s_worker_toast);
        s_toast_err = s_worker_toast_err;
        s_toast_until_ms = now_ms + ZVP_PB_STAR_TOAST_MS;
        s_last_seen_pct = -1;
        s_last_seen_batch_cur = -1;
        changed = true;
    }

    /* 2. 批量复制进度或序号变化触发 UI 刷新 */
    if (__atomic_load_n(&s_busy, __ATOMIC_ACQUIRE) != 0) {
        int pct = __atomic_load_n(&s_progress_pct, __ATOMIC_ACQUIRE);
        int bcur = __atomic_load_n(&s_batch_cur, __ATOMIC_ACQUIRE);
        if (pct != s_last_seen_pct || bcur != s_last_seen_batch_cur) {
            s_last_seen_pct = pct;
            s_last_seen_batch_cur = bcur;
            changed = true;
        }
    }

    /* 3. Toast 过期自动隐藏 */
    if (s_toast[0] != '\0' && s_toast_until_ms != 0u && now_ms >= s_toast_until_ms) {
        s_toast[0] = '\0';
        s_toast_err = false;
        s_toast_until_ms = 0u;
        changed = true;
    }

    /* 4. 定期轮询回放态与单图预览态 */
    if (s_last_poll_ms == 0u || now_ms < s_last_poll_ms ||
        (now_ms - s_last_poll_ms) >= ZVP_PB_STAR_STATE_POLL_MS) {
        s_last_poll_ms = now_ms;
        bool pb = star_playback_open();
        __atomic_store_n(&s_pb_open_atomic, pb ? 1 : 0, __ATOMIC_RELEASE);
        if (pb != s_pb_open) {
            s_pb_open = pb;
            if (!pb) {
                star_clear_cur();
                star_clear_pending();
                s_preview_visible = false;
                zvp_pb_star_hold_set_ready(&s_hold, false);
                changed = true;
            }
        }
        if (s_pb_open) {
            bool prev = zvp_menu_touch_is_single_pb_preview();
            if (prev) {
                s_preview_seen = true;
            } else if (!s_preview_seen) {
                prev = true;
            }
            if (prev != s_preview_visible) {
                s_preview_visible = prev;
                changed = true;
            }
        }
    }

    /* 5. 处理新的回放打开项（空闲时检查 /STARED/ 状态） */
    if (s_pb_open && s_preview_visible && __atomic_load_n(&s_busy, __ATOMIC_ACQUIRE) == 0) {
        zvp_pb_star_item_t pending;
        bool got = false;
        while (__sync_lock_test_and_set(&s_lock, 1)) {
        }
        if (s_has_pending && now_ms >= s_quiet_until_ms) {
            pending = s_pending_item;
            s_has_pending = false;
            got = true;
        }
        __sync_lock_release(&s_lock);

        if (got) {
            bool same = s_has_cur && star_same_item(&s_cur, &pending);
            if (!same || !s_cur_checked) {
                s_cur = pending;
                s_has_cur = true;
                s_cur_starred = star_check_item_starred(&s_cur);
                s_cur_checked = true;
                changed = true;
            }
        }
    }

#if ZVP_FEAT_ZOOM_LEVER
    /* 6. 更新中央键 0.5s 长按就绪状态并推进定时判定 */
    const zvp_runtime_t *rt = zvp_runtime_get();
    bool ui_clear = rt && !rt->input.menu_visible && !rt->input.lut_drawer_open &&
                    !rt->input.mode_dial_visible;
    bool ready = s_pb_open && s_preview_visible && s_has_cur &&
                 (__atomic_load_n(&s_busy, __ATOMIC_ACQUIRE) == 0) &&
                 ui_clear && zvp_bridge_center_replay_available();
    zvp_pb_star_hold_set_ready(&s_hold, ready);
    if (zvp_pb_star_hold_tick(&s_hold, now_ms) ||
        __atomic_exchange_n(&s_pending_toggle, 0, __ATOMIC_ACQ_REL) != 0) {
        zvp_pb_star_request_toggle("center_hold");
        changed = true;
    }
#endif

    return changed;
}

bool zvp_pb_star_get_ui_state(zvp_pb_star_ui_state_t *out)
{
    if (!out) {
        return false;
    }
    memset(out, 0, sizeof(*out));
    bool vis = s_pb_open && s_preview_visible && s_has_cur;
    out->visible = vis;
    out->queued = s_has_cur && (zvp_pb_star_queue_find(&s_queue, &s_cur) >= 0);
    out->starred = s_cur_starred;
    out->busy = __atomic_load_n(&s_busy, __ATOMIC_ACQUIRE) != 0;
    out->queue_count = (uint16_t)((s_queue.count <= ZVP_PB_STAR_QUEUE_MAX) ? s_queue.count : ZVP_PB_STAR_QUEUE_MAX);
    int bcur = __atomic_load_n(&s_batch_cur, __ATOMIC_ACQUIRE);
    int btot = __atomic_load_n(&s_batch_total, __ATOMIC_ACQUIRE);
    out->batch_cur = (uint16_t)(bcur > 0 ? bcur : 0);
    out->batch_total = (uint16_t)(btot > 0 ? btot : 0);
    int pct = __atomic_load_n(&s_progress_pct, __ATOMIC_ACQUIRE);
    out->progress_pct = (uint8_t)(pct < 0 ? 0 : (pct > 100 ? 100 : pct));
    out->kind = s_cur.kind;
    if (s_toast[0] != '\0') {
        (void)snprintf(out->toast, sizeof(out->toast), "%s", s_toast);
        out->toast_is_err = s_toast_err;
    }
    return vis || out->busy || (out->toast[0] != '\0');
}

bool zvp_pb_star_is_active(void)
{
    return (s_pb_open && s_preview_visible && s_has_cur) ||
           (__atomic_load_n(&s_busy, __ATOMIC_ACQUIRE) != 0) ||
           (s_toast[0] != '\0');
}

void zvp_pb_star_reset(void)
{
    star_clear_cur();
    star_clear_pending();
    zvp_pb_star_queue_clear(&s_queue);
    s_pb_open = false;
    __atomic_store_n(&s_pb_open_atomic, 0, __ATOMIC_RELEASE);
    s_preview_visible = false;
    s_preview_seen = false;
    s_last_poll_ms = 0u;
    s_toast[0] = '\0';
    s_toast_err = false;
    s_toast_until_ms = 0u;
    s_last_seen_pct = -1;
    s_last_seen_batch_cur = -1;
    __atomic_store_n(&s_batch_cur, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&s_batch_total, 0, __ATOMIC_RELEASE);
    s_ui_dirty = false;
    __atomic_store_n(&s_pending_toggle, 0, __ATOMIC_RELEASE);
    zvp_pb_star_hold_set_ready(&s_hold, false);
}

zvp_center_action_t zvp_pb_star_center_event(uint32_t event, uint64_t now_ms)
{
    return zvp_pb_star_hold_event(&s_hold, event, now_ms);
}

bool zvp_pb_star_center_pending(void)
{
    return zvp_pb_star_hold_pending(&s_hold);
}

void zvp_pb_star_set_center_ready(bool ready)
{
    zvp_pb_star_hold_set_ready(&s_hold, ready);
}

#else /* ZVP_HOST_TEST */

void zvp_pb_star_note_open_ex(const char *path, int mode) { (void)path; (void)mode; }
void zvp_pb_star_note_remove(const char *path) { (void)path; }
bool zvp_pb_star_tick(uint64_t now_ms) { (void)now_ms; return false; }
void zvp_pb_star_request_toggle(const char *src_tag) { (void)src_tag; }
void zvp_pb_star_request_toggle_async(void) {}
void zvp_pb_star_request_copy_all(const char *src_tag) { (void)src_tag; }
bool zvp_pb_star_get_ui_state(zvp_pb_star_ui_state_t *out)
{
    if (out) memset(out, 0, sizeof(*out));
    return false;
}
bool zvp_pb_star_is_active(void) { return false; }
void zvp_pb_star_reset(void) {}
zvp_center_action_t zvp_pb_star_center_event(uint32_t event, uint64_t now_ms)
{
    (void)event; (void)now_ms;
    return ZVP_CENTER_PASS;
}
bool zvp_pb_star_center_pending(void) { return false; }
void zvp_pb_star_set_center_ready(bool ready) { (void)ready; }

#endif /* !ZVP_HOST_TEST */
