
#pragma once

#include "config_store.h"

#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <LittleFS.h>

// Static class that runs a web server for configuration of the Portal Gun
class ConfigServer
{
public:
    static constexpr const char* ssid = "Portal Gun Config";

    ConfigServer() = delete;

    // Opens the server to incoming connections
    static void begin();

    // Handles the next request. Call during SM tick
    static void handleClient();

private:
    static WebServer server;
    static DNSServer dnsServer;

    static void handleConfigGet();
    static void handleConfigPut();
    static void handleConfigGetDefault();
    static void handleNotFound();
};