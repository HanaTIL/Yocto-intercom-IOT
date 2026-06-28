#ifndef GPIO_H
#define GPIO_H

#include <gst/gst.h>
#include <glib.h>
#include <gpiod.h>

#define GPIO_CHIP   "/dev/gpiochip0"
#define ROW4_PIN    17
#define COL1_PIN    27
#define DEBOUNCE_MS 200
#define CONSUMER    "keypad"

typedef struct {
    GstElement               *pipeline;
    gboolean                  is_running;
    gint64                    last_press_time;
    GMainLoop                *loop;
    struct gpiod_line_request *request_row4;
    struct gpiod_line_request *request_col1;
} AppData;

/**
 * gpio_setup - Open chip, configure ROW4 (output LOW) and COL1
 *              (input, pull-up, falling-edge), register the fd
 *              with the GLib main loop.
 *
 * @app:  Pointer to an already-populated AppData (pipeline + loop
 *        must be set before calling).
 *
 * Returns TRUE on success, FALSE on any failure.
 */
gboolean gpio_setup(AppData *app);

/**
 * gpio_cleanup - Release GPIO lines and close the chip.
 *
 * @app:   AppData whose request handles will be released.
 * @chip:  The chip returned by gpio_setup (pass back the same pointer).
 */
void gpio_cleanup(AppData *app, struct gpiod_chip *chip);

/**
 * toggle_camera - Switches the GStreamer pipeline state between 
 *                 PLAYING and NULL based on the current app state.
 *
 * @app:  Pointer to AppData containing the pipeline and the 
 *        is_running status flag.
 *
 * Description: If the pipeline is stopped, it starts it; if it is 
 *              already running, it stops it. This is the shared 
 *              logic for both Keypad and Socket triggers.
 */
void toggle_camera(AppData *app);


#endif /* GPIO_H */