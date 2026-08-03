#include "config_server.h"

#include "config_store.h"

#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <LittleFS.h>

void ConfigServer::begin()
{
    WiFi.mode(WIFI_AP);
    WiFi.softAP(ssid);
    dnsServer.start(53, "*", WiFi.softAPIP());

    // TODO: update logging
    IPAddress ip = WiFi.softAPIP();
    Serial.println(ip);

    server.serveStatic("/", LittleFS, "/index.html");

    server.on("/config", HTTP_GET, [this]()
              { server.send(200, "application/json", configStore.readRaw()); });

    server.on("/config", HTTP_PUT, [this]()
              { 
                String configData = server.arg("plain"); 
                Serial.println("Received config data: " + configData);
                if (configStore.saveRaw(configData))
                {
                    server.send(200, "application/json", configStore.readRaw());
                } 
                else 
                {
                    server.send(400, "text/plain", "Could not parse response to Config. Please check the structure of your JSON object");
                } });

    server.onNotFound([this]()
                      {
                        server.sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/", true);
                        server.send(302, "text/plain", ""); });

    server.begin();
}

void ConfigServer::handleClient()
{
    dnsServer.processNextRequest();
    server.handleClient();
}