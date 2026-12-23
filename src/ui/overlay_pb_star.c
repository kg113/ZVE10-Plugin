#include "zvp_ui_internal.h"

/* 回放一键收藏星标浮窗：右上角触控胶囊按钮（☆ 精选 / ★ 已标 / ★ 42%）+ 下方状态 Toast。
 * 遵循 B1 RGBA4444 安全色板（零圆角、零阴影），仅在单图/视频回放预览态显示。 */

static lv_obj_t *s_star_btn;
static lv_obj_t *s_star_lbl;
static lv_obj_t *s_toast_box;
static lv_obj_t *s_toast_lbl;

static void on_star_btn_clicked(lv_event_t *e)
{
    (void)e;
    zvp_pb_star_request_toggle("touch");
}

void zvp_ui_overlay_pb_star_build(zvp_ui_t *ui, lv_obj_t *scr)
{
    (void)ui;
    if (!scr || s_star_btn) {
        return;
    }
    lv_obj_set_style_bg_opa(scr, LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_all(scr, 0, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    s_star_btn = lv_button_create(scr);
    lv_obj_remove_style_all(s_star_btn);
    lv_obj_set_pos(s_star_btn, ZVP_PB_STAR_BTN_X, ZVP_PB_STAR_BTN_Y);
    lv_obj_set_size(s_star_btn, ZVP_PB_STAR_BTN_W, ZVP_PB_STAR_BTN_H);
    lv_obj_set_style_bg_color(s_star_btn, ZVP_COLOR_M1_CANVAS, 0);
    lv_obj_set_style_bg_opa(s_star_btn, ZVP_UI_OPA_B1_DEEP, 0);
    lv_obj_set_style_border_width(s_star_btn, 1, 0);
    lv_obj_set_style_border_color(s_star_btn, ZVP_COLOR_M1_BTN_BD, 0);
    lv_obj_set_style_border_opa(s_star_btn, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_star_btn, 0, 0);
    lv_obj_set_style_pad_all(s_star_btn, 0, 0);
    lv_obj_set_style_shadow_width(s_star_btn, 0, 0);
    lv_obj_clear_flag(s_star_btn, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_star_btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(s_star_btn, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(s_star_btn, on_star_btn_clicked, LV_EVENT_CLICKED, NULL);

    s_star_lbl = zvp_ui_make_label(
        s_star_btn,
        ZVP_TR("☆ 精选", "☆ Star", "☆ Chọn", "☆ 星付", "☆ ดาว", "☆ Bintang", "☆ 精選"),
        &zvp_font_zh20, ZVP_COLOR_WHITE);
    lv_obj_center(s_star_lbl);

    s_toast_box = lv_obj_create(scr);
    lv_obj_remove_style_all(s_toast_box);
    lv_obj_set_pos(s_toast_box, ZVP_PB_STAR_BTN_X - 82, ZVP_PB_STAR_BTN_Y + ZVP_PB_STAR_BTN_H + 4);
    lv_obj_set_size(s_toast_box, 186, 30);
    lv_obj_set_style_bg_color(s_toast_box, ZVP_COLOR_M1_CANVAS, 0);
    lv_obj_set_style_bg_opa(s_toast_box, ZVP_UI_OPA_B1_DEEP, 0);
    lv_obj_set_style_border_width(s_toast_box, 1, 0);
    lv_obj_set_style_border_color(s_toast_box, ZVP_COLOR_FOCUS_AMBER, 0);
    lv_obj_set_style_border_opa(s_toast_box, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_toast_box, 0, 0);
    lv_obj_set_style_pad_all(s_toast_box, 0, 0);
    lv_obj_set_style_shadow_width(s_toast_box, 0, 0);
    lv_obj_clear_flag(s_toast_box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(s_toast_box, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_toast_box, LV_OBJ_FLAG_HIDDEN);

    s_toast_lbl = zvp_ui_make_label(s_toast_box, "", &zvp_font_zh18, ZVP_COLOR_WHITE);
    lv_obj_center(s_toast_lbl);
}

void zvp_ui_overlay_pb_star_sync(zvp_ui_t *ui, bool show, int y_pos,
                                 const zvp_pb_star_ui_state_t *st)
{
    (void)ui;
    if (!s_star_btn || !s_star_lbl || !s_toast_box || !s_toast_lbl) {
        return;
    }
    if (!st) {
        zvp_ui_set_hidden_if_changed(s_star_btn, true);
        zvp_ui_set_hidden_if_changed(s_toast_box, true);
        return;
    }

    if (!show || !st->visible) {
        zvp_ui_set_hidden_if_changed(s_star_btn, true);
    } else {
        zvp_ui_set_pos_if_changed(s_star_btn, ZVP_PB_STAR_BTN_X, (int32_t)y_pos);
        char txt[32];
        if (st->busy) {
            (void)snprintf(txt, sizeof(txt), "★ %u%%", (unsigned)st->progress_pct);
            zvp_ui_set_bg_color_if_changed(s_star_btn, ZVP_COLOR_TONE_AMBER_BG);
            zvp_ui_set_border_color_if_changed(s_star_btn, ZVP_COLOR_FOCUS_AMBER);
            zvp_ui_set_text_color_if_changed(s_star_lbl, ZVP_COLOR_FOCUS_AMBER);
        } else if (st->starred) {
            (void)snprintf(txt, sizeof(txt), "%s",
                           ZVP_TR("★ 已标", "★ Starred", "★ Đã chọn", "★ 済", "★ แล้ว", "★ Ditandai", "★ 已揀"));
            zvp_ui_set_bg_color_if_changed(s_star_btn, ZVP_COLOR_TONE_AMBER_BG);
            zvp_ui_set_border_color_if_changed(s_star_btn, ZVP_COLOR_FOCUS_AMBER);
            zvp_ui_set_text_color_if_changed(s_star_lbl, ZVP_COLOR_FOCUS_AMBER);
        } else {
            (void)snprintf(txt, sizeof(txt), "%s",
                           ZVP_TR("☆ 精选", "☆ Star", "☆ Chọn", "☆ 星付", "☆ ดาว", "☆ Bintang", "☆ 精選"));
            zvp_ui_set_bg_color_if_changed(s_star_btn, ZVP_COLOR_M1_CANVAS);
            zvp_ui_set_border_color_if_changed(s_star_btn, ZVP_COLOR_M1_BTN_BD);
            zvp_ui_set_text_color_if_changed(s_star_lbl, ZVP_COLOR_WHITE);
        }
        zvp_ui_set_label_if_changed(s_star_lbl, txt);
        zvp_ui_set_hidden_if_changed(s_star_btn, false);
    }

    if (st->toast[0] != '\0') {
        zvp_ui_set_pos_if_changed(s_toast_box,
                                  ZVP_PB_STAR_BTN_X - 82,
                                  (int32_t)(y_pos + ZVP_PB_STAR_BTN_H + 4));
        zvp_ui_set_border_color_if_changed(s_toast_box,
                                           st->toast_is_err ? ZVP_COLOR_DANGER_RED : ZVP_COLOR_FOCUS_AMBER);
        zvp_ui_set_text_color_if_changed(s_toast_lbl,
                                         st->toast_is_err ? ZVP_COLOR_DANGER_RED : ZVP_COLOR_WHITE);
        zvp_ui_set_label_if_changed(s_toast_lbl, st->toast);
        zvp_ui_set_hidden_if_changed(s_toast_box, false);
    } else {
        zvp_ui_set_hidden_if_changed(s_toast_box, true);
    }
}
