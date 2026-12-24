#include "network_manager.h"
#include "wifi_manager.h"
#include "status_led.h"
#if NETWORK_USE_ETHERNET
#include <ETH.h>
static bool ethernetStarted = false;
#endif

bool networkBegin() {
#if NETWORK_USE_ETHERNET
    // Arduino-ESP32 2.0.17: defaults come from the official WT32 variant.
    // ETH_PHY_POWER is GPIO16, enabling the onboard 50 MHz oscillator.
    ethernetStarted = ETH.begin();
    if (!ethernetStarted) {
        Serial.println(F("[ERROR] Ethernet initialization failed"));
        return false;
    }
    if (STATIC_IP_ENABLED &&
        !ETH.config(IPAddress(STATIC_IP_ADDR), IPAddress(STATIC_GATEWAY),
                    IPAddress(STATIC_SUBNET), IPAddress(STATIC_DNS))) {
        Serial.println(F("[WARN] Ethernet static IP configuration failed"));
    }
    Serial.println(F("[INFO] Ethernet started; waiting for link and IP"));
    return networkIsConnected();
#else
    return wifiManager.begin();
#endif
}

void networkLoop() {
#if NETWORK_USE_ETHERNET
    static bool wasConnected = false;
    static IPAddress lastIP;
    bool connected = networkIsConnected();
    IPAddress ip = networkLocalIP();
    if (connected && (!wasConnected || ip != lastIP)) {
        Serial.println("[INFO] Ethernet IP: " + ip.toString());
        status_led_connected();
    } else if (!connected && wasConnected) {
        Serial.println(F("[WARN] Ethernet disconnected; waiting for link/IP"));
        status_led_error();
    }
    wasConnected = connected;
    lastIP = ip;
    // PHY/link/DHCP recovery belongs to the Ethernet stack. No Wi-Fi reboot timer.
#else
    wifiManager.loop();
#endif
}

bool networkIsConnected() {
#if NETWORK_USE_ETHERNET
    return ethernetStarted && ETH.linkUp() && ETH.localIP() != IPAddress(0, 0, 0, 0);
#else
    return wifiManager.checkConnectivity();
#endif
}

IPAddress networkLocalIP() {
#if NETWORK_USE_ETHERNET
    return ethernetStarted ? ETH.localIP() : IPAddress(0, 0, 0, 0);
#else
    return wifiManager.getLocalIP();
#endif
}

String networkMacAddress() {
#if NETWORK_USE_ETHERNET
    return ethernetStarted ? ETH.macAddress() : String();
#else
    return wifiManager.isInAPMode() ? WiFi.softAPmacAddress() : WiFi.macAddress();
#endif
}

bool networkHasRSSI() {
#if NETWORK_USE_ETHERNET
    return false;
#else
    return !wifiManager.isInAPMode() && networkIsConnected();
#endif
}

int32_t networkRSSI() {
#if NETWORK_USE_ETHERNET
    return 0;
#else
    return networkHasRSSI() ? WiFi.RSSI() : 0;
#endif
}

const char* networkInterfaceName() {
#if NETWORK_USE_ETHERNET
    return "Ethernet";
#else
    return "Wi-Fi";
#endif
}
