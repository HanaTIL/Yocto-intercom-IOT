/*
 * main.c
 *
 *  Created on: Mars 26, 2026
 *      Author: Hana Tilouche
 *      Description: Entry point - wires GStreamer pipeline, GPIO, and
 *                   the GLib main loop together.
 */

#include <gst/gst.h>
#include <glib.h>
#include <gpiod.h>
#include "source.h"
#include "gpio.h"

/* GStreamer bus callback   */

static gboolean bus_callback(GstBus *bus, GstMessage *msg, gpointer userdata)
{
    AppData *app = (AppData *) userdata;

    switch (GST_MESSAGE_TYPE(msg)) 
    {
        case GST_MESSAGE_ERROR: 
        {
            GError *err = NULL;
            gchar  *dbg = NULL;
            gst_message_parse_error(msg, &err, &dbg);
            g_printerr("ERROR from %s: %s\n",
                       GST_OBJECT_NAME(msg->src), err->message);
            g_printerr("Debug: %s\n", dbg ? dbg : "none");
            g_error_free(err);
            g_free(dbg);
            gst_element_set_state(app->pipeline, GST_STATE_NULL);
            app->is_running = FALSE;
            break;
        }

        case GST_MESSAGE_EOS:
            g_print("End of stream\n");
            gst_element_set_state(app->pipeline, GST_STATE_NULL);
            app->is_running = FALSE;
            break;

        case GST_MESSAGE_STATE_CHANGED:
            if (GST_MESSAGE_SRC(msg) == GST_OBJECT(app->pipeline)) 
            {
                GstState old, cur, pending;
                gst_message_parse_state_changed(msg, &old, &cur, &pending);
                g_print("Pipeline: %s → %s\n", gst_element_state_get_name(old), gst_element_state_get_name(cur));
            }
            break;

        default:
            break;
    }
    return TRUE;
}


/* main   */


int main(int argc, char *argv[])
{
    gst_init(&argc, &argv);

    /* Build pipeline */
    GstElement *pipeline = gst_pipeline_new("main-pipeline");
    GstElement *bin      = create_stream_bin();
    if (!bin) {
        g_printerr("Failed to create stream bin\n");
        return -1;
    }
    gst_bin_add(GST_BIN(pipeline), bin);

    /* Main loop + app state */
    GMainLoop *loop = g_main_loop_new(NULL, FALSE);

    AppData app = {
        .pipeline        = pipeline,
        .is_running      = FALSE,
        .last_press_time = 0,
        .loop            = loop,
        .request_row4    = NULL,
        .request_col1    = NULL,
    };

    /* Watch GStreamer bus */
    GstBus *bus = gst_element_get_bus(pipeline);
    gst_bus_add_watch(bus, bus_callback, &app);
    gst_object_unref(bus);


    /* Set up GPIO (registers fd with GLib internally) */
    if (!gpio_setup(&app)) {
        g_printerr("GPIO initialisation failed\n");
        gst_object_unref(pipeline);
        g_main_loop_unref(loop);
        return -1;
    }

    /* Run */
    g_print("Ready. Press * to start/stop the stream.\n");
    g_main_loop_run(loop);

    /* Cleanup */
    g_print("Shutting down...\n");
    gst_element_set_state(pipeline, GST_STATE_NULL);
    gst_object_unref(pipeline);
    gpio_cleanup(&app, NULL);   // chip was closed inside gpio_setup on error paths; pass NULL here - cleanup releases lines only 
    g_main_loop_unref(loop);

    return 0;
}