#!/usr/bin/env bash
# EasyDesk Linux Host One-Click Setup (EasyTier + Sunshine systemd services)
# Usage:
#   sudo bash linux-host-install.sh --vps tcp://1.2.3.4:11010 --user alice --password secret [--hostname my-linux]
set -euo pipefail

VPS_URL=""
USERNAME=""
PASSWORD=""
HOST_NAME="$(hostname)"
ET_VERSION="v2.6.4"
ET_BIN_DIR=""
TARGET_USER="${SUDO_USER:-$USER}"
UNINSTALL="false"
SKIP_EASYTIER="false"
RPC_PORT="15898"
INSTALL_BIN_DIR="/opt/easydesk/bin"

while [[ $# -gt 0 ]]; do
  case "$1" in
    --vps) VPS_URL="$2"; shift 2 ;;
    --user) USERNAME="$2"; shift 2 ;;
    --password) PASSWORD="$2"; shift 2 ;;
    --hostname) HOST_NAME="$2"; shift 2 ;;
    --et-bin-dir) ET_BIN_DIR="$2"; shift 2 ;;
    --desktop-user) TARGET_USER="$2"; shift 2 ;;
    --rpc-port) RPC_PORT="$2"; shift 2 ;;
    --skip-easytier) SKIP_EASYTIER="true"; shift ;;
    --version) ET_VERSION="$2"; shift 2 ;;
    --uninstall) UNINSTALL="true"; shift ;;
    -h|--help)
      echo "Usage: sudo $0 --vps tcp://IP:11010 --user USER --password PASS [--hostname NAME] [--rpc-port 15898] [--skip-easytier] [--uninstall]"
      exit 0
      ;;
    *) echo "Unknown argument: $1" >&2; exit 1 ;;
  esac
done

if [[ "${EUID}" -ne 0 ]]; then
  echo "[ERROR] Please run with sudo / root privileges." >&2
  exit 1
fi

if [[ "${UNINSTALL}" == "true" ]]; then
  systemctl stop easydesk-easytier 2>/dev/null || true
  systemctl disable easydesk-easytier 2>/dev/null || true
  rm -f /etc/systemd/system/easydesk-easytier.service /etc/easydesk/easytier.env /etc/easydesk/easytier.toml
  systemctl daemon-reload 2>/dev/null || true
  echo "[OK] EasyDesk Linux host EasyTier service removed."
  exit 0
fi

if [[ -z "${VPS_URL}" ]]; then
  read -rp "VPS Server Address (e.g. tcp://1.2.3.4:11010): " VPS_URL
fi
if [[ -z "${USERNAME}" ]]; then
  read -rp "EasyDesk Username: " USERNAME
fi
if [[ -z "${PASSWORD}" ]]; then
  read -rsp "EasyDesk Password: " PASSWORD
  echo ""
fi

if [[ "${VPS_URL}" != *"://"* ]]; then
  VPS_URL="tcp://${VPS_URL}"
fi
if [[ ! "${VPS_URL}" =~ :[0-9]+$ ]]; then
  VPS_URL="${VPS_URL}:11010"
fi

# Derive exact PBKDF2-HMAC-SHA256 credentials matching C++ AuthDerivation
eval "$(python3 - "${USERNAME}" "${PASSWORD}" <<'PY'
import hashlib, shlex, sys
user = sys.argv[1].strip()
pwd = sys.argv[2]
if not user or not pwd:
    sys.exit("Username and password must not be empty")
mat = f"{user}:{pwd}".encode("utf-8")
net_name = "ed-" + hashlib.pbkdf2_hmac("sha256", mat, b"easydesk-net-name-v1", 100000, 12).hex()
net_secret = hashlib.pbkdf2_hmac("sha256", mat, b"easydesk-net-secret-v1", 100000, 16).hex()
host_pass = hashlib.pbkdf2_hmac("sha256", mat, b"easydesk-host-api-v1", 100000, 16).hex()
print(f"NET_NAME={shlex.quote(net_name)}")
print(f"NET_SECRET={shlex.quote(net_secret)}")
print("HOST_USER='easydesk'")
print(f"HOST_PASS={shlex.quote(host_pass)}")
PY
)"

