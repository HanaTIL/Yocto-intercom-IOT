#!/usr/bin/env python3
import socket
import os
import ssl
import json
import time
import paho.mqtt.client as mqtt

# Network settings - Point to your laptop's local IP on your network
LAPTOP_BROKER_IP = "192.168.1.X"  # FIXME: Replace with your laptop's real local IP
PORT = 8883
TOPIC_CLOUD = "intercom/factory/scans"
SOCKET_PATH = "/tmp/mqtt_bridge.sock"

# Secure storage paths populated by the Yocto recipe
CA_CERT = "/etc/mqtt/certs/company_rootCA.crt"
CLIENT_CERT = "/etc/mqtt/certs/raspberrypi.crt"
CLIENT_KEY = "/etc/mqtt/certs/raspberrypi.key"

# Configure the secure MQTT Client
client = mqtt.Client()
client.tls_set(
    ca_certs=CA_CERT,
    certfile=CLIENT_CERT,
    keyfile=CLIENT_KEY,
    cert_reqs=ssl.CERT_REQUIRED,
    tls_version=ssl.PROTOCOL_TLSv1_2
)
client.tls_insecure_set(True) # Allows using local IP addresses instead of formal domains

print(f"[MQTT] Connecting to laptop gateway at {LAPTOP_BROKER_IP}...")
try:
    client.connect(LAPTOP_BROKER_IP, PORT)
    client.loop_start()
    print("[MQTT] Secure mTLS Tunnel ready.")
except Exception as e:
    print(f"[MQTT ERROR] Remote broker unreachable: {e}")

# Clean up old internal pipe if it exists from a crash
if os.path.exists(SOCKET_PATH):
    os.remove(SOCKET_PATH)

# Start internal listening server
server = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
server.bind(SOCKET_PATH)
server.listen(5)

print(f"[BRIDGE] Listening locally for card scans on {SOCKET_PATH}...")

try:
    while True:
        conn, _ = server.accept()
        try:
            data = conn.recv(1024)
            if data:
                # Unpack: "UID|NAME|STATUS"
                decoded_data = data.decode('utf-8')
                parts = decoded_data.split('|')
                
                if len(parts) == 3:
                    uid, name, status = parts[0], parts[1], parts[2]
                    
                    # Package into industry-standard JSON
                    cloud_payload = {
                        "device_id": "raspberrypi_intercom_01",
                        "timestamp": int(time.time()),
                        "uid": uid,
                        "name_on_card": name,
                        "access_status": status
                    }
                    
                    # Fire out over secure network socket
                    json_message = json.dumps(cloud_payload)
                    client.publish(TOPIC_CLOUD, json_message, qos=1)
                    print(f"[CLOUD UPDATE] Pushed to gateway: {json_message}")
                    
        except Exception as e:
            print(f"[BRIDGE ERROR] Error handling data packet: {e}")
        finally:
            conn.close()

except KeyboardInterrupt:
    print("Shutting down MQTT Bridge...")
finally:
    server.close()
    if os.path.exists(SOCKET_PATH):
        os.remove(SOCKET_PATH)
    client.loop_stop()
    client.disconnect()
