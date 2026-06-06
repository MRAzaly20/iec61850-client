/* ============================================================
 *  sld_draw.c — Single-Line Diagram Cairo renderer
 *  GI 150kV — Dynamic SLD with interactive equipment
 * ============================================================ */
#include "sld_data.h"
#include <string.h>
#include <stdio.h>
#define _USE_MATH_DEFINES
#include <math.h>
#include <pango/pangocairo.h>

/* ============================================================
 *  Text rendering helper using Pango (GTK+ safe on Windows)
 * ============================================================ */
static void draw_text_pango(cairo_t *cr, const char *text, const char *font, double x, double y, gboolean center_x, gboolean center_y) {
    PangoLayout *layout = pango_cairo_create_layout(cr);
    pango_layout_set_text(layout, text, -1);
    
    PangoFontDescription *desc = pango_font_description_from_string(font);
    pango_layout_set_font_description(layout, desc);
    pango_font_description_free(desc);
    
    int w, h;
    pango_layout_get_pixel_size(layout, &w, &h);
    
    double dx = x;
    double dy = y;
    if (center_x) dx -= w / 2.0;
    if (center_y) dy -= h / 2.0;
    
    cairo_move_to(cr, dx, dy);
    pango_cairo_update_layout(cr, layout);
    pango_cairo_show_layout(cr, layout);
    
    g_object_unref(layout);
}

/* ============================================================
 *  Equipment initialization — builds the full bay layout
 * ============================================================ */
static void add_equip(SldEquipment *eq, int *n, int bay,
                      const char *ied, const char *ln, const char *label,
                      EquipType type, double cx, double y)
{
    SldEquipment *e = &eq[*n];
    /* ied is "E0XBCU". The actual IEDName in the CID files is "E0X_BCU" and LDeviceInst is "E0XBCU".
     * Therefore, the correct path reference starts with "E0X_BCU/E0XBCU". */
    char ied_name[32];
    snprintf(ied_name, sizeof(ied_name), "%.3s_BCU", ied);

    snprintf(e->ref, sizeof(e->ref), "%s%s/%s.Pos.stVal", ied_name, ied, ln);
    snprintf(e->doRef, sizeof(e->doRef), "%s%s/%s.Pos", ied_name, ied, ln);
    snprintf(e->label, sizeof(e->label), "%s", label);
    e->type = type;
    e->state = DBPOS_INTERMEDIATE;
    e->x = cx - SLD_EQUIP_W / 2;
    e->y = y  - SLD_EQUIP_H / 2;
    e->w = SLD_EQUIP_W;
    e->h = SLD_EQUIP_H;
    e->bay_index = bay;
    (*n)++;
}

void sld_init_equipment(SldEquipment *equip, int *count) {
    *count = 0;
    double es_offset = 45.0;
    double b_off = SLD_DS_OFFSET;

    for (int b = 0; b < SLD_NUM_BAYS; b++) {
        double cx = sld_bays[b].cx;
        const char *ied = sld_bays[b].ied_prefix;

        /* Bus A and Bus B Disconnectors */
        add_equip(equip, count, b, ied, "XSWI1", "DS-A",    EQUIP_DS_BUS,  cx - b_off, SLD_BUS_DS_Y);
        add_equip(equip, count, b, ied, "XSWI2", "DS-B",    EQUIP_DS_BUS,  cx + b_off, SLD_BUS_DS_Y);
        /* Circuit Breaker */
        add_equip(equip, count, b, ied, "XCBR1", "CB1",      EQUIP_CB,      cx, SLD_CB_Y);

        /* Coupler (bay 3) has no Line DS or ES */
        if (b == 3) continue;

        /* Line Disconnector */
        add_equip(equip, count, b, ied, "XSWI3", "Line DS",  EQUIP_DS_LINE, cx, SLD_LINE_DS_Y);
        /* Earth Switch */
        add_equip(equip, count, b, ied, "XSWI4", "ES",       EQUIP_EARTH,   cx + es_offset, SLD_EARTH_Y);
    }
}

/* ============================================================
 *  Hit-testing — returns equipment index or -1
 * ============================================================ */
