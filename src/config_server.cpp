#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <LittleFS.h>

const char *ssid = "PortalLED Config";

WebServer server;

void startCaptivePortal()
{
    // Start the captive portal
    WiFi.mode(WIFI_AP);
    WiFi.softAP(ssid);
    DNSServer dnsServer;
    dnsServer.start(53, "*", WiFi.softAPIP());

    IPAddress ip = WiFi.softAPIP();
    Serial.println(ip); // usually 192.168.4.1

    server.on("/", []()
              { server.send(200, "text/html", "<h1>Welcome to the PortalLED Config Captive Portal</h1>"); });
    server.begin();
}

class ConfigServer
{
public:
    ConfigServer() : server(80), dnsServer() {}

    void begin()
    {
        // Start the captive portal
        WiFi.mode(WIFI_AP);
        WiFi.softAP(ssid);
        dnsServer.start(53, "*", WiFi.softAPIP());

        IPAddress ip = WiFi.softAPIP();
        Serial.println(ip); // usually 192.168.4.1

        server.on("/", HTTP_GET, [this]()
                  { server.send(200, "text/html", "<h1>Welcome to the PortalLED Config Captive Portal</h1>"); });

        server.on("/config", HTTP_GET, [this]()
                  {
                      String configData = server.arg("plain");
                      Serial.println("Received config data: " + configData);
                      server.send(200, "text/plain", "Configuration received"); });

        server.on("/config", HTTP_PUT, [this]()
                  {
                      String configData = server.arg("plain");
                      Serial.println("Received config data: " + configData);
                      server.send(200, "text/plain", "Configuration received"); });

        server.begin();
    }

    void handleClient()
    {
        dnsServer.processNextRequest();
        server.handleClient();
    }

private:
    WebServer server;
    DNSServer dnsServer;
};