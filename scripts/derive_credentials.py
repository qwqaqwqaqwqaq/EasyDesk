#!/usr/bin/env python3
"""Deterministic credential derivation for EasyDesk.

Matches app/easydesk/authderivation.cpp (OpenSSL PKCS5_PBKDF2_HMAC SHA-256)
byte-for-byte across Windows, Linux, and CLI deployment scripts.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import sys

ITERATIONS = 100_000
SALT_NET_NAME = b"easydesk-net-name-v1"
SALT_NET_SECRET = b"easydesk-net-secret-v1"
SALT_HOST_API = b"easydesk-host-api-v1"
HOST_API_USER = "easydesk"


def derive_credentials(username: str, password: str) -> dict[str, str]:
    user = username.strip()
    if not user:
        raise ValueError("username must not be empty")
    if not password:
        raise ValueError("password must not be empty")

    material = f"{user}:{password}".encode("utf-8")
    net_name_hex = hashlib.pbkdf2_hmac(
        "sha256", material, SALT_NET_NAME, ITERATIONS, dklen=12
    ).hex()
    net_secret_hex = hashlib.pbkdf2_hmac(
        "sha256", material, SALT_NET_SECRET, ITERATIONS, dklen=16
    ).hex()
    host_api_pass_hex = hashlib.pbkdf2_hmac(
        "sha256", material, SALT_HOST_API, ITERATIONS, dklen=16
    ).hex()

    return {
        "network_name": f"ed-{net_name_hex}",
        "network_secret": net_secret_hex,
        "host_api_user": HOST_API_USER,
        "host_api_pass": host_api_pass_hex,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description="Derive EasyDesk network & host API credentials.")
    parser.add_argument("--user", required=True, help="EasyDesk account username")
    parser.add_argument("--password", required=True, help="EasyDesk account password")
    parser.add_argument("--shell", action="store_true", help="Emit shell KEY=VALUE lines")
    args = parser.parse_args()

    creds = derive_credentials(args.user, args.password)
    if args.shell:
        print(f"EASYDESK_NET_NAME={creds['network_name']}")
        print(f"EASYDESK_NET_SECRET={creds['network_secret']}")
        print(f"EASYDESK_HOST_USER={creds['host_api_user']}")
        print(f"EASYDESK_HOST_PASS={creds['host_api_pass']}")
    else:
        print(json.dumps(creds, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
