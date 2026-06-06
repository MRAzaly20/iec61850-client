#include "iec61850_app.h"
#include <stdio.h>
#include <string.h>

/* ================================================================== */
/*  IecTreeItem GObject (left pane — tree explorer)                   */
/* ================================================================== */

struct _IecTreeItemClass { GObjectClass parent_class; };
G_DEFINE_TYPE(IecTreeItem, iec_tree_item, G_TYPE_OBJECT)

static void iec_tree_item_finalize(GObject *obj) {
    IecTreeItem *i = IEC_TREE_ITEM(obj);
    g_free(i->name); g_free(i->icon);
    G_OBJECT_CLASS(iec_tree_item_parent_class)->finalize(obj);
}
static void iec_tree_item_class_init(IecTreeItemClass *k) {
    G_OBJECT_CLASS(k)->finalize = iec_tree_item_finalize;
}
static void iec_tree_item_init(IecTreeItem *s) { (void)s; }

static IecTreeItem *
iec_tree_item_new(const char *name, const char *icon, NodeType nt, IedModelNode *mn) {
    IecTreeItem *i = g_object_new(IEC_TYPE_TREE_ITEM, NULL);
    i->name = g_strdup(name); i->icon = g_strdup(icon);
    i->node_type = nt; i->model_node = mn;
    return i;
}

/* ================================================================== */
/*  IecRowItem GObject (right pane — data attribute table)            */
/* ================================================================== */

struct _IecRowItemClass { GObjectClass parent_class; };
G_DEFINE_TYPE(IecRowItem, iec_row_item, G_TYPE_OBJECT)

static void iec_row_item_finalize(GObject *obj) {
    IecRowItem *i = IEC_ROW_ITEM(obj);
    g_free(i->name); g_free(i->value); g_free(i->type_str);
    g_free(i->mms_type); g_free(i->timestamp); g_free(i->description);
    g_free(i->fc); g_free(i->badge_type);
    G_OBJECT_CLASS(iec_row_item_parent_class)->finalize(obj);
}
static void iec_row_item_class_init(IecRowItemClass *k) {
    G_OBJECT_CLASS(k)->finalize = iec_row_item_finalize;
}
static void iec_row_item_init(IecRowItem *s) { (void)s; }

static IecRowItem *
iec_row_item_new(IedModelNode *mn) {
    IecRowItem *i = g_object_new(IEC_TYPE_ROW_ITEM, NULL);
    i->name        = g_strdup(mn->name);
    i->value       = g_strdup(mn->value       ? mn->value       : "");
    i->type_str    = g_strdup(mn->description  ? mn->description : "");
    i->mms_type    = g_strdup(mn->mms_type     ? mn->mms_type    : "");
    i->timestamp   = g_strdup(mn->timestamp    ? mn->timestamp   : "");
    i->description = g_strdup(mn->description  ? mn->description : "");
    i->fc          = g_strdup(mn->fc           ? mn->fc          : "");
    i->badge_type  = g_strdup(mn->type == NODE_DO ? "DO" : "DA");
    i->node_type   = mn->type;
    i->model_node  = mn;
    return i;
}

/* ================================================================== */
/*  Helper functions                                                  */
/* ================================================================== */

static const char *node_type_badge_css(NodeType t) {
    switch (t) {
        case NODE_DO: return "badge-do";
        case NODE_DA: return "badge-da";
        default:      return "";
    }
}

static const char *fc_badge_css(const char *fc) {
    if (!fc || !*fc) return "badge-fc";
    if (g_strcmp0(fc, "MX") == 0) return "badge-mx";
    if (g_strcmp0(fc, "ST") == 0) return "badge-st";
    if (g_strcmp0(fc, "CF") == 0) return "badge-cf";
    if (g_strcmp0(fc, "CO") == 0) return "badge-co";
    if (g_strcmp0(fc, "DC") == 0) return "badge-dc";
    return "badge-fc";
}

/* ================================================================== */
/*  Status bar                                                        */
/* ================================================================== */

void set_status(AppState *app, const char *msg, const char *css_class) {
    gtk_label_set_text(GTK_LABEL(app->status_label), msg);
    GtkWidget *w = app->status_label;
    gtk_widget_remove_css_class(w, "status-connected");
    gtk_widget_remove_css_class(w, "status-disconnected");
    gtk_widget_remove_css_class(w, "status-info");
    if (css_class) gtk_widget_add_css_class(w, css_class);
}

/* ================================================================== */
/*  Populate left pane — IED explorer tree                            */
/* ================================================================== */

static void add_tree_children(GListStore *store, IedModelNode *parent);

static GListModel *
tree_children_func(gpointer item, gpointer user_data)
{
    (void)user_data;
    IecTreeItem *ti = IEC_TREE_ITEM(item);
    IedModelNode *mn = ti->model_node;
    if (!mn || !mn->children || mn->children->len == 0) return NULL;

    /* Only show LD and LN levels in the explorer */
    gboolean has_explorable = FALSE;
    for (guint i = 0; i < mn->children->len; i++) {
        IedModelNode *c = g_ptr_array_index(mn->children, i);
        if (c->type == NODE_LD || c->type == NODE_LN) { has_explorable = TRUE; break; }
    }
    if (!has_explorable) return NULL;

    GListStore *child_store = g_list_store_new(IEC_TYPE_TREE_ITEM);
    for (guint i = 0; i < mn->children->len; i++) {
        IedModelNode *c = g_ptr_array_index(mn->children, i);
        if (c->type != NODE_LD && c->type != NODE_LN) continue;
        const char *icon = (c->type == NODE_LD) ? "drive-harddisk-symbolic" : "folder-symbolic";
        IecTreeItem *ci = iec_tree_item_new(c->name, icon, c->type, c);
        g_list_store_append(child_store, ci);
        g_object_unref(ci);
    }
    return G_LIST_MODEL(child_store);
}

void populate_tree_view(AppState *app) {
    g_list_store_remove_all(app->tree_store);
    if (!app->ui_model_root) return;

    for (guint i = 0; i < app->ui_model_root->children->len; i++) {
        IedModelNode *ld = g_ptr_array_index(app->ui_model_root->children, i);
        IecTreeItem *item = iec_tree_item_new(ld->name, "drive-harddisk-symbolic", NODE_LD, ld);
        g_list_store_append(app->tree_store, item);
        g_object_unref(item);
    }
}

