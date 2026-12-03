#pragma once
// The bud's Bluetooth link to the hub. The bud is a BLE peripheral with one
// GATT service and one characteristic that carries the frames in
// shared/message_format.md:
//   hub -> bud   write the frame to the characteristic
//   bud -> hub   the bud notifies the characteristic
// The hub must negotiate an ATT MTU of at least 67 so a 64-byte frame fits in
// one packet.
//
// Targets ESP32 chips that use NimBLE (such as the XIAO ESP32C5). Call begin()
// once in setup() and loop() often. Handlers run from loop(), never from the
// Bluetooth task.

#include <stddef.h>
#include <stdint.h>

#include "../protocol/mitty_message.h"

#define MITTY_BLE_SERVICE_UUID "6d697474-7900-4000-8000-000000000001"
#define MITTY_BLE_FRAME_UUID "6d697474-7900-4000-8000-000000000002"
#define MITTY_BLE_MIN_MTU (MITTY_MAX_FRAME + 3)

struct BudComponent {
  uint8_t socket;
  uint16_t component;      // ID within the household (0 is the bud itself)
  uint16_t componentType;  // component type ID
};

struct BudLinkConfig {
  const char* name;  // advertised name, starts with "Mitty"
  uint8_t key[16];   // the bud's own key, used for the frame tag
  uint16_t firmwareVersion;
  const BudComponent* components;
  size_t componentCount;
};

// Called for a COMMAND from the hub. Return 0 to accept, or a mitty_refuse_t
// reason. `durationSeconds` is 0 when the command carried none. After
// accepting, call sendApplied() once the hardware has changed.
typedef uint8_t (*BudCommandHandler)(void* ctx, uint16_t component,
                                     uint8_t member, bool on,
                                     uint16_t durationSeconds);

// Called when the hub is lost, so the bud can return its outputs to their usual
// values.
typedef void (*BudDisconnectHandler)(void* ctx);

class BudLink {
 public:
  bool begin(const BudLinkConfig& config);
  void loop();

  void onCommand(BudCommandHandler handler, void* ctx);
  void onDisconnect(BudDisconnectHandler handler, void* ctx);

  // True once the hub is connected, encrypted, subscribed, and has the bud's
  // HELLO.
  bool ready() const;

  // A reading taken `ageMs` ago. Pass known=false when the value cannot be
  // vouched for. `scaled` is in thousandths of the member's unit. Returns false
  // if the link is not ready.
  bool sendReading(uint16_t component, uint8_t member, bool known,
                   int32_t scaled, uint32_t ageMs);

  // Reports the state the hardware has been driven to. Resent until the hub
  // acknowledges.
  bool sendApplied(uint16_t component, uint8_t member, bool on);
};
