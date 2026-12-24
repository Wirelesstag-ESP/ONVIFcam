#pragma once
#include <Arduino.h>
#include <IPAddress.h>
#include "config.h"

// Ethernet starts asynchronously; false can mean DHCP is still pending.
bool networkBegin();
void networkLoop();
bool networkIsConnected();
IPAddress networkLocalIP();
String networkMacAddress();
// 0 is an unavailable sentinel for Ethernet/AP/disconnected Wi-Fi, not dBm.
int32_t networkRSSI();
bool networkHasRSSI();
const char* networkInterfaceName();