/* ================================================================== */
/*  Populate right pane — Data Objects / Attributes for selected LN   */
/* ================================================================== */

static void
add_do_children_recursive(GListStore *store, IedModelNode *parent)
{
    for (guint i = 0; i < parent->children->len; i++) {
        IedModelNode *child = g_ptr_array_index(parent->children, i);
        IecRowItem *ri = iec_row_item_new(child);
        g_list_store_append(store, ri);
        g_object_unref(ri);
    }
}

static GListModel *
data_children_func(gpointer item, gpointer user_data)
{
    (void)user_data;
    IecRowItem *ri = IEC_ROW_ITEM(item);
    IedModelNode *mn = ri->model_node;
    if (!mn || !mn->children || mn->children->len == 0) return NULL;

    GListStore *child_store = g_list_store_new(IEC_TYPE_ROW_ITEM);
    add_do_children_recursive(child_store, mn);
    return G_LIST_MODEL(child_store);
}

void populate_data_view(AppState *app, IedModelNode *ln_node) {
    app->selected_ln = ln_node;
    g_list_store_remove_all(app->data_store);

    if (!ln_node) return;

    /* Update breadcrumb */
    char path[512];
    snprintf(path, sizeof(path), "  %s", ln_node->ref);
    gtk_label_set_text(GTK_LABEL(app->path_label), path);

    /* Add DOs under this LN */
    for (guint i = 0; i < ln_node->children->len; i++) {
        IedModelNode *dobj = g_ptr_array_index(ln_node->children, i);
        IecRowItem *ri = iec_row_item_new(dobj);
        g_list_store_append(app->data_store, ri);
        g_object_unref(ri);
    }
}

/* ================================================================== */
/*  Tree explorer — selection callback                                */
/* ================================================================== */

static void
on_tree_selection_changed(GtkSelectionModel *sel, guint pos, guint n, gpointer user_data)
{
    (void)pos; (void)n;
    AppState *app = (AppState *)user_data;

    GtkBitset *bs = gtk_selection_model_get_selection(sel);
    if (gtk_bitset_is_empty(bs)) return;
    guint idx = gtk_bitset_get_nth(bs, 0);

    GtkTreeListRow *row = GTK_TREE_LIST_ROW(
        g_list_model_get_item(G_LIST_MODEL(sel), idx));
    if (!row) return;

    IecTreeItem *ti = IEC_TREE_ITEM(gtk_tree_list_row_get_item(row));
    g_object_unref(row);
    if (!ti) return;

    /* If it's an LN, populate right pane */
    if (ti->node_type == NODE_LN) {
        populate_data_view(app, ti->model_node);
    } else if (ti->node_type == NODE_LD) {
        /* Show first LN of this LD, or clear */
        IedModelNode *ld = ti->model_node;
        if (ld->children->len > 0) {
            IedModelNode *first_ln = g_ptr_array_index(ld->children, 0);
            if (first_ln->type == NODE_LN)
                populate_data_view(app, first_ln);
        }
    }
    g_object_unref(ti);
}

/* ================================================================== */
/*  Signal handlers                                                   */
/* ================================================================== */

static void on_connect_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    AppState *app = (AppState *)user_data;

    if (app->explorer_connected) {
        /* Turn off auto poll on disconnect */
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(app->auto_poll_btn), FALSE);
        
        app_disconnect(app);
        sld_disconnect_bays(app);
        gtk_button_set_label(GTK_BUTTON(app->connect_btn), "  Connect");
        gtk_widget_remove_css_class(app->connect_btn, "destructive-action");
        set_status(app, "Disconnected", "status-disconnected");
        return;
    }
    
    app_connect(app);
    sld_connect_bays(app);

    if (app->explorer_connected) {
        gtk_button_set_label(GTK_BUTTON(app->connect_btn), "  Disconnect");
        gtk_widget_add_css_class(app->connect_btn, "destructive-action");
        
        /* Automatically enable auto poll upon successful connection */
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(app->auto_poll_btn), TRUE);
    }
}

static void on_read_all_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    AppState *app = (AppState *)user_data;
    app_read_all_values(app);
}

static gboolean auto_poll_tick(gpointer user_data) {
    AppState *app = (AppState *)user_data;
    if (app->auto_poll) {
        app_read_all_values(app);
    }
    return G_SOURCE_CONTINUE;
}

static void on_auto_poll_toggled(GtkToggleButton *btn, gpointer user_data) {
    AppState *app = (AppState *)user_data;
    app->auto_poll = gtk_toggle_button_get_active(btn);
    if (app->auto_poll) {
        if (app->poll_timer_id == 0) {
            app->poll_timer_id = g_timeout_add(1000, auto_poll_tick, app);
        }
    } else {
        if (app->poll_timer_id != 0) {
            g_source_remove(app->poll_timer_id);
            app->poll_timer_id = 0;
        }
    }
}

/* ================================================================== */
/*  Write Feature — Data row selection + Dialog                       */
/* ================================================================== */

static void
on_data_selection_changed(GtkSelectionModel *sel, guint pos, guint n, gpointer user_data)
{
    (void)pos; (void)n;
    AppState *app = (AppState *)user_data;
    app->selected_da = NULL;

    GtkBitset *bs = gtk_selection_model_get_selection(sel);
    if (gtk_bitset_is_empty(bs)) {
        gtk_widget_set_sensitive(app->write_btn, FALSE);
        gtk_widget_set_tooltip_text(app->write_btn, "Select a Data Attribute");
        return;
    }
    guint idx = gtk_bitset_get_nth(bs, 0);
    GtkTreeListRow *row = GTK_TREE_LIST_ROW(
        g_list_model_get_item(G_LIST_MODEL(sel), idx));
    if (!row) return;

    IecRowItem *ri = IEC_ROW_ITEM(gtk_tree_list_row_get_item(row));
    g_object_unref(row);
    if (!ri || !ri->model_node) return;

    app->selected_da = ri->model_node;
    const char *fc = ri->model_node->fc;

    if (fc && is_node_writable(fc)) {
        gtk_widget_set_sensitive(app->write_btn, TRUE);
        if (g_strcmp0(fc, "CO") == 0)
            gtk_widget_set_tooltip_text(app->write_btn, "Control (FC=CO)");
        else {
            char tip[64];
            snprintf(tip, sizeof(tip), "Write Value (FC=%s)", fc);
            gtk_widget_set_tooltip_text(app->write_btn, tip);
        }
    } else {
        gtk_widget_set_sensitive(app->write_btn, FALSE);
        char tip[64];
        snprintf(tip, sizeof(tip), "Read Only (FC=%s)", fc ? fc : "?");
        gtk_widget_set_tooltip_text(app->write_btn, tip);
    }
    g_object_unref(ri);
}

