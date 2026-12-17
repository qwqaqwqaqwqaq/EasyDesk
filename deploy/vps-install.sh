#!/usr/bin/env bash
# EasyDesk VPS Relay / Signaling Node One-Click Installer (EasyTier)
# Usage:
#   sudo bash vps-install.sh [--port 11010] [--version v2.6.4] [--docker] [--uninstall]
set -euo pipefail

PORT="11010"
ET_VERSION="v2.6.4"
USE_DOCKER="false"
UNINSTALL="false"
SERVICE_NAME="easydesk-vps"
BIN_DIR="/usr/local/bin"

while [[ $# -gt 0 ]]; do
  case "$1" in
    --port) PORT="$2"; shift 2 ;;
    --version) ET_VERSION="$2"; shift 2 ;;
    --docker) USE_DOCKER="true"; shift ;;
    --uninstall) UNINSTALL="true"; shift ;;
    -h|--help)
      echo "Usage: sudo $0 [--port 11010] [--version v2.6.4] [--docker] [--uninstall]"
      exit 0
      ;;
    *) echo "Unknown argument: $1" >&2; exit 1 ;;
  esac
done

if [[ "${EUID}" -ne 0 ]]; then
  echo "[ERROR] Please run as root (sudo bash $0)" >&2
  exit 1
fi

if [[ "${UNINSTALL}" == "true" ]]; then
  echo "[*] Uninstalling EasyDesk VPS node..."
  systemctl stop "${SERVICE_NAME}" 2>/dev/null || true
  systemctl disable "${SERVICE_NAME}" 2>/dev/null || true
  rm -f "/etc/systemd/system/${SERVICE_NAME}.service"
  systemctl daemon-reload 2>/dev/null || true
  docker rm -f "${SERVICE_NAME}" 2>/dev/null || true
  echo "[OK] EasyDesk VPS node removed."
  exit 0
fi

configure_firewall() {
  if command -v ufw >/dev/null 2>&1 && ufw status | grep -q "Status: active"; then
    echo "[*] Allowing TCP/UDP ${PORT} in ufw..."
    ufw allow "${PORT}/tcp" >/dev/null
    ufw allow "${PORT}/udp" >/dev/null
  elif command -v firewall-cmd >/dev/null 2>&1 && systemctl is-active --quiet firewalld; then
    echo "[*] Allowing TCP/UDP ${PORT} in firewalld..."
    firewall-cmd --permanent --add-port="${PORT}/tcp" >/dev/null
    firewall-cmd --permanent --add-port="${PORT}/udp" >/dev/null
    firewall-cmd --reload >/dev/null
  fi
}

detect_public_ip() {
  local ip=""
  ip=$(curl -4 -sS --max-time 4 https://api.ipify.org 2>/dev/null || true)
  if [[ -z "${ip}" ]]; then
    ip=$(curl -4 -sS --max-time 4 https://ifconfig.me 2>/dev/null || true)
  fi
  if [[ -z "${ip}" ]]; then
    ip="<YOUR_VPS_IP>"
  fi
  echo "${ip}"
}

if [[ "${USE_DOCKER}" == "true" ]]; then
  if ! command -v docker >/dev/null 2>&1; then
    echo "[ERROR] Docker is not installed. Re-run without --docker for native systemd install." >&2
    exit 1
  fi
  echo "[*] Starting EasyDesk VPS node via Docker (port ${PORT})..."
  docker rm -f "${SERVICE_NAME}" 2>/dev/null || true
  docker run -d --name "${SERVICE_NAME}" --restart unless-stopped \
    --network host \
    easytier/easytier:"${ET_VERSION}" \
    --no-tun \
    --hostname easydesk-vps \
    --listeners "tcp://0.0.0.0:${PORT}" "udp://0.0.0.0:${PORT}" \
    --relay-all-peer-rpc
  configure_firewall
else
  ARCH_RAW="$(uname -m)"
  case "${ARCH_RAW}" in
    x86_64|amd64) ET_ARCH="x86_64" ;;
    aarch64|arm64) ET_ARCH="aarch64" ;;
    *) echo "[ERROR] Unsupported CPU architecture: ${ARCH_RAW}" >&2; exit 1 ;;
  esac

  for dep in curl unzip; do
    if ! command -v "${dep}" >/dev/null 2>&1; then
      echo "[*] Installing ${dep}..."
      apt-get update -y >/dev/null 2>&1 && apt-get install -y "${dep}" >/dev/null 2>&1 || true
    fi
  done

  TMP_DIR="$(mktemp -d)"
  trap 'rm -rf "${TMP_DIR}"' EXIT

  URL="https://github.com/EasyTier/EasyTier/releases/download/${ET_VERSION}/easytier-linux-${ET_ARCH}-${ET_VERSION}.zip"
  echo "[*] Downloading EasyTier ${ET_VERSION} (${ET_ARCH})..."
  curl -fL "${URL}" -o "${TMP_DIR}/easytier.zip"
  unzip -qo "${TMP_DIR}/easytier.zip" -d "${TMP_DIR}/unpack"
  find "${TMP_DIR}/unpack" -name easytier-core -exec install -m 0755 {} "${BIN_DIR}/easytier-core" \;
  find "${TMP_DIR}/unpack" -name easytier-cli -exec install -m 0755 {} "${BIN_DIR}/easytier-cli" \;

  echo "[*] Creating systemd service ${SERVICE_NAME}.service..."
  cat > "/etc/systemd/system/${SERVICE_NAME}.service" <<EOF
[Unit]
Description=EasyDesk Private EasyTier Signaling & Relay Node
After=network-online.target
Wants=network-online.target

[Service]
Type=simple
ExecStart=${BIN_DIR}/easytier-core --no-tun --hostname easydesk-vps --listeners tcp://0.0.0.0:${PORT} udp://0.0.0.0:${PORT} --relay-all-peer-rpc
Restart=always
RestartSec=3
LimitNOFILE=65535

[Install]
WantedBy=multi-user.target
EOF

  systemctl daemon-reload
  systemctl enable --now "${SERVICE_NAME}"
  configure_firewall
fi

PUB_IP="$(detect_public_ip)"
echo ""
echo "============================================================"
echo "  EasyDesk VPS Node is RUNNING!"
echo "  Client Server Address : tcp://${PUB_IP}:${PORT}"
echo "  (Remember to allow TCP ${PORT} & UDP ${PORT} in your cloud"
echo "   provider's security group / firewall!)"
echo "============================================================"
