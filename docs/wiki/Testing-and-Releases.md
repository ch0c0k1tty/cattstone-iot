# Testing and Releases

## Approach

- Every requirement traces to at least one test case, and a matrix records the mapping.
- Black-box tests are written from the [Requirements](Requirements).
- Every test runs offline.
- The rule engine and the message parser are written test-first where practical, because their behavior is specified precisely.
- Every fixed defect gets a test.

## Test levels

| Level | Scope | Examples |
| --- | --- | --- |
| Unit | One module in isolation | Reading and printing the household text without changing it |
| | | Save-time checks on conflicting and self-triggering rules |
| | | Unknown readings in conditions, and Safeguards holding through silence |
| | | Encoding and decoding bud messages, and rejecting malformed ones |
| | | PIN hashing and lockout |
| Integration | Modules working across an interface | Pairing inside and outside the window |
| | | Reconnection within 30 seconds |
| | | Requested and confirmed output states |
| | | Saved data surviving a restart and a power cut |
| | | Permission checks on every API endpoint |
| System | The whole system in a setting close to a home | Writing a rule that waters dry soil for a new setup and watching it run |
| | | The performance targets on the Requirements page |
| | | Several days of continuous running to reveal memory leaks and storage growth |
| Usability | People using the dashboard | Automated checks and manual review against WCAG 2.2 Level AA |
| | | Task sessions with people who match each persona, non-technical users above all |
| Acceptance | The finished MVP | Every "must" requirement is met |
| | | Each persona can complete its key tasks |

### Safety and security tests

- Disconnect the hub while a pump runs, then confirm the pump returns to its usual value and stops at its maximum run time.
- Replay a captured Bluetooth command.
- Attempt to pair outside the window.
- Call the API and WebSocket without signing in.
- Brute-force the PIN.
- Fuzz the message and import parsers.
- Scan the hub's ports to confirm that only the web and API ports are open.

Findings are checked against the threat model on the [Security](Security) page.

### Acceptance scenarios

1. Set up a hub and two buds.
2. Create a watering automation.
3. Check readings from another device on the home network.
4. Reuse a sensor from a kit in a different automation.

The team runs these first, followed by instructors. Acceptance begins once system testing has passed and no critical defect is open.

## Environments

| Environment | Hardware |
| --- | --- |
| Development | Simulated buds |
| Bench | A real hub with real buds and sensors |
| Pilot | A real plant setup in a home |

Bluetooth range varies with walls and interference, so range and reconnection tests are repeated in several locations. Soil and plant growth cannot be simulated well, which is why the pilot exists.

## Tools

| Code | Tools |
| --- | --- |
| Dashboard | Vitest for unit tests and the TypeScript compiler for type checking |
| Hub | CMake to build, and CTest to run a plain C++ test program |
| Firmware | To be chosen |

## Continuous integration

### Running today

- Every pull request has its branch name checked against [CONTRIBUTING.md](https://github.com/ch0c0k1tty/cattstone-iot/blob/main/CONTRIBUTING.md).
- A push or pull request that changes `hub/` builds the hub and runs its tests.

### Planned

- Every pull request to `main` runs the dashboard's unit tests and type check, then builds each firmware. It merges only when all of them pass.
- System and security tests run nightly or before a release.

## Repositories

| Repository | Holds | For |
| --- | --- | --- |
| [ch0c0k1tty/cattstone-iot](https://github.com/ch0c0k1tty/cattstone-iot) | All source code, plus this wiki and the bug tracker | The development team |
| Community (to be created) | User documentation and release notes, including resources for modders | Households and modders |

The code is public, but the repository does not accept outside contributions.

## Bugs

Bugs are tracked in the development repository's [issue tracker](https://github.com/ch0c0k1tty/cattstone-iot/issues), and users report them there directly. Each report gives steps to reproduce the bug and names the requirement it affects.

## Versioning and releases

Each of Mitty's programs is versioned separately, so the dashboard can ship without a firmware release. Release notes describe user-facing changes in plain language and are published in the community repository.
