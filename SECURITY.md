# Security Policy

[English](SECURITY.md) | [简体中文](SECURITY.zh-CN.md)

## Supported versions

Security fixes are applied on the default branch (`main`) of this repository.

## Reporting a vulnerability

Please **do not** open a public GitHub issue for security problems.

Instead, email security@xiaoke.click and include:

- Affected area (factory manager, OTA, boards, host tests, etc.)
- ESP-IDF / chip target if relevant
- Steps to reproduce and impact assessment

We will acknowledge receipt when possible and coordinate a fix and disclosure timeline.

## Security model

- Installed native firmware runs with device-level access. The install confirmation controls which settings the Launcher copies to that firmware.
- Wi-Fi setup uses an open hotspot and HTTP. The local installation page also uses HTTP.
- The Launcher encrypts saved Wi-Fi passwords, Hub device tokens, and pairing keys with application-level AES-GCM before writing them to NVS. Keys derive from firmware data and the device MAC address. The default community build leaves hardware-backed storage encryption disabled.

Keep API keys, object-storage credentials, and local `.env` files out of the repository.
