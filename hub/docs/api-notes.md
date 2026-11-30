# API notes (differences from the OpenAPI draft)

Implemented as in the draft: `/health`, `/api/v1/system`, `/space`, `/buds`, `/parts`, `/parts/{id}`,
`/parts/{id}/readings` (raw points only), `POST /parts/{id}/commands`, `/commands/{id}`.

Added or different:

- `GET /api/v1/parts/{id}/state-history`: on/off history for actors. Points are `{at, value: "on"|"off"|null, source: "person"|"system"}`.
  Add this to `openapi.yaml`.
- `GET /api/v1/faults` and `GET /api/v1/activity`: simple versions without cursors.
- `POST /dev/sim`: development only (`--dev`, localhost only). Not part of the real API.
- `/readings` and `/state-history` accept `from`, `to` (UTC ISO times) and `limit` (1 to 2000). `resolution` must be `raw`.
- Commands: `expiresAt` must be within 5 minutes of the hub's time. `Idempotency-Key` is supported.
- Not implemented yet: auth/session endpoints, users, pairing, builds, blueprints, actions, settings, WebSocket.