/* ----- Dialog context structs (file scope for C callbacks) ----- */

typedef struct {
    AppState     *app;
    int           bay_index;
    IedModelNode *da;
    GtkWidget    *input;
    GtkWidget    *dialog;
    gboolean      is_bool;
    gboolean      is_float;
    gboolean      is_int;
} WriteDialogCtx;

static void write_dialog_ctx_free(gpointer data) { g_free(data); }

static void
on_direct_write_confirmed(GtkButton *btn, gpointer ud)
{
    (void)btn;
    WriteDialogCtx *c = (WriteDialogCtx *)ud;
    MmsValue *val = NULL;
    if (c->is_bool) {
        val = MmsValue_newBoolean(gtk_switch_get_active(GTK_SWITCH(c->input)));
    } else if (c->is_float) {
        val = MmsValue_newFloat(gtk_spin_button_get_value(GTK_SPIN_BUTTON(c->input)));
    } else if (c->is_int) {
        val = MmsValue_newIntegerFromInt32((int32_t)gtk_spin_button_get_value(GTK_SPIN_BUTTON(c->input)));
    } else {
        const char *txt = gtk_editable_get_text(GTK_EDITABLE(c->input));
        val = MmsValue_newVisibleString(txt);
    }
    app_write_direct(c->app, c->bay_index, c->da, val);
    gtk_window_destroy(GTK_WINDOW(c->dialog));
}

typedef struct {
    AppState  *app;
    int        bay_index;
    char       doRef[512];
    GtkWidget *ctl_switch;
    GtkWidget *dialog;
} CtlDialogCtx;

static void ctl_dialog_ctx_free(gpointer data) { g_free(data); }

static void
on_control_select_confirmed(GtkButton *btn, gpointer ud)
{
    (void)btn;
    CtlDialogCtx *c = (CtlDialogCtx *)ud;
    MmsValue *ctlVal = MmsValue_newBoolean(
        gtk_switch_get_active(GTK_SWITCH(c->ctl_switch)));
    app_control_operate(c->app, c->bay_index, c->doRef, ctlVal, 1, CTL_ACTION_SELECT);
}

static void
on_control_operate_confirmed(GtkButton *btn, gpointer ud)
{
    (void)btn;
    CtlDialogCtx *c = (CtlDialogCtx *)ud;
    MmsValue *ctlVal = MmsValue_newBoolean(
        gtk_switch_get_active(GTK_SWITCH(c->ctl_switch)));
    app_control_operate(c->app, c->bay_index, c->doRef, ctlVal, 1, CTL_ACTION_OPERATE);
}

static void
on_control_sel_op_confirmed(GtkButton *btn, gpointer ud)
{
    (void)btn;
    CtlDialogCtx *c = (CtlDialogCtx *)ud;
    MmsValue *ctlVal = MmsValue_newBoolean(
        gtk_switch_get_active(GTK_SWITCH(c->ctl_switch)));
    app_control_operate(c->app, c->bay_index, c->doRef, ctlVal, 1, CTL_ACTION_SEL_OP);
}

/* ----- Direct Write Dialog (SP/SV/CF) ----- */

void
show_direct_write_dialog(AppState *app, int bay_index, IedModelNode *da)
{
    GtkWidget *dialog = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(dialog), "Direct Write");
    gtk_window_set_default_size(GTK_WINDOW(dialog), 360, 200);
    gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
    gtk_window_set_transient_for(GTK_WINDOW(dialog), GTK_WINDOW(app->window));

    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_start(box, 16);
    gtk_widget_set_margin_end(box, 16);
    gtk_widget_set_margin_top(box, 16);
    gtk_widget_set_margin_bottom(box, 16);
    gtk_window_set_child(GTK_WINDOW(dialog), box);

    /* Reference label */
    char ref_txt[512];
    snprintf(ref_txt, sizeof(ref_txt), "DA: %s  [FC=%s]", da->ref, da->fc ? da->fc : "?");
    GtkWidget *lbl_ref = gtk_label_new(ref_txt);
    gtk_label_set_xalign(GTK_LABEL(lbl_ref), 0);
    gtk_widget_add_css_class(lbl_ref, "breadcrumb");
    gtk_box_append(GTK_BOX(box), lbl_ref);

    /* Type info */
    char type_txt[256];
    snprintf(type_txt, sizeof(type_txt), "Type: %s / %s",
             da->basic_type ? da->basic_type : "Unknown",
             da->mms_type ? da->mms_type : "Unknown");
    GtkWidget *lbl_type = gtk_label_new(type_txt);
    gtk_label_set_xalign(GTK_LABEL(lbl_type), 0);
    gtk_box_append(GTK_BOX(box), lbl_type);

    /* Current value */
    char cur_txt[256];
    snprintf(cur_txt, sizeof(cur_txt), "Current: %s", da->value ? da->value : "(empty)");
    GtkWidget *lbl_cur = gtk_label_new(cur_txt);
    gtk_label_set_xalign(GTK_LABEL(lbl_cur), 0);
    gtk_box_append(GTK_BOX(box), lbl_cur);

    /* Input widget — choose by basic_type */
    GtkWidget *input = NULL;
    const char *bt = da->basic_type;
    gboolean is_bool = (bt && (g_strcmp0(bt, "BOOLEAN") == 0));
    gboolean is_float = (bt && (g_strcmp0(bt, "FLOAT32") == 0 || g_strcmp0(bt, "FLOAT64") == 0));
    gboolean is_int = (bt && (g_strcmp0(bt, "INT8") == 0 || g_strcmp0(bt, "INT16") == 0 ||
                              g_strcmp0(bt, "INT32") == 0 || g_strcmp0(bt, "INT64") == 0 ||
                              g_strcmp0(bt, "INT8U") == 0 || g_strcmp0(bt, "INT16U") == 0 ||
                              g_strcmp0(bt, "INT32U") == 0 || g_strcmp0(bt, "INT64U") == 0 ||
                              g_strcmp0(bt, "CtlModels") == 0));

    if (is_bool) {
        input = gtk_switch_new();
        gtk_widget_set_halign(input, GTK_ALIGN_START);
        gtk_widget_set_valign(input, GTK_ALIGN_CENTER);
        if (da->value && g_strcmp0(da->value, "true") == 0)
            gtk_switch_set_active(GTK_SWITCH(input), TRUE);
    } else if (is_float) {
        input = gtk_spin_button_new_with_range(-1e12, 1e12, 0.01);
        if (da->value) gtk_spin_button_set_value(GTK_SPIN_BUTTON(input), atof(da->value));
    } else if (is_int) {
        input = gtk_spin_button_new_with_range(-2147483648.0, 2147483647.0, 1.0);
        gtk_spin_button_set_digits(GTK_SPIN_BUTTON(input), 0);
        if (da->value) gtk_spin_button_set_value(GTK_SPIN_BUTTON(input), atof(da->value));
    } else {
        /* Fallback: text entry */
        input = gtk_entry_new();
        if (da->value) gtk_editable_set_text(GTK_EDITABLE(input), da->value);
    }
    gtk_box_append(GTK_BOX(box), input);

    /* Buttons */
    GtkWidget *btn_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(btn_box, GTK_ALIGN_END);

    GtkWidget *btn_cancel = gtk_button_new_with_label("Cancel");
    g_signal_connect_swapped(btn_cancel, "clicked", G_CALLBACK(gtk_window_destroy), dialog);
    gtk_box_append(GTK_BOX(btn_box), btn_cancel);

    WriteDialogCtx *ctx = g_new0(WriteDialogCtx, 1);
    ctx->app = app; ctx->bay_index = bay_index; ctx->da = da; ctx->input = input; ctx->dialog = dialog;
    ctx->is_bool = is_bool; ctx->is_float = is_float; ctx->is_int = is_int;

    GtkWidget *btn_write = gtk_button_new_with_label("Write");
    gtk_widget_add_css_class(btn_write, "suggested-action");
    g_signal_connect_data(btn_write, "clicked",
        G_CALLBACK(on_direct_write_confirmed), ctx,
        (GClosureNotify)write_dialog_ctx_free, 0);
    gtk_box_append(GTK_BOX(btn_box), btn_write);

    gtk_box_append(GTK_BOX(box), btn_box);
    gtk_window_present(GTK_WINDOW(dialog));
}

