/*
 * stream_daemon.c
 *
 *  Created on: April 2, 2026
 *      Author: Hana Tilouche
 *      Description: Entry point - wires GStreamer pipeline, GPIO, 
 *                   the GLib main loop together, and 
 *                   enabled Inter process communication.
 */

#include <gst/gst.h>
#include <glib.h>
#include <gpiod.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <glib-unix.h>
#include <stdio.h>
#include <sys/stat.h>
#include "source.h"
#include "gpio.h"


#define SOCKET_PATH "/tmp/stream.sock"

/**
 * socket_event_cb - Callback for remote triggers (e.g., Python script).
 * 
 * Runs when data arrives on the Unix socket. Accepts the connection,
 * clears the buffer, and toggles the camera pipeline.
 */
static gboolean socket_event_cb(gint fd, GIOCondition condition, gpointer userdata)
{
    AppData *app= (AppData*) userdata;
    char buf[10];
    

    /* Wait for python logic to connect */
    int client_fd = accept(fd, NULL, NULL);
    if(client_fd < 0)
    {
        g_error("accept"); 
        exit(1);
    }
    if(client_fd >= 0)
    {
        if(read(client_fd, buf, sizeof(buf))< 0) 
        {
            perror("Socket read failed");
        }
        close(client_fd);
        printf("[SOCKET] Remote trigger received! Starting camera...\n");

        /* Start gstreamer pipeline*/
        toggle_camera(app);
    }
    return G_SOURCE_CONTINUE;
    
}


/* GStreamer bus callback     */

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
    GMainLoop *loop = NULL;
    GstElement *pipeline = NULL, *bin = NULL;
    GstBus *bus = NULL;
    int server_fd;
    struct sockaddr_un addr;


    gst_init(&argc, &argv);
    printf("[DAEMON] Hardware Initialized.\n");

    /*Setup unix domain socket */
    server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if(server_fd <0)
    {
        perror("socket"); 
        exit(1);
    }
    memset(&addr, 0, sizeof(struct sockaddr_un));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCKET_PATH, sizeof(addr.sun_path) -1);

    unlink(SOCKET_PATH);
    if(bind(server_fd, (struct sockaddr *) &addr, sizeof(struct sockaddr_un)) < 0)
    {
        perror("bind"); 
        exit(1);
    }
    chmod("/tmp/stream.sock", 0666);
    if(listen(server_fd, 5) < 0)
    {
        perror("listen"); 
        exit(1);
    }

    printf("[DAEMON] waiting for Python client to connect at %s .. \n", SOCKET_PATH);

    /* Build pipeline */
    pipeline = gst_pipeline_new("main-pipeline");
    bin      = create_stream_bin();
    if (!bin) {
        g_printerr("Failed to create stream bin\n");
        return -1;
    }
    gst_bin_add(GST_BIN(pipeline), bin);

 
    

    /* Main loop + app state */
    loop = g_main_loop_new(NULL, FALSE);

    AppData app = {
        .pipeline        = pipeline,
        .is_running      = FALSE,
        .last_press_time = 0,
        .loop            = loop,
        .request_row4    = NULL,
        .request_col1    = NULL,
    };
    g_unix_fd_add(server_fd, G_IO_IN, socket_event_cb, &app);


    /* Watch GStreamer bus */
    bus = gst_element_get_bus(pipeline);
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