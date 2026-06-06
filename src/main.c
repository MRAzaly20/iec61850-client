/* ============================================================
 *  main.c — Entry point for the IEC 61850 Client
 * ============================================================ */
#include "iec61850_app.h"

static AppState app = {0};

static void
on_activate(GtkApplication *gtk_app, gpointer user_data)
{
    (void)user_data;

    for (int i = 0; i < SLD_NUM_BAYS; i++) {
        app.bays_con[i].host = g_strdup("127.0.0.1");
        app.bays_con[i].port = 10201 + i;
        app.bays_con[i].active_rcbs = g_ptr_array_new();
    }

    /* Initialize unified tree root */
    app.ui_model_root = NULL;

    app_gui_init(&app, gtk_app);
}

static void
on_shutdown(GtkApplication *gtk_app, gpointer user_data)
{
    (void)gtk_app; (void)user_data;

    app_disconnect(&app);

    for (int i = 0; i < SLD_NUM_BAYS; i++) {
        g_free(app.bays_con[i].host);
        if (app.bays_con[i].active_rcbs)
            g_ptr_array_unref(app.bays_con[i].active_rcbs);
    }
}

int
main(int argc, char **argv)
{
    GtkApplication *gtk_app = gtk_application_new(
        "com.goose.iec61850client", G_APPLICATION_DEFAULT_FLAGS);

    g_signal_connect(gtk_app, "activate", G_CALLBACK(on_activate), NULL);
    g_signal_connect(gtk_app, "shutdown", G_CALLBACK(on_shutdown), NULL);

    int status = g_application_run(G_APPLICATION(gtk_app), argc, argv);
    g_object_unref(gtk_app);
    return status;
}