/* ----- Control Actions Dialog (CO) ----- */

/* Recursively find an IedModelNode by its full ACSI reference path. */
static IedModelNode *
find_node_by_ref(IedModelNode *parent, const char *ref)
{
    if (!parent || !ref) return NULL;
    if (g_strcmp0(parent->ref, ref) == 0) return parent;
    for (guint i = 0; i < parent->children->len; i++) {
        IedModelNode *found = find_node_by_ref(
            g_ptr_array_index(parent->children, i), ref);
        if (found) return found;
    }
    return NULL;
}

void
show_control_dialog(AppState *app, int bay_index, IedModelNode *da)
{
    /* Find the parent DO reference for ControlObjectClient.
       Walk up from the DA until we find a DO-level node. */
    IedModelNode *do_node = da;
    /* If the selected node is a child of Oper/SBO/Cancel, walk up */
    /* For CO DAs the DO ref is typically 2 levels up (DO -> Oper -> ctlVal) */
    /* We'll use a heuristic: strip after the last known CO sub-structure */
    char doRef[512];
    g_strlcpy(doRef, da->ref, sizeof(doRef));
    /* Strip Oper/SBO/SBOw/Cancel and anything below from the ref */
    char *oper_pos = strstr(doRef, ".Oper");
    if (oper_pos) *oper_pos = '\0';
    char *sbo_pos = strstr(doRef, ".SBO");
    if (sbo_pos) *sbo_pos = '\0';
    char *cancel_pos = strstr(doRef, ".Cancel");
    if (cancel_pos) *cancel_pos = '\0';
    /* Also strip leaf DAs like .ctlVal, .stVal if at DO level */
    char *ctlval_pos = strstr(doRef, ".ctlVal");
    if (ctlval_pos) *ctlval_pos = '\0';

    GtkWidget *dialog = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(dialog), "Control Actions");
    gtk_window_set_default_size(GTK_WINDOW(dialog), 400, 260);
    gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
    gtk_window_set_transient_for(GTK_WINDOW(dialog), GTK_WINDOW(app->window));

    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_start(box, 16);
    gtk_widget_set_margin_end(box, 16);
    gtk_widget_set_margin_top(box, 16);
    gtk_widget_set_margin_bottom(box, 16);
    gtk_window_set_child(GTK_WINDOW(dialog), box);

    char ref_txt[512];
    snprintf(ref_txt, sizeof(ref_txt), "DO: %s  [Control]", doRef);
    GtkWidget *lbl_ref = gtk_label_new(ref_txt);
    gtk_label_set_xalign(GTK_LABEL(lbl_ref), 0);
    gtk_widget_add_css_class(lbl_ref, "breadcrumb");
    gtk_box_append(GTK_BOX(box), lbl_ref);

    /* ctlVal input — default to boolean switch for SPC/DPC */
    GtkWidget *lbl_ctl = gtk_label_new("Control Value (Boolean):");
    gtk_label_set_xalign(GTK_LABEL(lbl_ctl), 0);
    gtk_box_append(GTK_BOX(box), lbl_ctl);

    GtkWidget *ctl_switch = gtk_switch_new();
    gtk_widget_set_halign(ctl_switch, GTK_ALIGN_START);
    gtk_widget_set_valign(ctl_switch, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(box), ctl_switch);

    /* Resolve ctlModel from the discovered model tree for this connection.
     * Prefer the bay-specific model_root when operating an SLD element. */
    IedModelNode *model_root = NULL;
    if (bay_index >= 0 && bay_index < SLD_NUM_BAYS)
        model_root = app->bays_con[bay_index].model_root;
    if (!model_root)
        model_root = app->ui_model_root;

    const char *model_str = "(automatic detection)";
    if (model_root) {
        IedModelNode *do_node = find_node_by_ref(model_root, doRef);
        if (do_node) {
            for (guint ci = 0; ci < do_node->children->len; ci++) {
                IedModelNode *ch = g_ptr_array_index(do_node->children, ci);
                if (g_strcmp0(ch->name, "ctlModel") == 0 && ch->value) {
                    model_str = ch->value;
                    break;
                }
            }
        }
    }

    char model_lbl_txt[256];
    snprintf(model_lbl_txt, sizeof(model_lbl_txt), "ctlModel: %s", model_str);
    GtkWidget *lbl_model = gtk_label_new(model_lbl_txt);
    gtk_label_set_xalign(GTK_LABEL(lbl_model), 0);
    gtk_box_append(GTK_BOX(box), lbl_model);

    /* Buttons */
    GtkWidget *btn_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(btn_box, GTK_ALIGN_END);

    GtkWidget *btn_cancel = gtk_button_new_with_label("Cancel");
    g_signal_connect_swapped(btn_cancel, "clicked", G_CALLBACK(gtk_window_destroy), dialog);
    gtk_box_append(GTK_BOX(btn_box), btn_cancel);

    CtlDialogCtx *ctx = g_new0(CtlDialogCtx, 1);
    ctx->app = app; ctx->bay_index = bay_index; g_strlcpy(ctx->doRef, doRef, sizeof(ctx->doRef));
    ctx->ctl_switch = ctl_switch; ctx->dialog = dialog;

    /* Bind context lifecycle to the dialog window */
    g_object_set_data_full(G_OBJECT(dialog), "ctx", ctx, ctl_dialog_ctx_free);

    GtkWidget *btn_select = gtk_button_new_with_label("Select SBO");
    gtk_widget_add_css_class(btn_select, "suggested-action");
    g_signal_connect(btn_select, "clicked", G_CALLBACK(on_control_select_confirmed), ctx);
    gtk_box_append(GTK_BOX(btn_box), btn_select);

    GtkWidget *btn_operate = gtk_button_new_with_label("Operate");
    gtk_widget_add_css_class(btn_operate, "destructive-action");
    g_signal_connect(btn_operate, "clicked", G_CALLBACK(on_control_operate_confirmed), ctx);
    gtk_box_append(GTK_BOX(btn_box), btn_operate);

    GtkWidget *btn_sel_op = gtk_button_new_with_label("Select & Operate");
    gtk_widget_add_css_class(btn_sel_op, "destructive-action");
    g_signal_connect(btn_sel_op, "clicked", G_CALLBACK(on_control_sel_op_confirmed), ctx);
    gtk_box_append(GTK_BOX(btn_box), btn_sel_op);

    gtk_box_append(GTK_BOX(box), btn_box);
    gtk_window_present(GTK_WINDOW(dialog));
}