int sld_hit_test(SldEquipment *equip, int count, double mx, double my, int widget_w, int widget_h) {
    /* Inverse of the centering transform applied in sld_draw */
    double sld_w = 1250.0;
    double sld_h = 500.0;
    double dx = (widget_w > sld_w) ? (widget_w - sld_w) / 2.0 : 0;
    double dy = (widget_h > sld_h) ? (widget_h - sld_h) / 2.0 : 0;
    double lx = mx - dx;
    double ly = my - dy;

    for (int i = 0; i < count; i++) {
        SldEquipment *e = &equip[i];
        if (e->type == EQUIP_BUSBAR || e->type == EQUIP_LABEL) continue;
        if (lx >= e->x && lx <= e->x + e->w &&
            ly >= e->y && ly <= e->y + e->h)
            return i;
    }
    return -1;
}

/* ============================================================
 *  Cairo drawing primitives
 * ============================================================ */

static void draw_busbar(cairo_t *cr, double x1, double x2, double y) {
    cairo_set_source_rgb(cr, 0.9, 0.4, 0.1);  /* Orange busbar */
    cairo_set_line_width(cr, 4.0);
    cairo_move_to(cr, x1, y);
    cairo_line_to(cr, x2, y);
    cairo_stroke(cr);
}

/* Draw a line with a subtle 'bloom' glow effect */
static void draw_neon_line(cairo_t *cr, double x1, double y1, double x2, double y2, double r, double g, double b, double w) {
    /* Outer glow */
    cairo_set_source_rgba(cr, r, g, b, 0.15);
    cairo_set_line_width(cr, w * 3.0);
    cairo_move_to(cr, x1, y1); cairo_line_to(cr, x2, y2); cairo_stroke(cr);
    
    /* Inner glow */
    cairo_set_source_rgba(cr, r, g, b, 0.4);
    cairo_set_line_width(cr, w * 1.5);
    cairo_move_to(cr, x1, y1); cairo_line_to(cr, x2, y2); cairo_stroke(cr);

    /* Bright core */
    cairo_set_source_rgba(cr, r + 0.2, g + 0.2, b + 0.2, 1.0);
    cairo_set_line_width(cr, w);
    cairo_move_to(cr, x1, y1); cairo_line_to(cr, x2, y2); cairo_stroke(cr);
}

static void draw_line(cairo_t *cr, double x1, double y1, double x2, double y2) {
    /* Feeder lines - thinner and muted */
    cairo_set_source_rgb(cr, 0.31, 0.33, 0.37);
    cairo_set_line_width(cr, 1.5);
    cairo_move_to(cr, x1, y1);
    cairo_line_to(cr, x2, y2);
    cairo_stroke(cr);
}

static void draw_feeder_line(cairo_t *cr, double cx, double y1, double y2) {
    draw_line(cr, cx, y1, cx, y2);
}

static void draw_bay_line(cairo_t *cr, double x1, double y1, double x2, double y2, gboolean active) {
    if (active) {
        /* A deeper/darker neon blue for active bays */
        draw_neon_line(cr, x1, y1, x2, y2, 0.0, 0.6, 0.9, 1.5);
    } else {
        draw_line(cr, x1, y1, x2, y2);
    }
}

static void draw_bay_feeder(cairo_t *cr, double cx, double y1, double y2, gboolean active) {
    draw_bay_line(cr, cx, y1, cx, y2, active);
}

/* Circuit breaker: Cyber-Tech hollow/filled box */
static void draw_cb(cairo_t *cr, SldEquipment *e) {
    double r, g, b;
    sld_state_color(e->state, &r, &g, &b);
    double cx = e->x + e->w / 2;
    double cy = e->y + e->h / 2;
    double s = e->w * 0.4;

    /* Hollow frame */
    cairo_set_source_rgb(cr, r, g, b);
    cairo_set_line_width(cr, 2.0);
    cairo_rectangle(cr, cx - s, cy - s, s * 2, s * 2);
    
    if (e->state == DBPOS_CLOSED) {
        cairo_fill_preserve(cr);
        /* Inner glowing effect for active CB */
        cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.4);
        cairo_rectangle(cr, cx - s + 2, cy - s + 2, s * 2 - 4, s * 2 - 4);
        cairo_fill(cr);
    } else {
        cairo_stroke(cr);
    }
}

