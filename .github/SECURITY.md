# Security Policy

## Supported Versions

This project is under active development. Only the latest code on `main` receives security fixes.

---

## Reporting a Vulnerability

Please do not report security issues in public issues, pull requests or discussions.

Report them privately through GitHub instead:

1. Go to the **Security** tab of this repository.
2. Click **Report a vulnerability**.
3. Describe the issue, the component affected (`buds`, `hub`, `frontend` or `shared`), and steps to reproduce it.

If you can't use that option, contact the repository owners listed in `.github/CODEOWNERS`.

---

## Scope

In scope:

- Firmware and communication between buds and the hub, including BLE transport.
- The hub software and its network interfaces.
- The web dashboard (`frontend`), including authentication and input handling.

Out of scope:

- Issues that need physical access to a device the attacker already controls.
- Vulnerabilities in third-party dependencies that have no impact on this project. Report those upstream.
- Denial of service through excessive traffic.