/* ----- Write button click handler ----- */

static int get_bay_index_from_ref(const char *ref) {
    if (!ref) return -1;
    for (int i = 0; i < SLD_NUM_BAYS; i++) {
        if (strncmp(ref, sld_bays[i].ied_prefix, strlen(sld_bays[i].ied_prefix)) == 0) {
            return i;
        }
    }
    return -1;
}

static void on_write_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    AppState *app = (AppState *)user_data;
    IedModelNode *da = app->selected_da;
    if (!da || !da->fc) return;

    /* Since this is from the IED explorer (Data View), we write to the explorer connection (bay_index = -1) */
    if (g_strcmp0(da->fc, "CO") == 0) {
        show_control_dialog(app, -1, da);
    } else {
        show_direct_write_dialog(app, -1, da);
    }
}

/* ================================================================== */
/*  Column factories — LEFT PANE TREE                                 */
/* ================================================================== */

static void tree_setup(GtkSignalListItemFactory *f, GtkListItem *li, gpointer d) {
    (void)f; (void)d;
    GtkWidget *expander = gtk_tree_expander_new();
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *icon = gtk_image_new();
    GtkWidget *lbl = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(lbl), 0);
    gtk_box_append(GTK_BOX(box), icon);
    gtk_box_append(GTK_BOX(box), lbl);
    gtk_tree_expander_set_child(GTK_TREE_EXPANDER(expander), box);
    gtk_list_item_set_child(li, expander);
}

static void tree_bind(GtkSignalListItemFactory *f, GtkListItem *li, gpointer d) {
    (void)f; (void)d;
    GtkTreeListRow *row = GTK_TREE_LIST_ROW(gtk_list_item_get_item(li));
    GtkWidget *expander = gtk_list_item_get_child(li);
    gtk_tree_expander_set_list_row(GTK_TREE_EXPANDER(expander), row);

    IecTreeItem *ti = IEC_TREE_ITEM(gtk_tree_list_row_get_item(row));
    GtkWidget *box = gtk_tree_expander_get_child(GTK_TREE_EXPANDER(expander));
    GtkWidget *icon = gtk_widget_get_first_child(box);
    GtkWidget *lbl = gtk_widget_get_next_sibling(icon);

    gtk_image_set_from_icon_name(GTK_IMAGE(icon), ti->icon);
    gtk_label_set_text(GTK_LABEL(lbl), ti->name);

    /* Color by type */
    gtk_widget_remove_css_class(lbl, "tree-ld");
    gtk_widget_remove_css_class(lbl, "tree-ln");
    gtk_widget_add_css_class(lbl, ti->node_type == NODE_LD ? "tree-ld" : "tree-ln");

    g_object_unref(ti);
}

/* ================================================================== */
/*  Column factories — RIGHT PANE DATA TABLE                          */
/* ================================================================== */

/* --- Name column with badge + expander --- */
static void name_setup(GtkSignalListItemFactory *f, GtkListItem *li, gpointer d) {
    (void)f; (void)d;
    GtkWidget *expander = gtk_tree_expander_new();
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    GtkWidget *badge_type = gtk_label_new("");
    gtk_widget_add_css_class(badge_type, "badge");
    GtkWidget *badge_fc = gtk_label_new("");
    gtk_widget_add_css_class(badge_fc, "badge");
    GtkWidget *name_lbl = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(name_lbl), 0);
    gtk_box_append(GTK_BOX(box), badge_type);
    gtk_box_append(GTK_BOX(box), badge_fc);
    gtk_box_append(GTK_BOX(box), name_lbl);
    gtk_tree_expander_set_child(GTK_TREE_EXPANDER(expander), box);
    gtk_list_item_set_child(li, expander);
}

