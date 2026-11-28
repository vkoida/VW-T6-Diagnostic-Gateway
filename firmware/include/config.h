#pragma once
#define CAN_TX 7
#define CAN_RX 6
#define CONFIG_AP_PASSWORD "123456789"
#define CONFIG_BUTTON_PIN 0

// Enable ONLY after verifying that board power is cut when ignition is off.
#define CONFIRMED_IGNITION_SWITCHED_POWER true

// Service 04 is permitted only through the authenticated, guarded local web procedure.
// Disable this to build a fully read-only diagnostic gateway.
#define ENABLE_ENGINE_DTC_CLEAR true
