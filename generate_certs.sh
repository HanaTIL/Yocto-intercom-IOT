#!/bin/bash

# Define the gateway IP variable
LAPTOP_IP="192.168.1.xx"

echo "[INFO] Manufacturing security infrastructure for IP: $LAPTOP_IP"

# CA
openssl genrsa -out company-ca.key 2048
openssl req -x509 -new -nodes -key company-ca.key -sha256 -days 365 -out company-ca.crt -subj "/CN=IntercomCA"

# Laptop Server (Uses the variable natively)
openssl genrsa -out server.key 2048
openssl req -new -key server.key -out server.csr -subj "/CN=$LAPTOP_IP"
openssl x509 -req -in server.csr -CA company-ca.crt -CAkey company-ca.key -CAcreateserial -out server.crt -days 365 -sha256

# Pi Device
openssl genrsa -out intercom-001.key 2048
openssl req -new -key intercom-001.key -out intercom-001.csr -subj "/CN=intercom-001"
openssl x509 -req -in intercom-001.csr -CA company-ca.crt -CAkey company-ca.key -CAcreateserial -out intercom-001.crt -days 365 -sha256

echo "[SUCCESS] Cryptographic provisioning complete."