static void name_bind(GtkSignalListItemFactory *f, GtkListItem *li, gpointer d) {
    (void)f; (void)d;
    GtkTreeListRow *row = GTK_TREE_LIST_ROW(gtk_list_item_get_item(li));
    GtkWidget *expander = gtk_list_item_get_child(li);
    gtk_tree_expander_set_list_row(GTK_TREE_EXPANDER(expander), row);

    IecRowItem *ri = IEC_ROW_ITEM(gtk_tree_list_row_get_item(row));
    GtkWidget *box = gtk_tree_expander_get_child(GTK_TREE_EXPANDER(expander));
    GtkWidget *badge_type = gtk_widget_get_first_child(box);
    GtkWidget *badge_fc = gtk_widget_get_next_sibling(badge_type);
    GtkWidget *name_lbl = gtk_widget_get_next_sibling(badge_fc);

    /* DO/DA badge */
    gtk_label_set_text(GTK_LABEL(badge_type), ri->badge_type);
    gtk_widget_remove_css_class(badge_type, "badge-do");
    gtk_widget_remove_css_class(badge_type, "badge-da");
    gtk_widget_add_css_class(badge_type, node_type_badge_css(ri->node_type));

    /* FC badge */
    if (ri->fc && ri->fc[0]) {
        gtk_label_set_text(GTK_LABEL(badge_fc), ri->fc);
        gtk_widget_set_visible(badge_fc, TRUE);
        gtk_widget_remove_css_class(badge_fc, "badge-mx");
        gtk_widget_remove_css_class(badge_fc, "badge-st");
        gtk_widget_remove_css_class(badge_fc, "badge-cf");
        gtk_widget_remove_css_class(badge_fc, "badge-co");
        gtk_widget_remove_css_class(badge_fc, "badge-dc");
        gtk_widget_remove_css_class(badge_fc, "badge-fc");
        gtk_widget_add_css_class(badge_fc, fc_badge_css(ri->fc));
    } else {
        gtk_widget_set_visible(badge_fc, FALSE);
    }

    gtk_label_set_text(GTK_LABEL(name_lbl), ri->name);
    g_object_unref(ri);
}

/* --- Simple text column factory helper --- */
typedef const char *(*RowFieldGetter)(IecRowItem *);

typedef struct { RowFieldGetter getter; const char *css; } ColBindData;

static gboolean update_label_tick_cb(GtkWidget *widget, GdkFrameClock *frame_clock, gpointer user_data) {
    (void)frame_clock;
    ColBindData *cbd = (ColBindData *)user_data;
    IecRowItem *ri = g_object_get_data(G_OBJECT(widget), "row-item");
    if (ri) {
        const char *text = cbd->getter(ri);
        if (text && g_strcmp0(gtk_label_get_text(GTK_LABEL(widget)), text) != 0) {
            gtk_label_set_text(GTK_LABEL(widget), text);
        }
    }
    return G_SOURCE_CONTINUE;
}

static void text_col_setup(GtkSignalListItemFactory *f, GtkListItem *li, gpointer d) {
    (void)f;
    ColBindData *cbd = (ColBindData *)d;
    GtkWidget *lbl = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(lbl), 0);
    if (cbd->css) gtk_widget_add_css_class(lbl, cbd->css);
    gtk_list_item_set_child(li, lbl);
    gtk_widget_add_tick_callback(lbl, (GtkTickCallback)update_label_tick_cb, cbd, NULL);
}

static void text_col_bind(GtkSignalListItemFactory *f, GtkListItem *li, gpointer d) {
    (void)f;
    ColBindData *cbd = (ColBindData *)d;
    GtkTreeListRow *row = GTK_TREE_LIST_ROW(gtk_list_item_get_item(li));
    IecRowItem *ri = IEC_ROW_ITEM(gtk_tree_list_row_get_item(row));
    GtkWidget *lbl = gtk_list_item_get_child(li);
    
    g_object_set_data_full(G_OBJECT(lbl), "row-item", g_object_ref(ri), g_object_unref);

    const char *text = cbd->getter(ri);
    gtk_label_set_text(GTK_LABEL(lbl), text ? text : "");
    g_object_unref(ri);
}

static void text_col_unbind(GtkSignalListItemFactory *f, GtkListItem *li, gpointer d) {
    (void)f; (void)d;
    GtkWidget *lbl = gtk_list_item_get_child(li);
    g_object_set_data(G_OBJECT(lbl), "row-item", NULL);
}

static const char *get_value(IecRowItem *ri) {
    return (ri->model_node && ri->model_node->value) ? ri->model_node->value : "";
}
static const char *get_type_str(IecRowItem *ri) {
    /* Type column: for DOs show "DO", for DAs show IEC 61850 BasicType */
    if (ri->model_node) {
        NodeType t = ri->model_node->type;
        if (t == NODE_DO) return "DO";
        if (t == NODE_DA) {
            /* Prefer IEC 61850 BasicType (§02/§03), fallback to MmsType */
            if (ri->model_node->basic_type && ri->model_node->basic_type[0])
                return ri->model_node->basic_type;
            return ri->model_node->mms_type ? ri->model_node->mms_type : "";
        }
    }
    return "";
}
static const char *get_mms_type(IecRowItem *ri) {
    return (ri->model_node && ri->model_node->mms_type) ? ri->model_node->mms_type : "";
}
static const char *get_timestamp(IecRowItem *ri) {
    return (ri->model_node && ri->model_node->timestamp) ? ri->model_node->timestamp : "";
}
static const char *get_description(IecRowItem *ri) {
    return (ri->model_node && ri->model_node->description) ? ri->model_node->description : "";
}

/* Static bind data (lives for process lifetime) */
static ColBindData cbd_value  = { get_value,       "col-value" };
static ColBindData cbd_type   = { get_type_str,    "col-type"  };
static ColBindData cbd_mms    = { get_mms_type,    "col-mms"   };
static ColBindData cbd_time   = { get_timestamp,   "col-time"  };
static ColBindData cbd_desc   = { get_description, "col-desc"  };

static GtkColumnViewColumn *
make_text_column(const char *title, ColBindData *cbd, int fixed_w, gboolean expand)
{
    GtkListItemFactory *fac = gtk_signal_list_item_factory_new();
    g_signal_connect(fac, "setup", G_CALLBACK(text_col_setup), cbd);
    g_signal_connect(fac, "bind",  G_CALLBACK(text_col_bind),  cbd);
    g_signal_connect(fac, "unbind", G_CALLBACK(text_col_unbind), NULL);
    GtkColumnViewColumn *col = gtk_column_view_column_new(title, fac);
    if (fixed_w > 0) gtk_column_view_column_set_fixed_width(col, fixed_w);
    gtk_column_view_column_set_expand(col, expand);
    return col;
}

/* ================================================================== */
/*  CSS provider                                                      */
/* ================================================================== */

