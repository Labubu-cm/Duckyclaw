#include "ui_styles.h"

/* ============ STYLE OBJECTS ============ */
lv_style_t style_bg;
lv_style_t style_card;
lv_style_t style_status_bar;
lv_style_t style_title;
lv_style_t style_body;
lv_style_t style_caption;

void ui_styles_init(void)
{
    /* Screen background — deep charcoal */
    lv_style_init(&style_bg);
    lv_style_set_bg_color(&style_bg, CLR_BG_DEEP);
    lv_style_set_bg_opa(&style_bg, LV_OPA_COVER);
    lv_style_set_border_width(&style_bg, 0);
    lv_style_set_pad_all(&style_bg, 0);

    /* Card — rounded panel */
    lv_style_init(&style_card);
    lv_style_set_bg_color(&style_card, CLR_BG_CARD);
    lv_style_set_bg_opa(&style_card, LV_OPA_COVER);
    lv_style_set_radius(&style_card, RADIUS_MD);
    lv_style_set_border_width(&style_card, 0);
    lv_style_set_pad_all(&style_card, 12);

    /* Status bar — semi-transparent dark strip */
    lv_style_init(&style_status_bar);
    lv_style_set_bg_color(&style_status_bar, CLR_BG_PANEL);
    lv_style_set_bg_opa(&style_status_bar, LV_OPA_90);
    lv_style_set_border_width(&style_status_bar, 0);
    lv_style_set_pad_all(&style_status_bar, 4);
    lv_style_set_radius(&style_status_bar, 0);

    /* Title text */
    lv_style_init(&style_title);
    lv_style_set_text_color(&style_title, CLR_WARM_WHITE);
    lv_style_set_text_font(&style_title, &lv_font_montserrat_14);

    /* Body text */
    lv_style_init(&style_body);
    lv_style_set_text_color(&style_body, CLR_WARM_WHITE);
    lv_style_set_text_font(&style_body, &lv_font_montserrat_14);

    /* Caption / secondary text */
    lv_style_init(&style_caption);
    lv_style_set_text_color(&style_caption, CLR_TEXT_SEC);
    lv_style_set_text_font(&style_caption, &lv_font_montserrat_14);
}