/* Disconnector: two angled lines (knife switch symbol) */
static void draw_ds(cairo_t *cr, SldEquipment *e) {
    double r, g, b;
    sld_state_color(e->state, &r, &g, &b);
    double cx = e->x + e->w / 2;
    double cy = e->y + e->h / 2;
    double s = e->w * 0.35;

    cairo_set_source_rgb(cr, r, g, b);
    cairo_set_line_width(cr, 3.0);

    if (e->state == DBPOS_CLOSED) {
        /* Closed: vertical line */
        cairo_move_to(cr, cx, cy - s);
        cairo_line_to(cr, cx, cy + s);
    } else {
        /* Open: blade swung widely open to the left */
        cairo_move_to(cr, cx, cy + s);
        cairo_line_to(cr, cx - s * 1.4, cy - s * 0.2);
    }
    cairo_stroke(cr);

    /* Contact points */
    cairo_arc(cr, cx, cy - s, 3, 0, 2 * M_PI);
    cairo_fill(cr);
    cairo_arc(cr, cx, cy + s, 3, 0, 2 * M_PI);
    cairo_fill(cr);
}

/* Earth switch: horizontal DS blade branching off feeder, ground symbol at tip */
static void draw_earth(cairo_t *cr, SldEquipment *e) {
    double r, g, b;
    sld_state_color(e->state, &r, &g, &b);
    double cx = e->x + e->w / 2;
    double cy = e->y + e->h / 2;
    double s = e->w * 0.35;

    /* Horizontal connection line from feeder to ES switch */
    cairo_set_source_rgb(cr, 0.6, 0.6, 0.65);
    cairo_set_line_width(cr, 2.0);
    
    /* ES is offset by 45 pixels from the main vertical feeder. 
     * To connect without a gap, start exactly at cx - 45.0 */
    cairo_move_to(cr, cx - 45.0, cy);
    cairo_line_to(cr, cx - s, cy);
    cairo_stroke(cr);

    /* DS blade (horizontal) */
    cairo_set_source_rgb(cr, r, g, b);
    cairo_set_line_width(cr, 3.0);

    /* Left contact point */
    cairo_arc(cr, cx - s, cy, 3, 0, 2 * M_PI);
    cairo_fill(cr);

    if (e->state == DBPOS_CLOSED) {
        /* Closed: glowing line to right contact */
        draw_neon_line(cr, cx - s, cy, cx + s, cy, r, g, b, 3.0);
    } else {
        /* Open: angled blade upward */
        cairo_set_source_rgb(cr, r, g, b);
        cairo_set_line_width(cr, 2.5);
        cairo_move_to(cr, cx - s, cy);
        cairo_line_to(cr, cx + s * 0.3, cy - s * 1.2);
        cairo_stroke(cr);
    }

    /* Right contact point */
    cairo_set_source_rgb(cr, r, g, b);
    cairo_arc(cr, cx + s, cy, 3, 0, 2 * M_PI);
    cairo_fill(cr);

    /* Ground symbol path: horizontal line from contact, then vertical line down */
    double h_len = e->w * 1.5; /* length of horizontal line (longer than the switch itself) */
    double v_len = 15.0; /* length of vertical line pointing down */
    double gx = cx + s + h_len;
    double gy = cy + v_len;

    cairo_set_source_rgb(cr, r, g, b);
    cairo_set_line_width(cr, 2.0);

    /* Draw the L-shaped connector (horizontal then vertical) */
    cairo_move_to(cr, cx + s, cy);
    cairo_line_to(cr, gx, cy);
    cairo_line_to(cr, gx, gy);
    cairo_stroke(cr);

    /* Ground lines (3 horizontal, decreasing width) */
    for (int i = 0; i < 3; i++) {
        double w_h = s * (1.0 - i * 0.3);
        double yy = gy + i * 4;
        cairo_move_to(cr, gx - w_h, yy);
        cairo_line_to(cr, gx + w_h, yy);
        cairo_stroke(cr);
    }
}
/* ============================================================
 *  Additional UI Symbols
 * ============================================================ */

/* Draw an ANSI 3-winding transformer symbol:
 * Three overlapping circles arranged in a triangle,
 * with vertical lead lines entering from top and exiting at bottom-left and bottom-right */