static void load_css(void) {
    GtkCssProvider *provider = gtk_css_provider_new();
    const char *paths[] = { "res/style.css", "../res/style.css", NULL };
    const char *chosen = NULL;
    for (int i = 0; paths[i]; i++) {
        if (g_file_test(paths[i], G_FILE_TEST_EXISTS)) { chosen = paths[i]; break; }
    }
    if (chosen) {
        gtk_css_provider_load_from_path(provider, chosen);
    } else {
        g_printerr("Warning: style.css not found\n");
        g_object_unref(provider); return;
    }
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(), GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
}

/* ================================================================== */
/*  SLD callbacks                                                     */
/* ================================================================== */

static void sld_draw_cb(GtkDrawingArea *area, cairo_t *cr,
                        int width, int height, gpointer user_data)
{
    (void)area;
    AppState *app = (AppState *)user_data;
    sld_draw(cr, width, height,
             app->sld_equipment, app->sld_equipment_count,
             sld_bays, SLD_NUM_BAYS);
}

static void sld_click_cb(GtkGestureClick *gesture, int n_press,
                         double x, double y, gpointer user_data)
{
    (void)n_press;
    AppState *app = (AppState *)user_data;
    GtkWidget *widget = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(gesture));
    int w = gtk_widget_get_width(widget);
    int h = gtk_widget_get_height(widget);
    int idx = sld_hit_test(app->sld_equipment, app->sld_equipment_count, x, y, w, h);
    if (idx < 0) return;

    SldEquipment *e = &app->sld_equipment[idx];
    printf("[SLD] Clicked: %s (%s) — state=%d\n", e->label, e->doRef, e->state);

    if (!app->bays_con[e->bay_index].connected) {
        printf("[SLD] Disconnected — showing control dialog in preview mode\n");
    }

    /* Build a minimal DA node for the control dialog */
    IedModelNode dummy;
    memset(&dummy, 0, sizeof(dummy));
    dummy.ref = e->doRef;
    dummy.fc = "CO";
    dummy.name = e->label;
    dummy.basic_type = "BOOLEAN";
    dummy.value = (e->state == DBPOS_CLOSED) ? "true" : "false";
    show_control_dialog(app, e->bay_index, &dummy);
}

/* ================================================================== */
/*  Build the window                                                  */
/* ================================================================== */

