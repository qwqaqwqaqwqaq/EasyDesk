#!/usr/bin/env bash
# EasyDesk VPS Relay / Signaling Node One-Click Installer (EasyTier)
# Usage:
#   curl -fsSL https://raw.githubusercontent.com/qwqaqwqaqwqaq/EasyDesk/master/deploy/vps-install.sh | sudo bash
#   curl -fsSL https://raw.githubusercontent.com/qwqaqwqaqwqaq/EasyDesk/master/deploy/vps-install.sh | sudo bash -s -- --port 11010
# Options:
#   --port <PORT>            TCP/UDP listen port (default: 11010)
#   --version <VER>          EasyTier release version (default: v2.6.4)
#   --whitelist <PATTERN>    Relay network whitelist (default: 'ed-*', use '*' to allow all EasyTier networks)
#   --mirror <PREFIX>        Optional GitHub mirror prefix (e.g. https://ghfast.top/)
#   --docker                 Run via Docker instead of native systemd
#   --uninstall              Stop and remove EasyDesk VPS node
set -euo pipefail

PORT="11010"
ET_VERSION="v2.6.4"
WHITELIST="ed-*"
MIRROR=""
USE_DOCKER="false"
UNINSTALL="false"
SERVICE_NAME="easydesk-vps"
BIN_DIR="/usr/local/bin"

while [[ $# -gt 0 ]]; do
  case "$1" in
    --port) PORT="$2"; shift 2 ;;
    --version) ET_VERSION="$2"; shift 2 ;;
    --whitelist) WHITELIST="$2"; shift 2 ;;
    --mirror) MIRROR="$2"; shift 2 ;;
    --docker) USE_DOCKER="true"; shift ;;
    --uninstall) UNINSTALL="true"; shift ;;
    -h|--help)
      echo "Usage: sudo $0 [--port 11010] [--version v2.6.4] [--whitelist 'ed-*'] [--mirror URL] [--docker] [--uninstall]"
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

install_deps() {
  local missing=()
  for dep in curl unzip; do
    command -v "${dep}" >/dev/null 2>&1 || missing+=("${dep}")
  done
  if [[ ${#missing[@]} -eq 0 ]]; then
    return
  fi
  echo "[*] Installing missing packages: ${missing[*]}..."
  if command -v apt-get >/dev/null 2>&1; then
    apt-get update -y >/dev/null 2>&1 && apt-get install -y "${missing[@]}" >/dev/null 2>&1
  elif command -v dnf >/dev/null 2>&1; then
    dnf install -y "${missing[@]}" >/dev/null 2>&1
  elif command -v yum >/dev/null 2>&1; then
    yum install -y "${missing[@]}" >/dev/null 2>&1
  elif command -v apk >/dev/null 2>&1; then
    apk add --no-cache "${missing[@]}" >/dev/null 2>&1
  fi
}

download_with_fallback() {
  local raw_url="$1"
  local dest="$2"
  local candidates=()

  if [[ -n "${MIRROR}" ]]; then
    local m="${MIRROR%/}/"
    candidates+=("${m}${raw_url}")
  fi
  candidates+=(
    "${raw_url}"
    "https://ghfast.top/${raw_url}"
    "https://gh-proxy.com/${raw_url}"
  )

  for u in "${candidates[@]}"; do
    echo "[*] Downloading from: ${u}"
    if curl -fL --connect-timeout 10 --max-time 180 --retry 2 "${u}" -o "${dest}"; then
      return 0
    fi
    echo "[WARN] Failed from ${u}, trying next mirror..." >&2
  done
  echo "[ERROR] All download sources failed. Pass --mirror <url> or upload easytier-core manually." >&2
  return 1
}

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
  for ep in "https://api.ipify.org" "https://ip.sb" "https://ifconfig.me"; do
    ip=$(curl -4 -sS --max-time 4 "${ep}" 2>/dev/null | tr -d '[:space:]' || true)
    if [[ "${ip}" =~ ^[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
      echo "${ip}"
      return 0
    fi
  done
  echo "<YOUR_VPS_IP>"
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
    --relay-network-whitelist "${WHITELIST}" \
    --relay-all-peer-rpc
  configure_firewall
else
  ARCH_RAW="$(uname -m)"
  case "${ARCH_RAW}" in
    x86_64|amd64) ET_ARCH="x86_64" ;;
    aarch64|arm64) ET_ARCH="aarch64" ;;
    *) echo "[ERROR] Unsupported CPU architecture: ${ARCH_RAW}" >&2; exit 1 ;;
  esac

  install_deps

  TMP_DIR="$(mktemp -d)"
  trap 'rm -rf "${TMP_DIR}"' EXIT

  RAW_URL="https://github.com/EasyTier/EasyTier/releases/download/${ET_VERSION}/easytier-linux-${ET_ARCH}-${ET_VERSION}.zip"
  download_with_fallback "${RAW_URL}" "${TMP_DIR}/easytier.zip"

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
ExecStart=${BIN_DIR}/easytier-core --no-tun --hostname easydesk-vps --listeners tcp://0.0.0.0:${PORT} udp://0.0.0.0:${PORT} --relay-network-whitelist "${WHITELIST}" --relay-all-peer-rpc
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
echo "  Relay Whitelist       : ${WHITELIST}"
echo "  Service Status        : systemctl status ${SERVICE_NAME}"
echo "  (Remember to allow TCP ${PORT} & UDP ${PORT} in your cloud"
echo "   provider's security group / firewall!)"
echo "============================================================"
