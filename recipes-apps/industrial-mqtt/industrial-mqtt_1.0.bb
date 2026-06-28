SUMMARY = "Yocto Intercom System mTLS MQTT Pipeline"
LICENSE = "MIT"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/MIT;md5=0835ade698e0bcf8506ecda2f7b4f302"

SRC_URI = " \
    file://mqtt_publisher.py \
    file://industrial-mqtt.service \
    file://company-ca.crt \
    file://intercom-001.crt \
    file://intercom-001.key \
"

S = "${WORKDIR}"

inherit systemd

SYSTEMD_SERVICE:${PN} = "industrial-mqtt.service"
SYSTEMD_AUTO_ENABLE:${PN} = "enable"

# Pull in Paho MQTT and Python runtime modules for Scarthgap
RDEPENDS:${PN} += " \
    python3-core \
    python3-modules \
    python3-paho-mqtt \
"

do_install() {
    # 1. Install the script
    install -d ${D}${bindir}
    install -m 0755 ${S}/mqtt_publisher.py ${D}${bindir}/mqtt_publisher.py

    # 2. Place keys where the script expects them
    install -d ${D}${sysconfdir}/mqtt/certs
    install -m 0644 ${S}/company-ca.crt ${D}${sysconfdir}/mqtt/certs/company-ca.crt
    install -m 0644 ${S}/intercom-001.crt ${D}${sysconfdir}/mqtt/certs/intercom-001.crt
    install -m 0600 ${S}/intercom-001.key ${D}${sysconfdir}/mqtt/certs/intercom-001.key

    # 3. Install Systemd Service
    install -d ${D}${systemd_system_unitdir}
    install -m 0644 ${S}/industrial-mqtt.service ${D}${systemd_system_unitdir}/industrial-mqtt.service
}

FILES:${PN} += " \
    ${bindir}/mqtt_publisher.py \
    ${sysconfdir}/mqtt/certs/* \
    ${systemd_system_unitdir}/industrial-mqtt.service \
"