void app_gui_init(AppState *app, GtkApplication *gtk_app) {
    app->gtk_app = gtk_app;
    load_css();

    /* ---- Window ---- */
    app->window = gtk_application_window_new(gtk_app);
    gtk_window_set_title(GTK_WINDOW(app->window), "IEC 61850 Client");
    gtk_window_set_default_size(GTK_WINDOW(app->window), 1280, 760);

    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_window_set_child(GTK_WINDOW(app->window), vbox);

    /* ================================================================ */
    /*  TOOLBAR                                                         */
    /* ================================================================ */
    GtkWidget *toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_add_css_class(toolbar, "toolbar");
    gtk_widget_set_margin_start(toolbar, 10);
    gtk_widget_set_margin_end(toolbar, 10);
    gtk_widget_set_margin_top(toolbar, 6);
    gtk_widget_set_margin_bottom(toolbar, 6);

    GtkWidget *lbl_host = gtk_label_new("Host:");
    gtk_box_append(GTK_BOX(toolbar), lbl_host);

    app->host_entry = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(app->host_entry), "127.0.0.1");
    gtk_widget_set_size_request(app->host_entry, 160, -1);
    gtk_box_append(GTK_BOX(toolbar), app->host_entry);

    GtkWidget *lbl_port = gtk_label_new("  Port:");
    gtk_box_append(GTK_BOX(toolbar), lbl_port);

    app->port_entry = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(app->port_entry), "102");
    gtk_widget_set_size_request(app->port_entry, 60, -1);
    gtk_box_append(GTK_BOX(toolbar), app->port_entry);

    app->connect_btn = gtk_button_new_with_label("  Connect");
    gtk_widget_set_margin_start(app->connect_btn, 8);
    g_signal_connect(app->connect_btn, "clicked", G_CALLBACK(on_connect_clicked), app);
    gtk_box_append(GTK_BOX(toolbar), app->connect_btn);

    /* Spacer */
    GtkWidget *spacer = gtk_label_new("");
    gtk_widget_set_hexpand(spacer, TRUE);
    gtk_box_append(GTK_BOX(toolbar), spacer);

    /* Read All button */
    GtkWidget *btn_read = gtk_button_new_with_label("Read All");
    gtk_widget_add_css_class(btn_read, "action-btn");
    g_signal_connect(btn_read, "clicked", G_CALLBACK(on_read_all_clicked), app);
    gtk_box_append(GTK_BOX(toolbar), btn_read);

    /* Auto-Poll toggle button */
    GtkWidget *btn_poll = gtk_toggle_button_new_with_label("Auto-Poll");
    gtk_widget_add_css_class(btn_poll, "action-btn");
    g_signal_connect(btn_poll, "toggled", G_CALLBACK(on_auto_poll_toggled), app);
    gtk_box_append(GTK_BOX(toolbar), btn_poll);
    app->auto_poll_btn = btn_poll;

    /* Write button (starts disabled) */
    app->write_btn = gtk_button_new_with_label("Write");
    gtk_widget_add_css_class(app->write_btn, "action-btn");
    gtk_widget_add_css_class(app->write_btn, "destructive-action");
    gtk_widget_set_sensitive(app->write_btn, FALSE);
    gtk_widget_set_tooltip_text(app->write_btn, "Select a Data Attribute");
    g_signal_connect(app->write_btn, "clicked", G_CALLBACK(on_write_clicked), app);
    gtk_box_append(GTK_BOX(toolbar), app->write_btn);

    /* Report button (placeholder) */
    GtkWidget *btn_report = gtk_button_new_with_label("Report");
    gtk_widget_add_css_class(btn_report, "action-btn");
    gtk_box_append(GTK_BOX(toolbar), btn_report);

    gtk_box_append(GTK_BOX(vbox), toolbar);
    gtk_box_append(GTK_BOX(vbox), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));

    /* ================================================================ */
    /*  MAIN CONTENT — GtkPaned                                         */
    /* ================================================================ */
    GtkWidget *paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_paned_set_position(GTK_PANED(paned), 240);
    gtk_widget_set_vexpand(paned, TRUE);
    gtk_box_append(GTK_BOX(vbox), paned);

    /* ---- LEFT PANE: IED Explorer Tree ---- */
    GtkWidget *left_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(left_box, "explorer-pane");

    GtkWidget *left_title = gtk_label_new("  IED Explorer");
    gtk_label_set_xalign(GTK_LABEL(left_title), 0);
    gtk_widget_add_css_class(left_title, "pane-title");
    gtk_box_append(GTK_BOX(left_box), left_title);

    app->tree_store = g_list_store_new(IEC_TYPE_TREE_ITEM);
    GtkTreeListModel *tree_model = gtk_tree_list_model_new(
        G_LIST_MODEL(app->tree_store), FALSE, TRUE, tree_children_func, NULL, NULL);
    GtkSingleSelection *tree_sel = gtk_single_selection_new(G_LIST_MODEL(tree_model));
    g_signal_connect(tree_sel, "selection-changed", G_CALLBACK(on_tree_selection_changed), app);

    GtkListItemFactory *tree_fac = gtk_signal_list_item_factory_new();
    g_signal_connect(tree_fac, "setup", G_CALLBACK(tree_setup), NULL);
    g_signal_connect(tree_fac, "bind",  G_CALLBACK(tree_bind),  NULL);

    app->tree_view = gtk_list_view_new(GTK_SELECTION_MODEL(tree_sel), tree_fac);
    gtk_widget_add_css_class(app->tree_view, "explorer-tree");

    GtkWidget *tree_sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(tree_sw), app->tree_view);
    gtk_widget_set_vexpand(tree_sw, TRUE);
    gtk_box_append(GTK_BOX(left_box), tree_sw);

    gtk_paned_set_start_child(GTK_PANED(paned), left_box);

    /* ---- RIGHT PANE: Notebook with Data View + SLD View ---- */
    GtkWidget *notebook = gtk_notebook_new();
    gtk_widget_add_css_class(notebook, "data-pane");

    /* === Tab 1: Data View === */
    GtkWidget *right_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    /* Breadcrumb path */
    app->path_label = gtk_label_new("  Select a Logical Node…");
    gtk_label_set_xalign(GTK_LABEL(app->path_label), 0);
    gtk_widget_add_css_class(app->path_label, "breadcrumb");
    gtk_box_append(GTK_BOX(right_box), app->path_label);

    /* Data table with GtkTreeListModel for expandable rows */
    app->data_store = g_list_store_new(IEC_TYPE_ROW_ITEM);
    GtkTreeListModel *data_tree_model = gtk_tree_list_model_new(
        G_LIST_MODEL(app->data_store), FALSE, FALSE, data_children_func, NULL, NULL);
    GtkSingleSelection *data_sel = gtk_single_selection_new(G_LIST_MODEL(data_tree_model));
    gtk_single_selection_set_autoselect(data_sel, FALSE);
    gtk_single_selection_set_can_unselect(data_sel, TRUE);
    g_signal_connect(data_sel, "selection-changed", G_CALLBACK(on_data_selection_changed), app);

    app->col_view = gtk_column_view_new(GTK_SELECTION_MODEL(data_sel));
    gtk_widget_set_vexpand(app->col_view, TRUE);
    gtk_widget_add_css_class(app->col_view, "data-table");

    /* Name column (with badge + expander) */
    GtkListItemFactory *fac_name = gtk_signal_list_item_factory_new();
    g_signal_connect(fac_name, "setup", G_CALLBACK(name_setup), NULL);
    g_signal_connect(fac_name, "bind",  G_CALLBACK(name_bind),  NULL);
    GtkColumnViewColumn *col_name = gtk_column_view_column_new("Name", fac_name);
    gtk_column_view_column_set_expand(col_name, TRUE);
    gtk_column_view_append_column(GTK_COLUMN_VIEW(app->col_view), col_name);

    /* Value */
    gtk_column_view_append_column(GTK_COLUMN_VIEW(app->col_view),
        make_text_column("Value", &cbd_value, 140, FALSE));
    /* Type */
    gtk_column_view_append_column(GTK_COLUMN_VIEW(app->col_view),
        make_text_column("Type", &cbd_type, 200, FALSE));
    /* MmsType */
    gtk_column_view_append_column(GTK_COLUMN_VIEW(app->col_view),
        make_text_column("MmsType", &cbd_mms, 120, FALSE));
    /* UpdateDateTime */
    gtk_column_view_append_column(GTK_COLUMN_VIEW(app->col_view),
        make_text_column("UpdateDateTime", &cbd_time, 180, FALSE));
    /* Description */
    gtk_column_view_append_column(GTK_COLUMN_VIEW(app->col_view),
        make_text_column("Description", &cbd_desc, 0, TRUE));

    GtkWidget *data_sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(data_sw), app->col_view);
    gtk_widget_set_vexpand(data_sw, TRUE);
    gtk_box_append(GTK_BOX(right_box), data_sw);

    gtk_notebook_append_page(GTK_NOTEBOOK(notebook), right_box,
                             gtk_label_new("Data View"));

    /* === Tab 2: SLD View === */
    sld_init_equipment(app->sld_equipment, &app->sld_equipment_count);

    app->sld_area = gtk_drawing_area_new();
    gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(app->sld_area), 1000);
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(app->sld_area), 450);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(app->sld_area),
                                   sld_draw_cb, app, NULL);

    /* Click gesture for SLD interaction */
    GtkGesture *click = gtk_gesture_click_new();
    g_signal_connect(click, "pressed", G_CALLBACK(sld_click_cb), app);
    gtk_widget_add_controller(app->sld_area, GTK_EVENT_CONTROLLER(click));

    GtkWidget *sld_sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sld_sw), app->sld_area);

    gtk_notebook_append_page(GTK_NOTEBOOK(notebook), sld_sw,
                             gtk_label_new("SLD View"));

    gtk_paned_set_end_child(GTK_PANED(paned), notebook);

    /* ================================================================ */
    /*  STATUS BAR                                                      */
    /* ================================================================ */
    app->status_label = gtk_label_new("  Disconnected");
    gtk_label_set_xalign(GTK_LABEL(app->status_label), 0);
    gtk_widget_add_css_class(app->status_label, "status-bar");
    gtk_widget_add_css_class(app->status_label, "status-disconnected");
    gtk_box_append(GTK_BOX(vbox), app->status_label);

    gtk_window_present(GTK_WINDOW(app->window));
}
