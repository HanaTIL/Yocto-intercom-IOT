# Smart Intercom — Secure IoT Cloud Pipeline

This repository extends the video intercom system from
[Yocto-Intercom-Stream](https://github.com/HanaTIL/Yocto-Intercom-Stream) and
[Yocto-RFID-Project](https://github.com/HanaTIL/Yocto-RFID-Project) by embedding
all components into a unified custom Yocto build and adding a full secure IoT
pipeline: mutual TLS authentication, a local MQTT gateway, HiveMQ Cloud
brokering, and ThingsBoard real-time visualization.

The camera streaming daemon and RFID hardware logic were developed in the
repositories above. Here they are packaged as first-class Yocto recipes
alongside the new MQTT security layer — no manual post-flash steps, no SSH file
copying.

---

## Table of Contents

- [What This Repository Adds](#what-this-repository-adds)
- [Hardware](#hardware)
- [System Architecture](#system-architecture)
- [Layer Structure](#layer-structure)
- [Security Model](#security-model)
- [Certificate Generation](#certificate-generation)
- [Yocto Build](#yocto-build)
- [Laptop Gateway Setup](#laptop-gateway-setup)
- [Cloud Integration](#cloud-integration)
- [Running and Verifying](#running-and-verifying)
- [What Is Not Committed](#what-is-not-committed)
- [Related Repositories](#related-repositories)

---

## What This Repository Adds

| Feature | Detail |
|---|---|
| Unified Yocto image | `meta-rfid` layer packages RFID logic, camera daemon, and MQTT agent together |
| `gateKeeper.py` override | Updated script adds Unix socket handoff to `mqtt_publisher.py`; baked into the image via the `rfid-project` recipe |
| mTLS authentication | Custom CA, device certificate, and device key installed at `0600` via Yocto recipe; broker rejects any uncertified client |
| Local MQTT gateway | Mosquitto on the laptop terminates mTLS from the Pi and bridges to HiveMQ Cloud |
| HiveMQ Cloud | Receives all access event telemetry over TLS |
| ThingsBoard | Subscribes to HiveMQ via MQTT integration; JavaScript decoder maps JSON fields to device telemetry |
| Systemd services | `gatekeeper.service` and `industrial-mqtt.service` auto-start on boot with `PrivateTmp=no` so they share `/tmp` |

---

## Hardware

| Component | Role |
|---|---|
| Raspberry Pi Zero 2W (BCM2710A1) | Main controller, runs Yocto image |
| MFRC522 RC522 | RFID reader via SPI bus |
| ESP32Cam Camera | GStreamer RTSP video stream (see [Yocto-Intercom-Stream](https://github.com/HanaTIL/Yocto-Intercom-Stream)) |
| Ubuntu laptop | Local mTLS Mosquitto gateway, static IP on LAN |

---

## System Architecture

```
┌──────────────────────────────────────────────────────────────────┐
│  RASPBERRY PI ZERO 2W  (Yocto Linux, meta-rfid layer)           │
│                                                                  │
│  [RC522 RFID Reader]                                             │
│        │ SPI                                                     │
│        ▼                                                         │
│  [rfid_hw C daemon] ──(/tmp/rfid.sock)──▶ [gateKeeper.py]      │
│                                                  │               │
│                                       SQLite validation          │
│                                       (security.db)              │
│                                       Event logging              │
│                                       (datalogger.db)            │
│                                                  │               │
│                           ┌──────────────────────┤              │
│                           │                      │               │
│                           ▼                      ▼               │
│               [stream_daemon]          [mqtt_publisher.py]       │
│               GStreamer RTSP           /tmp/mqtt_bridge.sock     │
│               camera trigger                     │               │
│                                                  │ mTLS / 8883  │
└──────────────────────────────────────────────────┼──────────────┘
                                                   │
                                   ┌───────────────▼─────────────┐
                                   │  UBUNTU LAPTOP              │
                                   │  Mosquitto broker           │
                                   │  - terminates mTLS from Pi  │
                                   │  - bridges to HiveMQ Cloud  │
                                   └───────────────┬─────────────┘
                                                   │ TLS / 8883
                                                   ▼
                                         [HiveMQ Cloud Broker]
                                                   │
                                                   ▼
                                        [ThingsBoard Dashboard]
```

**Inter-process communication on the Pi:**

| Socket | Producer | Consumer |
|---|---|---|
| `/tmp/rfid.sock` | `rfid_hw` C daemon | `gateKeeper.py` |
| `/tmp/mqtt_bridge.sock` | `gateKeeper.py` | `mqtt_publisher.py` |
| `/tmp/stream.sock` | `gateKeeper.py` | `stream_daemon` |

Both `gatekeeper.service` and `industrial-mqtt.service` set `PrivateTmp=no` so
all three sockets are visible across services.

**Payload format** sent from `gateKeeper.py` to `mqtt_publisher.py` over the
bridge socket:

```
UID|NAME|STATUS
e.g.  A1:B2:C3:D4|Hana Tilouche|ALLOWED
```

`mqtt_publisher.py` wraps this into JSON and publishes to
`intercom/factory/scans` over mTLS:

```json
{
  "device_id": "raspberrypi_intercom_01",
  "timestamp": 1782600170,
  "uid": "A1:B2:C3:D4",
  "name_on_card": "Hana Tilouche",
  "access_status": "ALLOWED"
}
```

---

## Layer Structure

```
meta-rfid/
├── conf/
│   └── layer.conf
├── recipes-apps/
│   ├── rfid-project/
│   │   ├── files/
│   │   │   └── gateKeeper.py          # Updated: adds mqtt_bridge.sock handoff
│   │   └── rfid-project_1.0.bb
│   ├── industrial-mqtt/
│   │   ├── files/
│   │   │   ├── mqtt_publisher.py
│   │   │   ├── industrial-mqtt.service
│   │   │   ├── company-ca.crt         # NOT COMMITTED
│   │   │   ├── intercom-001.crt       # NOT COMMITED
│   │   │   └── intercom-001.key       # DO NOT COMMITED
│   │   └── industrial-mqtt_1.0.bb
│   └── camera-stream/
│       ├── files/
│       │   ├── main.c
│       │   ├── stream_daemon.c
│       │   ├── Makefile
│       │   ├── includes/
│       │   ├── src/
│       │   └── stream.service
│       └── camera-stream_1.0.bb
└── recipes-connectivity/
    ├── connman/
    │   ├── connman/
    │   │   ├── wifi.config
    │   │   └── wlan-enable.conf
    │   └── connman_%.bbappend
    └── wpa-supplicant/
        ├── wpa-supplicant/
        │   └── wpa_supplicant.conf-sane
        └── wpa-supplicant_%.bbappend
```

The `gateKeeper.py` in `rfid-project/files/` overrides the version from the
earlier RFID project. The key addition is the Unix socket handoff block that
pipes access events to `mqtt_publisher.py`:

```python
try:
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as s:
        s.connect("/tmp/mqtt_bridge.sock")
        s.sendall(f"{uid}|{name}|{status}".encode('utf-8'))
except Exception:
    pass  # Cloud sync failure does not block local access control
```

---

## Security Model

This project uses **mutual TLS (mTLS)**. Both sides present certificates signed
by a shared private Certificate Authority. The broker rejects any connection
that cannot prove its identity with a valid signed cert.

```
Company CA  (company-ca.crt)
    ├── Signs → server.crt         (Mosquitto laptop broker)
    └── Signs → intercom-001.crt   (Raspberry Pi device)
```

Key Mosquitto settings that enforce this:

```
require_certificate true
use_identity_as_username true
```

With `use_identity_as_username true`, the broker extracts the device name
directly from the certificate CN field (`intercom-001`). No separate
username/password is needed from the Pi side.

The private key (`intercom-001.key`) is installed on the Pi with `0600`
permissions by the Yocto `industrial-mqtt` recipe:

```bitbake
install -m 0600 ${S}/intercom-001.key ${D}${sysconfdir}/mqtt/certs/intercom-001.key
```

---

## Certificate Generation

Run these on your laptop once to bootstrap a credential set:

```bash
chmod +x generate_certs.sh
./generate_certs.sh
```

Copy `company-ca.crt`, `intercom-001.crt`, and `intercom-001.key` into
`meta-rfid/recipes-apps/industrial-mqtt/files/` before building.

---

## Yocto Build

### Prerequisites

```
yocto-rfid/
├── build/
├── meta-openembedded/
├── meta-raspberrypi/
├── meta-rfid/          ← this repo
└── poky/
```

```bash
source poky/oe-init-build-env build

bitbake-layers add-layer ../meta-openembedded/meta-oe
bitbake-layers add-layer ../meta-openembedded/meta-python
bitbake-layers add-layer ../meta-raspberrypi
bitbake-layers add-layer ../meta-rfid
```

### Relevant `local.conf` settings

The settings below are the ones specific to this IoT layer. The full
`local.conf` also includes Wi-Fi, ConnMan, GStreamer, and hardware settings
inherited from the earlier repositories.

```bitbake
MACHINE = "raspberrypi0-2w-64"
ENABLE_SPI_BUS = "1"

DISTRO_FEATURES:append = " systemd usrmerge"
VIRTUAL-RUNTIME_init_manager = "systemd"
DISTRO_FEATURES_BACKFILL_CONSIDERED += "sysvinit"

LICENSE_FLAGS_ACCEPTED += "synaptics-killswitch commercial"

IMAGE_INSTALL:append = " rfid-project industrial-mqtt camera-stream"
```

Note: `ca-certificates` and `intercom-security` are not separate entries here
— the certificates are bundled directly inside the `industrial-mqtt` recipe.

### Build

```bash
bitbake core-image-minimal
```

Flash the `.wic` output to the SD card. All services start on boot.

---

## Laptop Gateway Setup

Copy `local-broker.conf` to YOUR `local-broker.conf` and
fill in your values:

```
# ── LOCAL: mTLS listener for the Pi ──────────────────────────────
listener 8883
allow_anonymous false

cafile   /path/to/company-ca.crt
certfile /path/to/server.crt
keyfile  /path/to/server.key

require_certificate true
use_identity_as_username true

# ── CLOUD: bridge to HiveMQ ──────────────────────────────────────
connection hivemq-cloud-bridge
try_private false
remote_clientid laptop_gateway_01

address YOUR_CLUSTER_ID.s1.eu.hivemq.cloud:8883

bridge_protocol_version mqttv311
bridge_insecure false

remote_username YOUR_HIVEMQ_USERNAME
remote_password YOUR_HIVEMQ_PASSWORD

bridge_cafile /etc/ssl/certs/ca-certificates.crt

topic intercom/factory/scans out 1 "" ""
```

Start from the directory containing your certificates:

```bash
mkdir intercom-security
cd ~/intercom-security
copy the  local-broker.conf in this repo in this folder and fill in your values

mosquitto -c local-broker.conf -v
```

Successful output:

```
Received CONNACK on connection local.laptop_gateway_01.
```

When the Pi connects and a card is scanned, you will see:

```
New client connected from 192.168.1.75 as intercom-001 using TLSv1.2
Received PUBLISH from intercom-001 (... 'intercom/factory/scans' ...)
Sending PUBLISH to hivemq-cloud-bridge (... 'intercom/factory/scans' ...)
```

---

## Cloud Integration

### HiveMQ Cloud

Create a free serverless cluster at [hivemq.com](https://www.hivemq.com).
Create one credential pair with **Publish & Subscribe** permissions.
The broker address and port (8883) go into your `local-broker.conf`.

### ThingsBoard

1. Create a free account at [thingsboard.cloud](https://thingsboard.cloud)
2. Go to **Integrations center → Integrations → Add → MQTT**
3. Set host to your HiveMQ cluster URL, port `8883`, enable SSL
4. Set credentials to your HiveMQ username and password
5. Set topic filter to `intercom/factory/scans`, QoS `1`
6. Create an **Uplink Data Converter** with this JavaScript:

```javascript
var payloadStr = decodeToString(payload);
var data = JSON.parse(payloadStr);

var result = {
    deviceName: data.device_id ? data.device_id : "raspberrypi_intercom_01",
    deviceType: "Intercom Gateway",
    telemetry: {
        employee_name: data.name_on_card,
        card_uid: data.uid,
        access_status: data.access_status === "ALLOWED" ? 1 : 0
    }
};

function decodeToString(payload) {
    return String.fromCharCode.apply(String, payload);
}

return result;
```

Once a card is scanned, the device `raspberrypi_intercom_01` appears
automatically under **Device Management → Devices**. Open **Latest telemetry**
to see live access events.

---

## Running and Verifying

SSH into the Pi after boot:

```bash
ssh root@raspberrypi0-2w-64.local
```

Check service status:

```bash
systemctl status gatekeeper.service
systemctl status industrial-mqtt.service
```

Verify shared sockets are present:

```bash
ls -la /tmp/*.sock
# /tmp/rfid.sock
# /tmp/mqtt_bridge.sock
# /tmp/stream.sock
```

Live logs from both services:

```bash
journalctl -u gatekeeper.service -u industrial-mqtt.service -f
```


---
## Live Dashboard

Real-time access event monitoring via ThingsBoard, receiving telemetry 
from the Pi over mTLS → HiveMQ Cloud → ThingsBoard MQTT integration.

![Dashboard](docs/images/dashboard.png)

---

## What Is Not Committed

```
*.key
*.crt
*.pem
*.csr
*.srl
security.db
datalogger.db
local-broker.conf
```

The `files/` directory inside `industrial-mqtt` contains placeholder filenames.
Follow [Certificate Generation](#certificate-generation) to recreate the
credential set, then copy the three files into that directory before building.

---

## Related Repositories

- [Yocto-RFID-Project](https://github.com/HanaTIL/Yocto-RFID-Project) — base Yocto layer, RFID hardware daemon, SQLite access control
- [Yocto-Intercom-Stream](https://github.com/HanaTIL/Yocto-Intercom-Stream) — GStreamer RTSP camera streaming daemon

---

*Freelance portfolio project — embedded Linux, mTLS network security, IoT cloud integration.*
# Yocto-intercom-IOT
