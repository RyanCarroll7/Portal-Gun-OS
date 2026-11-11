#include "config_server.h"

#include "config_store.h"
#include "configuration.h"

#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <LittleFS.h>

WebServer ConfigServer::server;
DNSServer ConfigServer::dnsServer;

void ConfigServer::begin()
{
    WiFi.mode(WIFI_AP);
    WiFi.softAP(ssid);
    dnsServer.start(53, "*", WiFi.softAPIP());

    debugPrint("> Config Server started at ");
    debugPrintln(WiFi.softAPIP());

    server.serveStatic("/", LittleFS, "/index.html");

    server.on("/config", HTTP_GET, handleConfigGet);

    server.on("/config", HTTP_PUT, handleConfigPut);

    server.on("/config/default", HTTP_GET, handleConfigGetDefault);

    server.onNotFound(handleNotFound);

    server.begin();
}

void ConfigServer::handleClient()
{
    dnsServer.processNextRequest();
    server.handleClient();
}

void ConfigServer::handleConfigGet()
{
    server.send(200, "application/json", ConfigStore::readRaw());
}

void ConfigServer::handleConfigPut()
{
    String configData = server.arg("plain");

    debugPrint("> Received config data: ");
    debugPrintln(configData);

    if (ConfigStore::saveRaw(configData))
    {
        server.send(200, "application/json", ConfigStore::readRaw());
    } 
    else 
    {
        server.send(400, "text/plain", "Could not parse response to Config. Please check the structure of your JSON object");
    }
}

void ConfigServer::handleConfigGetDefault()
{
    server.send(200, "application/json", ConfigStore::getDefaultRaw());
}

void ConfigServer::handleNotFound()
{
    debugPrint("> Redirecting request for unknown route '");
    debugPrint(server.uri());
    debugPrintln("' to '/'");
    
    server.sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/", true);
    server.send(302, "text/plain", "");
}