# 1 & 2. Install isolated EasyTier binaries into /opt/easydesk/bin (never overwrites system /usr/local/bin/easytier-core)
if [[ "${SKIP_EASYTIER}" != "true" ]]; then
  install -d -m 0755 "${INSTALL_BIN_DIR}"
  if [[ -n "${ET_BIN_DIR}" && -x "${ET_BIN_DIR}/easydesk-et-core" ]]; then
    echo "[*] Installing bundled EasyDesk EasyTier from ${ET_BIN_DIR}..."
    install -m 0755 "${ET_BIN_DIR}/easydesk-et-core" "${INSTALL_BIN_DIR}/easydesk-et-core"
    [[ -x "${ET_BIN_DIR}/easydesk-et-cli" ]] && install -m 0755 "${ET_BIN_DIR}/easydesk-et-cli" "${INSTALL_BIN_DIR}/easydesk-et-cli"
  elif [[ -n "${ET_BIN_DIR}" && -x "${ET_BIN_DIR}/easytier-core" ]]; then
    echo "[*] Installing bundled EasyTier from ${ET_BIN_DIR}..."
    install -m 0755 "${ET_BIN_DIR}/easytier-core" "${INSTALL_BIN_DIR}/easydesk-et-core"
    [[ -x "${ET_BIN_DIR}/easytier-cli" ]] && install -m 0755 "${ET_BIN_DIR}/easytier-cli" "${INSTALL_BIN_DIR}/easydesk-et-cli"
  elif [[ ! -x "${INSTALL_BIN_DIR}/easydesk-et-core" ]]; then
    ARCH_RAW="$(uname -m)"
    case "${ARCH_RAW}" in
      x86_64|amd64) ET_ARCH="x86_64" ;;
      aarch64|arm64) ET_ARCH="aarch64" ;;
      *) echo "[ERROR] Unsupported arch: ${ARCH_RAW}" >&2; exit 1 ;;
    esac
    TMP_DIR="$(mktemp -d)"
    trap 'rm -rf "${TMP_DIR}"' EXIT
    URL="https://github.com/EasyTier/EasyTier/releases/download/${ET_VERSION}/easytier-linux-${ET_ARCH}-${ET_VERSION}.zip"
    echo "[*] Downloading EasyTier ${ET_VERSION}..."
    curl -fL "${URL}" -o "${TMP_DIR}/easytier.zip"
    unzip -qo "${TMP_DIR}/easytier.zip" -d "${TMP_DIR}/unpack"
    find "${TMP_DIR}/unpack" -name easytier-core -exec install -m 0755 {} "${INSTALL_BIN_DIR}/easydesk-et-core" \;
    find "${TMP_DIR}/unpack" -name easytier-cli -exec install -m 0755 {} "${INSTALL_BIN_DIR}/easydesk-et-cli" \;
  fi

  install -d -m 0700 /etc/easydesk
  cat > /etc/easydesk/easytier.toml <<EOF
instance_name = "easydesk"
hostname = "${HOST_NAME}"
dhcp = true
listeners = [
    "tcp://0.0.0.0:0",
    "udp://0.0.0.0:0"
]

[network_identity]
network_name = "${NET_NAME}"
network_secret = "${NET_SECRET}"

[[peer]]
uri = "${VPS_URL}"

[flags]
dev_name = "easydesk0"
latency_first = true
EOF
  chmod 0600 /etc/easydesk/easytier.toml

  cat > /etc/systemd/system/easydesk-easytier.service <<EOF
[Unit]
Description=EasyDesk Isolated P2P Virtual Network (EasyTier)
After=network-online.target
Wants=network-online.target

[Service]
Type=simple
ExecStart=${INSTALL_BIN_DIR}/easydesk-et-core --rpc-portal 127.0.0.1:${RPC_PORT} --config-file /etc/easydesk/easytier.toml
Restart=always
RestartSec=3

