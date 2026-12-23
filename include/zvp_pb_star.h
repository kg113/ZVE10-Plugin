#ifndef ZVP_PB_STAR_H
#define ZVP_PB_STAR_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "zvp_core.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * 回放一键收藏星标 (Playback Star Copy to <drive>:/STARED/)
 *
 * 安全策略：严格只 COPY 不 MOVE / 不删原文件，100% 保护 Sony AVF_INFO / MEDIAPRO.XML。
 *  - 照片：同时检查并复制存在的文件（JPG-only / RAW-only / RAW+JPG / HIF）到 <drive>:/STARED/
 *  - 视频：由 THMBNL/<stem>T01.JPG 或 CLIP/<stem>.MP4/MOV/MTS 反推 CLIP 原片并复制到 <drive>:/STARED/
 *  - 再次收藏触发取消收藏：仅删除 <drive>:/STARED/ 下的对应副本
 *  - 触发方式：单图/视频回放预览态「长按中央键 0.5s」或点击右上角「★」浮窗按钮
 *    （短按中央键 < 0.5s 自动回放原厂事件，完整保留视频播放/暂停与原厂菜单行为）
 * ========================================================================== */

#define ZVP_PB_STAR_PATH_MAX          192
#define ZVP_PB_STAR_QUEUE_MAX         64u
#define ZVP_PB_STAR_HOLD_MS           500u
#define ZVP_PB_STAR_TOAST_MS          2200u
#define ZVP_PB_STAR_REMOVE_QUIET_MS   300u
#define ZVP_PB_STAR_STATE_POLL_MS     100u

#define ZVP_PB_STAR_BTN_X             526
#define ZVP_PB_STAR_BTN_Y             8
#define ZVP_PB_STAR_BTN_Y_BELOW_STATUS 40
#define ZVP_PB_STAR_BTN_W             104
#define ZVP_PB_STAR_BTN_H             42
#define ZVP_PB_STAR_COPY_BTN_X        502
#define ZVP_PB_STAR_COPY_BTN_Y        56
#define ZVP_PB_STAR_COPY_BTN_W        128
#define ZVP_PB_STAR_COPY_BTN_H        42

typedef enum zvp_pb_star_media_kind {
    ZVP_PB_STAR_MEDIA_NONE = 0,
    ZVP_PB_STAR_MEDIA_PHOTO = 1,
    ZVP_PB_STAR_MEDIA_VIDEO = 2
} zvp_pb_star_media_kind_t;

typedef struct zvp_pb_star_item {
    zvp_pb_star_media_kind_t kind;
    char drive;
    char stem[32];
    char dst_dir[32];
    char src_primary[ZVP_PB_STAR_PATH_MAX];
    char dst_primary[ZVP_PB_STAR_PATH_MAX];
    char src_raw[ZVP_PB_STAR_PATH_MAX];
    char dst_raw[ZVP_PB_STAR_PATH_MAX];
} zvp_pb_star_item_t;

typedef struct zvp_pb_star_ui_state {
    bool visible;
    bool queued;
    bool starred;
    bool busy;
    uint16_t queue_count;
    uint16_t batch_cur;
    uint16_t batch_total;
    uint8_t progress_pct;
    zvp_pb_star_media_kind_t kind;
    char toast[48];
    bool toast_is_err;
} zvp_pb_star_ui_state_t;

typedef struct zvp_pb_star_queue {
    zvp_pb_star_item_t items[ZVP_PB_STAR_QUEUE_MAX];
    uint32_t           count;
} zvp_pb_star_queue_t;

int  zvp_pb_star_queue_find(const zvp_pb_star_queue_t *q, const zvp_pb_star_item_t *it);
int  zvp_pb_star_queue_toggle(zvp_pb_star_queue_t *q, const zvp_pb_star_item_t *it);
void zvp_pb_star_queue_clear(zvp_pb_star_queue_t *q);
bool zvp_pb_star_pick_copy_file(const zvp_pb_star_item_t *it,
                                bool has_primary,
                                bool has_raw,
                                const char **out_src,
                                const char **out_dst,
                                bool *out_is_raw);

/* 纯逻辑：中央键长按 0.5s 状态机（宿主单测直接覆盖） */
typedef struct zvp_pb_star_hold {
    uint32_t state;       /* 0=IDLE, 1=PENDING, 2=OWNED */
    uint32_t started_ms;
    bool     ready;
} zvp_pb_star_hold_t;

void zvp_pb_star_hold_set_ready(zvp_pb_star_hold_t *h, bool ready);
bool zvp_pb_star_hold_pending(const zvp_pb_star_hold_t *h);
bool zvp_pb_star_hold_tick(zvp_pb_star_hold_t *h, uint64_t now_ms);
zvp_center_action_t zvp_pb_star_hold_event(zvp_pb_star_hold_t *h,
                                           uint32_t event,
                                           uint64_t now_ms);

/* 纯逻辑：由 Fsys_Open 路径推导源/目标 STARED 文件路径 */
bool zvp_pb_star_resolve_path(const char *path, int open_mode, zvp_pb_star_item_t *out);

/* 平台侧接口（宿主单测下为无害桩） */
void zvp_pb_star_note_open_ex(const char *path, int mode);
void zvp_pb_star_note_remove(const char *path);
bool zvp_pb_star_tick(uint64_t now_ms);
void zvp_pb_star_request_toggle(const char *src_tag);
void zvp_pb_star_request_toggle_async(void);
void zvp_pb_star_request_copy_all(const char *src_tag);
bool zvp_pb_star_get_ui_state(zvp_pb_star_ui_state_t *out);
bool zvp_pb_star_is_active(void);
void zvp_pb_star_reset(void);
zvp_center_action_t zvp_pb_star_center_event(uint32_t event, uint64_t now_ms);
bool zvp_pb_star_center_pending(void);
void zvp_pb_star_set_center_ready(bool ready);

#ifdef __cplusplus
}
#endif

#endif /* ZVP_PB_STAR_H */
