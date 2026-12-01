# Security

## Requirements

| ID | Requirement | Details |
| --- | --- | --- |
| SR-1 | Access to any protected resource or control must require authorization. | Viewing readings and changing anything both require it. The hub rejects unauthenticated requests to the API and the WebSocket. The local PIN locks for a period after repeated failed attempts. |
| SR-2 | All stored data must be protected and private. | Readings, logs, rules, and accounts are stored on the hub. Passwords and PINs are stored as salted hashes. A bud stores only the credentials it needs to reach its hub. Users must be able to delete their data. |
| SR-3 | A software fault or an attack must not cause physical harm or damage. | An output with no usable rule returns to its usual value when contact with the hub is lost. Every output has a maximum run time, enforced on the bud. Buds reject unsigned or modified firmware. |
| SR-4 | Data in transit must be protected against eavesdropping and tampering. | Buds pair using Bluetooth LE Secure Connections, with user confirmation. The hub ignores any device that is not paired. Messages carry a counter so that a captured command cannot be replayed. |
| SR-5 | The hub must expose as little to the network as possible. | It opens only the ports the dashboard and API need. Buds expose no service other than Bluetooth. The hub should cap connections and request sizes so that a client cannot crash it. |

## Signing in

The app asks a person to sign in before it shows a home (FR-7). On the home network, the hub can require a four-digit PIN. Permissions limit who can manage accounts or pair new buds.

A bud can be paired only during a short window that a person opens, either with the hub's button or from the dashboard after signing in.

The [hub prototype](Hub#the-prototype) stands in for accounts with one shared token, read from the `MITTY_TOKEN` environment variable and required on every API request. The dashboard asks for it once, on a sign-in screen. The prototype has no encrypted connection yet, so by default it listens only on the machine it runs on.

## Threat model

Threats are grouped by STRIDE category.

### Spoofing

| Threat | Mitigation |
| --- | --- |
| A rogue device impersonates a bud and injects false readings | Buds pair with encrypted, bonded Bluetooth, and messages are authenticated |
| A rogue device impersonates the hub | Each bud connects only to its paired hub |
| A fake "Mitty" device appears during the pairing window | The person compares a code on both devices before approving |
| Someone guesses the four-digit PIN | Attempts are rate-limited and the PIN locks |

### Tampering

| Threat | Mitigation |
| --- | --- |
| Messages between a bud and the hub are modified | Traffic is encrypted and authenticated |
| Malicious firmware is flashed onto a bud | Buds reject unsigned or modified firmware |
| Traffic is modified on the home network | The dashboard uses an encrypted connection |
| An imported automation is malicious | Imports pass the same checks as any saved rule, and Safeguards bind them |
| An API request is malformed | Requests and messages are validated before they are accepted |

### Repudiation

| Threat | Mitigation |
| --- | --- |
| A change cannot be traced to a person | The hub logs each sign-in and each change to settings or pairings |
| An attacker edits the logs | Logs are append-only |
| Failed attempts go unrecorded | The hub records failed sign-ins and pairing attempts. Logs never contain passwords or keys. |
| Automatic purging destroys evidence | Security events are exempt from purging |

### Information disclosure

| Threat | Mitigation |
| --- | --- |
| Someone listens to Bluetooth traffic | Traffic is encrypted |
| A PIN or session is sniffed on the home network | The dashboard uses an encrypted connection |
| The hub or its storage card is stolen | Passwords are salted hashes, and access to keys is restricted |
| One bud is captured | Each bud has its own keys, so the others stay protected |
| An exported automation leaks identifiers | Identifiers and credentials are stripped on export |

### Denial of service

| Threat | Mitigation |
| --- | --- |
| Pairing requests flood the hub | Pairing is allowed only during a short window |
| A rogue device fills the hub's Bluetooth connection slots | The hub ignores unpaired devices |
| Requests flood the API or WebSocket | The API caps connections and request sizes |
| An attacker triggers lockouts to shut out the owner | Lockouts are temporary and apply per device and account |
| Logs and readings fill storage | Old entries are purged, and the user is warned when storage runs low |
| The hub loses power or its storage fails | Buds keep their Safeguards active and reconnect once the hub returns |

### Elevation of privilege

| Threat | Mitigation |
| --- | --- |
| A signed-in user reaches admin functions | Permissions limit who can manage accounts or pair buds |
| Modder tools give direct access to hardware | The tools are hidden by default, and their commands stay bound by Safeguards |
| Modder-made hardware misbehaves | It follows the same pairing and message checks as any other part |
| An open service gives access to the operating system | Only the web and API ports are exposed |

## Open question

How browsers will trust the hub's certificate on the home network is undecided.

## References

- [NIST IoT Device Cybersecurity Capability Core Baseline](https://csrc.nist.gov/pubs/ir/8259/a/final)
- [OWASP Internet of Things Project](https://owasp.org/www-project-internet-of-things/)