static void draw_ansi_transformer(cairo_t *cr, double cx, double y) {
    cairo_set_source_rgb(cr, 0.8, 0.8, 0.8);
    cairo_set_line_width(cr, 1.5);

    double r = 16.0;  /* Circle radius */

    /* Triangle centres:
     *   top circle    — directly above, serves as the primary winding
     *   bottom-left   — secondary winding 1
     *   bottom-right  — secondary winding 2
     * All three overlap at the centre of the triangle */
    double top_x  = cx,         top_y  = y + r;
    double bl_x   = cx - r,     bl_y   = y + r + r * 1.4;
    double br_x   = cx + r,     br_y   = y + r + r * 1.4;

    /* Top lead line from feeder to top circle */
    cairo_move_to(cr, cx, y);
    cairo_line_to(cr, cx, top_y - r);
    cairo_stroke(cr);

    /* Draw three circles */
    cairo_arc(cr, top_x, top_y, r, 0, 2 * M_PI);
    cairo_stroke(cr);
    cairo_arc(cr, bl_x, bl_y, r, 0, 2 * M_PI);
    cairo_stroke(cr);
    cairo_arc(cr, br_x, br_y, r, 0, 2 * M_PI);
    cairo_stroke(cr);
}

/* Draw a downward arrow for line bay feeds */
static void draw_downward_arrow(cairo_t *cr, double cx, double y) {
    cairo_set_source_rgb(cr, 0.8, 0.8, 0.8);
    cairo_set_line_width(cr, 2.0);
    
    cairo_move_to(cr, cx, y);
    cairo_line_to(cr, cx, y + 25);
    
    /* Arrow head */
    cairo_move_to(cr, cx - 6, y + 17);
    cairo_line_to(cr, cx, y + 25);
    cairo_line_to(cr, cx + 6, y + 17);
    
    cairo_stroke(cr);
}


