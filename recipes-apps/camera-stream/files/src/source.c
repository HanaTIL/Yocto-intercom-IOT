
/*
 * source.c
 *
 *  Created on: Mars 26, 2026
 *      Author: Hana Tilouche
 *      Description: GStreamer bin - RTSP MJPEG -> H.264 ->UDP.

 */
 
#include <string.h>
#include <stdio.h>
#include <gst/gst.h>
#include <source.h>
#include <gst/rtsp/gstrtsp.h>
#include <gst/rtsp-server/rtsp-server.h>
#include <glib.h>

/* pad-added callback: links rtspsrc's dynamic video pad to jpegdepay  */

static void new_pad(GstElement * element, GstPad * element_src_pad, gpointer data)
{

  g_print ("In new_pad\n");
  GstCaps *caps = gst_pad_get_current_caps (element_src_pad);
  const GstStructure *str = gst_caps_get_structure (caps, 0);
  const gchar *name = gst_structure_get_name (str);

  GstElement *depay_elem= (GstElement *) data;

  const gchar *media = gst_structure_get_string (str, "media");
  gboolean is_video = (!g_strcmp0 (media, "video"));

  /* Need to check if the pad created by the source is for video */
  if (g_strrstr (name, "x-rtp") && is_video) {

    GstPad *sinkpad = gst_element_get_static_pad (depay_elem, "sink");
    if (gst_pad_link (element_src_pad, sinkpad) != GST_PAD_LINK_OK) {
      g_printerr ("Failed to link depay loader to rtsp src");
    }
    gst_object_unref (sinkpad);
  }
  gst_caps_unref (caps);
}
GstElement *create_stream_bin(void)
{
    GstElement *bin = NULL, *source = NULL, *jpegdepay = NULL, *jpegparser = NULL, 
      *decoder = NULL, *videoconverter = NULL, *capfilter= NULL, *encoder = NULL, 
      *h264depay = NULL, *sink= NULL;
    GstCaps *caps1 = NULL, *caps2 = NULL;


      /* Create elements  */


    bin = gst_bin_new ("bin_name");   
    source = gst_element_factory_make ("rtspsrc", "rtsp-source");
    jpegdepay = gst_element_factory_make("rtpjpegdepay", "jpeg-depay");
    jpegparser = gst_element_factory_make ("jpegparse", "jpeg-parser");
    decoder = gst_element_factory_make ("v4l2jpegdec", "decoder");
    capfilter = gst_element_factory_make ("capsfilter", "cap-filter");
    videoconverter = gst_element_factory_make ("v4l2convert", "video-converter");
    encoder = gst_element_factory_make("x264enc", "h264-encoder");
    h264depay = gst_element_factory_make("rtph264pay", "264-depay");
    sink = gst_element_factory_make("udpsink", "udp-sink");

    if (!bin || !source || !jpegdepay || !jpegparser || !decoder || !capfilter || !videoconverter || !encoder || !h264depay ||!sink)
    {
        g_printerr ("One element could not be. Exiting.\n");
        return NULL;
    }

    /*  Configure elements  */

    g_object_set (G_OBJECT (source), "location", "rtsp://192.168.1.85:554/mjpeg/1", NULL);
    g_object_set (G_OBJECT (source), "latency", 0, NULL);

    g_object_set(G_OBJECT (decoder),  "output-io-mode", 2, "capture-io-mode", 2, NULL);

    caps1 = gst_caps_from_string ("video/x-raw, width=640, height=480,format=I420");
    g_object_set (G_OBJECT (capfilter), "caps", caps1, NULL);
    gst_caps_unref (caps1);

    g_object_set(G_OBJECT (videoconverter), "output-io-mode", 2, "capture-io-mode", 2, NULL);

    g_object_set(G_OBJECT(encoder),
    "tune", 0x00000004,    // zerolatency
    "speed-preset", 1,     // ultrafast
    "bitrate", 1000,       // 1Mbps is plenty for 480p
    "threads", 2,          // Use 2 cores (leaving 2 for your app/system)
    "key-int-max", 30,     // I-frame every 2 seconds at 15fps
    NULL);

    g_object_set (G_OBJECT (h264depay), "config-interval", 1, NULL); // Crucial for UDP
    g_object_set (G_OBJECT (sink), "host", "192.168.1.74", "port", 5000, NULL);
    g_object_set (G_OBJECT (sink), "sync", FALSE, "async", FALSE, NULL);
    
    /* Assemble bin  */
    gst_bin_add_many (GST_BIN(bin), source, jpegdepay,  jpegparser,  decoder,  videoconverter, capfilter, encoder, h264depay, sink, NULL);
    /* rtspsrc has dynamic pads - link the rest of the chain statically */
    if(!gst_element_link_many (jpegdepay, jpegparser, decoder, videoconverter, capfilter, encoder, h264depay, sink, NULL))
    {
        g_printerr ("Elements could not be linked. Exiting.\n");
        return NULL;
    }

    g_signal_connect(source, "pad-added", G_CALLBACK(new_pad), jpegdepay);

    return bin; 

    }