[Install]
WantedBy=multi-user.target
EOF

  systemctl daemon-reload
  systemctl enable --now easydesk-easytier
else
  echo "[*] --skip-easytier enabled: preserving existing system EasyTier, configuring Sunshine only."
fi

# 3. Install & configure Sunshine for the desktop user
if ! command -v sunshine >/dev/null 2>&1; then
  echo "[*] Sunshine not found. Attempting to install latest Debian/Ubuntu package..."
  if command -v apt-get >/dev/null 2>&1; then
    SUN_URL="$(curl -fsSL https://api.github.com/repos/LizardByte/Sunshine/releases/latest \
      | python3 -c 'import json,sys; d=json.load(sys.stdin); print(next((a["browser_download_url"] for a in d.get("assets",[]) if a["name"].endswith("ubuntu-24.04-amd64.deb")), ""))' || true)"
    if [[ -n "${SUN_URL}" ]]; then
      TMP_DEB="$(mktemp --suffix=.deb)"
      curl -fL "${SUN_URL}" -o "${TMP_DEB}"
      apt-get install -y "${TMP_DEB}" || apt-get install -f -y
      rm -f "${TMP_DEB}"
    else
      echo "[WARN] Could not auto-detect Sunshine .deb. Please install Sunshine manually and re-run."
    fi
  fi
fi

if command -v sunshine >/dev/null 2>&1; then
  USER_HOME="$(getent passwd "${TARGET_USER}" | cut -d: -f6)"
  SUN_CFG_DIR="${USER_HOME}/.config/sunshine"
  install -d -o "${TARGET_USER}" -g "${TARGET_USER}" "${SUN_CFG_DIR}"

  # Ensure origin_web_ui_allowed = lan so EasyTier 10.x virtual network can auto-pair via /api/pin
  SUN_CONF="${SUN_CFG_DIR}/sunshine.conf"
  touch "${SUN_CONF}"
  chown "${TARGET_USER}:${TARGET_USER}" "${SUN_CONF}"
  if grep -q '^origin_web_ui_allowed' "${SUN_CONF}"; then
    sed -i 's/^origin_web_ui_allowed.*/origin_web_ui_allowed = lan/' "${SUN_CONF}"
  else
    echo "origin_web_ui_allowed = lan" >> "${SUN_CONF}"
  fi
  if ! grep -q '^sunshine_name' "${SUN_CONF}"; then
    echo "sunshine_name = ${HOST_NAME}" >> "${SUN_CONF}"
  fi

  echo "[*] Configuring Sunshine API credentials for user '${TARGET_USER}'..."
  su - "${TARGET_USER}" -c "sunshine --creds '${HOST_USER}' '${HOST_PASS}'" >/dev/null 2>&1 || true

  # Grant KMS capture capability if available
  SUN_BIN="$(command -v sunshine)"
  setcap cap_sys_admin+p "$(readlink -f "${SUN_BIN}")" 2>/dev/null || true

  # Enable linger + user systemd service if supported
  loginctl enable-linger "${TARGET_USER}" 2>/dev/null || true
  TARGET_UID="$(id -u "${TARGET_USER}")"
  if [[ -d "/run/user/${TARGET_UID}" ]]; then
    sudo -u "${TARGET_USER}" XDG_RUNTIME_DIR="/run/user/${TARGET_UID}" \
      systemctl --user enable --now sunshine 2>/dev/null || true
  fi
fi

# 4. Restrict Sunshine/Apollo ports to EasyTier interface if ufw is active
if command -v ufw >/dev/null 2>&1 && ufw status | grep -q "Status: active"; then
  echo "[*] Allowing Sunshine ports strictly on easydesk0 virtual interface..."
  ufw allow in on easydesk0 to any port 47984:48010 proto tcp >/dev/null
  ufw allow in on easydesk0 to any port 47998:48010 proto udp >/dev/null
fi

echo ""
echo "[OK] EasyDesk Linux host configured!"
echo "     Hostname : ${HOST_NAME}"
echo "     VPS Node : ${VPS_URL}"
echo "     Network  : ${NET_NAME}"
