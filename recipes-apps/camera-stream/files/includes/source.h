#ifndef __SOURCE_H__
#define __SOURCE_H__

#include <gst/gst.h>


/**
 * create_stream_bin - Build and return a GstBin that:
 *   - receives MJPEG/RTP from an RTSP source,
 *   - decodes and converts the frames,
 *   - re-encodes to H.264,
 *   - and sends the result over UDP.
 *
 * Returns the bin on success, NULL on failure.
 */

GstElement *create_stream_bin(void);



#endif /*__SOURCE_H__*/
