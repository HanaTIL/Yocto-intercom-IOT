SUMMARY = "Camera Stream Daemon"
DESCRIPTION = "Camera streaming application with systemd service for RFID Intercom project."
LICENSE = "MIT"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/MIT;md5=0835ade698e0bcf8506ecda2f7b4f302"

SRC_URI = " \
    file://main.c \
    file://stream_daemon.c \
    file://Makefile \
    file://includes/gpio.h \
    file://includes/source.h \
    file://src/gpio.c \
    file://src/source.c \
    file://stream.service \
"
SRC_URI += "file://stream.service"


S = "${WORKDIR}"

inherit systemd pkgconfig

# =========================================================================
# DEPENDENCIES (Moved here because camera-stream needs them to compile/run)
# =========================================================================
DEPENDS += "gstreamer1.0 gstreamer1.0-plugins-base gstreamer1.0-rtsp-server glib-2.0 libgpiod"
# Add this right below your DEPENDS block:
TARGET_CFLAGS += " -I${STAGING_INCDIR}/gstreamer-1.0 -I${STAGING_INCDIR}/glib-2.0 -I${STAGING_LIBDIR}/glib-2.0/include"
TARGET_LDFLAGS += " -lgstreamer-1.0 -lgstbase-1.0 -lglib-2.0 -lgobject-2.0 -lgpiod"


RDEPENDS:${PN} += " \
    gstreamer1.0-plugins-good-video4linux2 \
    gstreamer1.0-plugins-good-jpeg \
    gstreamer1.0-plugins-good-rtp \
    gstreamer1.0-plugins-bad \
"

SYSTEMD_SERVICE:${PN} = "stream.service"
SYSTEMD_AUTO_ENABLE:${PN} = "enable"

# Pass cross-compiler flags + GStreamer / GLib build flags via pkg-config
EXTRA_OEMAKE = "CC='${CC}' CFLAGS='${CFLAGS} -I${S}/includes' LDFLAGS='${LDFLAGS}'"

do_compile() {
    oe_runmake
}

do_install() {
    # 1. Install your application binaries
    install -d ${D}${bindir}
    install -m 0755 ${S}/stream_admin ${D}${bindir}/stream_admin
    install -m 0755 ${S}/stream_daemon ${D}${bindir}/stream_daemon

    # 2. FIX: Create the systemd directory and copy the service file from ${WORKDIR}
    install -d ${D}${systemd_system_unitdir}
    install -m 0644 ${WORKDIR}/stream.service ${D}${systemd_system_unitdir}/stream.service
}



FILES:${PN} += " \
    ${bindir}/camera-stream \
    ${systemd_system_unitdir}/stream.service \
"
