
#pragma once

#include "config_store.h"

#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <LittleFS.h>

class ConfigServer
{
public:
    static constexpr const char* ssid = "Portal Gun Config";

    ConfigServer(const ConfigStore &configStore) : configStore(configStore) {}

    // Opens the server to incoming connections
    void begin();

    // Handles the next request. Call during SM tick
    void handleClient();

private:
    WebServer server;
    DNSServer dnsServer;
    const ConfigStore &configStore;
};