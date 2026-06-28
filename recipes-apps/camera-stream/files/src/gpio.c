/*
 * gpio.c
 *
 *  Created on: Mars 31, 2026
 *      Author: Hana Tilouche
 *      Description: GPIO setup, event handling, and cleanup.
 */

#include <glib-unix.h>
#include "gpio.h"

/* Internal helpers */

static struct gpiod_line_request *
request_output_low(struct gpiod_chip *chip, unsigned int pin)
{
    struct gpiod_line_settings *settings = gpiod_line_settings_new();
    struct gpiod_line_config *cfg = gpiod_line_config_new();
    struct gpiod_request_config *req_cfg = gpiod_request_config_new();

    gpiod_line_settings_set_direction(settings, GPIOD_LINE_DIRECTION_OUTPUT);
    gpiod_line_settings_set_output_value(settings, GPIOD_LINE_VALUE_INACTIVE);
    gpiod_line_config_add_line_settings(cfg, &pin, 1, settings);
    gpiod_request_config_set_consumer(req_cfg, CONSUMER);

    struct gpiod_line_request *req =
        gpiod_chip_request_lines(chip, req_cfg, cfg);

    gpiod_line_settings_free(settings);
    gpiod_line_config_free(cfg);
    gpiod_request_config_free(req_cfg);
    return req;   /* NULL on failure */
}

static struct gpiod_line_request *
request_input_falling(struct gpiod_chip *chip, unsigned int pin)
{
    struct gpiod_line_settings   *settings = gpiod_line_settings_new();
    struct gpiod_line_config     *cfg      = gpiod_line_config_new();
    struct gpiod_request_config  *req_cfg  = gpiod_request_config_new();

    gpiod_line_settings_set_direction(settings, GPIOD_LINE_DIRECTION_INPUT);
    gpiod_line_settings_set_bias(settings, GPIOD_LINE_BIAS_PULL_UP);
    gpiod_line_settings_set_edge_detection(settings, GPIOD_LINE_EDGE_FALLING);
    gpiod_line_settings_set_debounce_period_us(settings, DEBOUNCE_MS * 1000);
    gpiod_line_config_add_line_settings(cfg, &pin, 1, settings);
    gpiod_request_config_set_consumer(req_cfg, CONSUMER);

    struct gpiod_line_request *req =
        gpiod_chip_request_lines(chip, req_cfg, cfg);

    gpiod_line_settings_free(settings);
    gpiod_line_config_free(cfg);
    gpiod_request_config_free(req_cfg);
    return req;
}


void toggle_camera(AppData *app)
{
    if (!app->is_running) {
        g_print("Starting pipeline...\n");
        gst_element_set_state(app->pipeline, GST_STATE_PLAYING);
        app->is_running = TRUE;
    } else {
        g_print("Stopping pipeline...\n");
        gst_element_set_state(app->pipeline, GST_STATE_NULL);
        app->is_running = FALSE;
    }

}

/* GLib fd callback - called from the main loop on every falling edge  */

static gboolean gpio_event_cb(gint fd, GIOCondition condition, gpointer userdata)
{
    AppData *app = (AppData *) userdata;

    struct gpiod_edge_event_buffer *buf = gpiod_edge_event_buffer_new(1);
    if (!buf) {
        g_printerr("gpio: failed to allocate event buffer\n");
        return G_SOURCE_CONTINUE;
    }

    if (gpiod_line_request_read_edge_events(app->request_col1, buf, 1) < 0) {
        g_printerr("gpio: failed to read edge event\n");
        gpiod_edge_event_buffer_free(buf);
        return G_SOURCE_CONTINUE;
    }

    struct gpiod_edge_event *ev = gpiod_edge_event_buffer_get_event(buf, 0);

    /* Hardware debounce is already set; this guards against duplicates */
    if (gpiod_edge_event_get_event_type(ev) != GPIOD_EDGE_EVENT_FALLING_EDGE) {
        gpiod_edge_event_buffer_free(buf);
        return G_SOURCE_CONTINUE;
    }

    gint64 now = g_get_monotonic_time();
    if ((now - app->last_press_time) < (DEBOUNCE_MS * 1000)) {
        gpiod_edge_event_buffer_free(buf);
        return G_SOURCE_CONTINUE;
    }
    app->last_press_time = now;

    g_print("* pressed\n");

    /* Start gstreamer pipeline*/

    toggle_camera(app);

    gpiod_edge_event_buffer_free(buf);
    return G_SOURCE_CONTINUE;
}

/* Public API                                                           */

gboolean gpio_setup(AppData *app)
{
    struct gpiod_chip *chip = gpiod_chip_open(GPIO_CHIP);
    if (!chip) {
        g_printerr("gpio: failed to open %s\n", GPIO_CHIP);
        return FALSE;
    }

    app->request_row4 = request_output_low(chip, ROW4_PIN);
    if (!app->request_row4) {
        g_printerr("gpio: failed to request ROW4 as output\n");
        gpiod_chip_close(chip);
        return FALSE;
    }

    app->request_col1 = request_input_falling(chip, COL1_PIN);
    if (!app->request_col1) {
        g_printerr("gpio: failed to request COL1 for edge events\n");
        gpiod_line_request_release(app->request_row4);
        gpiod_chip_close(chip);
        return FALSE;
    }

    int fd = gpiod_line_request_get_fd(app->request_col1);
    if (fd < 0) {
        g_printerr("gpio: failed to get fd\n");
        gpio_cleanup(app, chip);
        return FALSE;
    }

    g_unix_fd_add(fd, G_IO_IN, gpio_event_cb, app);

  
    return TRUE;
}

void gpio_cleanup(AppData *app, struct gpiod_chip *chip)
{
    if (app->request_row4) {
        gpiod_line_request_release(app->request_row4);
        app->request_row4 = NULL;
    }
    if (app->request_col1) {
        gpiod_line_request_release(app->request_col1);
        app->request_col1 = NULL;
    }
    if (chip)
        gpiod_chip_close(chip);
}