/* Bay label */
static void draw_bay_label(cairo_t *cr, const SldBayInfo *bay, double offset_y) {
    cairo_set_source_rgb(cr, 0.75, 0.75, 0.8);

    /* Split by newline */
    char buf[64];
    strncpy(buf, bay->name, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    char *line1 = buf;
    char *line2 = strchr(buf, '\n');
    if (line2) { *line2 = '\0'; line2++; }

    draw_text_pango(cr, line1, "Roboto Bold 12", bay->cx, SLD_FEEDER_Y + 15 + offset_y, TRUE, FALSE);

    if (line2) {
        cairo_set_source_rgb(cr, 0.45, 0.5, 0.55);
        draw_text_pango(cr, line2, "Inter Regular 10", bay->cx, SLD_FEEDER_Y + 30 + offset_y, TRUE, FALSE);
    }
}

/* Equipment label */
static void draw_equip_label(cairo_t *cr, SldEquipment *e) {
    cairo_set_source_rgb(cr, 0.65, 0.65, 0.7);
    
    int w, h;
    PangoLayout *layout = pango_cairo_create_layout(cr);
    pango_layout_set_text(layout, e->label, -1);
    PangoFontDescription *desc = pango_font_description_from_string("Roboto Medium 9");
    pango_layout_set_font_description(layout, desc);
    pango_font_description_free(desc);
    
    pango_layout_get_pixel_size(layout, &w, &h);
    
    double lx, ly;
    if (e->type == EQUIP_DS_BUS) {
        if (strstr(e->label, "DS-A")) {
            lx = e->x - w - 8.0;
        } else {
            lx = e->x + e->w + 2.0;  /* Moved further to the left (closer to the switch) */
        }
        ly = e->y + e->h / 2 - h / 2.0;
    } else if (e->type == EQUIP_EARTH) {
        /* ES shifted slightly left and moved upward */
        lx = e->x + e->w / 2 - w / 2.0 - 5.0;
        ly = e->y + e->h + 0.0;
    } else {
        /* Standard layout (e.g. Line DS, CB): positioned to the left */
        lx = e->x - w - 8.0;
        ly = e->y + e->h / 2 - h / 2.0;
        /* Coupler CB: shift further left to clear the horizontal connectors */
        if (e->type == EQUIP_CB && e->bay_index == 3) {
            lx = e->x - w - 20.0;
        }
    }
    
    cairo_move_to(cr, lx, ly);
    pango_cairo_update_layout(cr, layout);
    pango_cairo_show_layout(cr, layout);
    
    g_object_unref(layout);
}

/* ============================================================
 *  Main SLD drawing function
 * ============================================================ */
void sld_draw(cairo_t *cr, int width, int height,
              SldEquipment *equip, int count,
              const SldBayInfo *bays, int num_bays)
{
    (void)width; (void)height;

    /* Background - Deep Charcoal / Midnight Blue */
    cairo_set_source_rgb(cr, 0.043, 0.055, 0.078);
    cairo_paint(cr);

    /* Title (fixed top-left, before centering transform) */
    cairo_set_source_rgb(cr, 0.85, 0.85, 0.9);
    draw_text_pango(cr, "Single Line Diagram", "Inter Bold 15", 20, 20, FALSE, FALSE);

    /* Center the SLD on-screen */
    double sld_w = 1250.0;
    double sld_h = 500.0;
    double dx = (width > sld_w)  ? (width  - sld_w) / 2.0 : 0;
    double dy = (height > sld_h) ? (height - sld_h) / 2.0 : 0;
    cairo_translate(cr, dx, dy);

    /* Draw Bus A and Bus B */
    double bus_x_start = 50;
    double bus_x_end = 1200;

    /* Cyber-Tech gradient busbars with neon bloom */
    draw_neon_line(cr, bus_x_start, SLD_BUS1_Y, bus_x_end, SLD_BUS1_Y, 0.0, 0.94, 1.0, 4.0);
    draw_neon_line(cr, bus_x_start, SLD_BUS2_Y, bus_x_end, SLD_BUS2_Y, 0.0, 0.94, 1.0, 4.0);
    
    /* Bus labels */
    cairo_set_source_rgb(cr, 0.9, 0.4, 0.1);
    draw_text_pango(cr, "BUS A", "Roboto Bold 10", bus_x_start - 55, SLD_BUS1_Y, FALSE, TRUE);
    draw_text_pango(cr, "BUS B", "Roboto Bold 10", bus_x_start - 55, SLD_BUS2_Y, FALSE, TRUE);

    /* Draw feeder lines and equipment for each bay */
    for (int b = 0; b < num_bays && b < SLD_NUM_BAYS; b++) {
        double cx = bays[b].cx;

        /* Feeder line segments: leave gaps for the DS/CB symbols so there is no line when OPEN */
        double ds_s = SLD_EQUIP_W * 0.35;
        double cb_s = SLD_EQUIP_W * 0.4;
        double b_off = SLD_DS_OFFSET;

        /* Determine bay active status */
        gboolean ds_a_closed = FALSE;
        gboolean ds_b_closed = FALSE;
        gboolean cb_closed = FALSE;
        gboolean line_ds_closed = FALSE;

        for (int i = 0; i < count; i++) {
            if (equip[i].bay_index == b) {
                if (equip[i].type == EQUIP_DS_BUS) {
                    if (strstr(equip[i].label, "DS-A") && equip[i].state == DBPOS_CLOSED) ds_a_closed = TRUE;
                    if (strstr(equip[i].label, "DS-B") && equip[i].state == DBPOS_CLOSED) ds_b_closed = TRUE;
                }
                if (equip[i].type == EQUIP_CB && equip[i].state == DBPOS_CLOSED) cb_closed = TRUE;
                if (equip[i].type == EQUIP_DS_LINE && equip[i].state == DBPOS_CLOSED) line_ds_closed = TRUE;
            }
        }

        if (b == 3) {
            /* E04 COUPLER — parallel horizontal branches to CB */
            double h_y = SLD_CB_Y;  /* Both horizontals at the same Y for parallel alignment */

            /* Left branch (Bus A side): bus → DS-A → vertical down → horizontal to CB */
            draw_neon_line(cr, cx - b_off, SLD_BUS1_Y, cx - b_off, SLD_BUS_DS_Y - ds_s, 0.0, 0.94, 1.0, 1.5);
            draw_bay_feeder(cr, cx - b_off, SLD_BUS_DS_Y + ds_s, h_y, ds_a_closed);
            draw_bay_line(cr, cx - b_off, h_y, cx - cb_s, h_y, ds_a_closed);          /* horizontal to top-left of CB */

            /* Right branch (Bus B side): bus → DS-B → vertical down → horizontal to CB */
            draw_neon_line(cr, cx + b_off, SLD_BUS2_Y, cx + b_off, SLD_BUS_DS_Y - ds_s, 0.0, 0.94, 1.0, 1.5);
            draw_bay_feeder(cr, cx + b_off, SLD_BUS_DS_Y + ds_s, h_y, ds_b_closed);
            draw_bay_line(cr, cx + cb_s, h_y, cx + b_off, h_y, ds_b_closed);          /* horizontal from right of CB */

            draw_bay_label(cr, &bays[b], 0);
            continue;
        }

        gboolean pre_cb_active = (ds_a_closed || ds_b_closed);
        gboolean post_cb_active = (pre_cb_active && cb_closed);
        gboolean post_line_active = (post_cb_active && line_ds_closed);

        /* Normal Bays: Left branch Bus A DS */
        draw_neon_line(cr, cx - b_off, SLD_BUS1_Y, cx - b_off, SLD_BUS_DS_Y - ds_s, 0.0, 0.94, 1.0, 1.5);
        /* Right branch Bus B DS */
        draw_neon_line(cr, cx + b_off, SLD_BUS2_Y, cx + b_off, SLD_BUS_DS_Y - ds_s, 0.0, 0.94, 1.0, 1.5);
        
        /* Vertical stubs down from the bus disconnectors to the tie line */
        double tie_y = SLD_BUS_DS_Y + ds_s + 30.0;
        draw_bay_feeder(cr, cx - b_off, SLD_BUS_DS_Y + ds_s, tie_y, ds_a_closed);
        draw_bay_feeder(cr, cx + b_off, SLD_BUS_DS_Y + ds_s, tie_y, ds_b_closed);

        /* Horizontal tie connecting the bottom of both Bus A and Bus B Disconnectors */
        draw_bay_line(cr, cx - b_off, tie_y, cx + b_off, tie_y, pre_cb_active);
        
        /* Center vertical down to CB (with extra length before the CB) */
        draw_bay_feeder(cr, cx, tie_y, SLD_CB_Y - cb_s, pre_cb_active);
        
        /* Bottom of CB down to top of Line DS */
        draw_bay_feeder(cr, cx, SLD_CB_Y + cb_s, SLD_LINE_DS_Y - ds_s, post_cb_active);

        /* Bottom of Line DS down to ES branch level */
        draw_bay_feeder(cr, cx, SLD_LINE_DS_Y + ds_s, SLD_EARTH_Y, post_line_active);
        
        /* Continue down to the feeder label */
        draw_bay_feeder(cr, cx, SLD_EARTH_Y, SLD_FEEDER_Y, post_line_active);

        double label_offset = 60.0; /* Constant offset to keep all labels aligned horizontally */
        if (b < 3) {
            /* Transformer bays E01-E03 */
            draw_ansi_transformer(cr, cx, SLD_FEEDER_Y);
        } else if (b >= 4) {
            /* Line bays E05-E06 */
            draw_downward_arrow(cr, cx, SLD_FEEDER_Y);
        }

        /* Bay label */
        draw_bay_label(cr, &bays[b], label_offset);
    }

    /* Draw all equipment symbols */
    for (int i = 0; i < count; i++) {
        SldEquipment *e = &equip[i];

        switch (e->type) {
        case EQUIP_CB:
            draw_cb(cr, e);
            break;
        case EQUIP_DS_BUS:
        case EQUIP_DS_LINE:
            draw_ds(cr, e);
            break;
        case EQUIP_EARTH:
            draw_earth(cr, e);
            break;
        default:
            break;
        }

        draw_equip_label(cr, e);
    }

    /* Legend */
    double lx = 20, ly = height - 40;

    cairo_set_source_rgb(cr, 0.2, 0.85, 0.3);
    cairo_rectangle(cr, lx, ly, 12, 12); cairo_fill(cr);
    cairo_set_source_rgb(cr, 0.7, 0.7, 0.7);
    draw_text_pango(cr, "OPEN", "Sans 10", lx + 16, ly, FALSE, FALSE);

    cairo_set_source_rgb(cr, 0.95, 0.2, 0.2);
    cairo_rectangle(cr, lx + 70, ly, 12, 12); cairo_fill(cr);
    cairo_set_source_rgb(cr, 0.7, 0.7, 0.7);
    draw_text_pango(cr, "CLOSED", "Sans 10", lx + 86, ly, FALSE, FALSE);

    cairo_set_source_rgb(cr, 0.95, 0.85, 0.1);
    cairo_rectangle(cr, lx + 160, ly, 12, 12); cairo_fill(cr);
    cairo_set_source_rgb(cr, 0.7, 0.7, 0.7);
    draw_text_pango(cr, "INTERMEDIATE", "Sans 10", lx + 176, ly, FALSE, FALSE);
}
