#pragma once
#include <Arduino.h>
struct NetworkConfig {
 char ssid[33], wifiPassword[65], host[254], user[129], password[129];
 uint16_t port;
 uint32_t version;
};
extern NetworkConfig network;
bool loadNetwork();
bool startPortal();
void servicePortal();
bool portalActive();
bool configButtonPressed();
