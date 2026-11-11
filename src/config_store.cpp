#include "config_store.h"

#include "configuration.h"
#include "portal_gun.h"

#include <LittleFS.h>
#include <Arduino.h>
#include <ArduinoJson.h>

#include <vector>

bool ConfigStore::loaded = false;
ConfigStore::Config ConfigStore::config;

/* Normal Mode */
bool ConfigStore::load()
{
    loaded = true;
    File file = LittleFS.open(configPath);
    if (!file)
    {
        debugPrint("> Failed to open '");
        debugPrint(configPath);
        debugPrintln("'");
        config = getDefault();
        return false;
    }

    bool result = parse(file.readString(), config);
    file.close();
    if (!result)
    {
        debugPrint("> Failed to parse '");
        debugPrint(configPath);
        debugPrintln("'");
        config = getDefault();
    }

    return result;
}

const ConfigStore::Config &ConfigStore::get()
{
    if (!loaded)
        throw "ConfigStore::get() called before load()";
    return config;
}

/* Config Mode */
String ConfigStore::readRaw()
{
    File file = LittleFS.open(configPath);
    if (!file)
    {
        debugPrint("> Failed to open '");
        debugPrint(configPath);
        debugPrintln("'; returning default config");
        return getDefaultRaw();
    }

    String json = file.readString();
    file.close();
    return json;
}

String ConfigStore::getDefaultRaw()
{
    return serialize(getDefault());
}

bool ConfigStore::saveRaw(const String &json)
{
    Config temp;
    if (!parse(json, temp))
    {
        debugPrintln("> Failed to parse incoming JSON as Config");
        return false;
    }

    File file = LittleFS.open(configPath, FILE_WRITE, true);
    if (!file)
    {
        debugPrint("> Failed to open '");
        debugPrint(configPath);
        debugPrintln("'");
        return false;
    }

    int result = file.println(serialize(temp));
    file.close();
    if (result == 0)
    {
        debugPrint("> Failed to write to '");
        debugPrint(configPath);
        debugPrintln("'");
        return false;
    }

    return true;
}

const ConfigStore::Config &ConfigStore::getDefault()
{
    static const Config defaultConfig = {
        .debugComms = false,
        .ledFlickering = true,
        .volume = 15,
        .colorProfiles = {
            PortalGun::ColorProfile{CRGB(0, 149, 255), CRGB(255, 55, 0)},
            PortalGun::ColorProfile{CRGB(104, 205, 250), CRGB(80, 0, 249)},
            PortalGun::ColorProfile{CRGB(254, 238, 103), CRGB(200, 0, 0)},
        },
    };
    return defaultConfig;
}

String ConfigStore::serialize(const Config &config)
{
    // TODO: Update once Config is updated
    JsonDocument doc;
    doc["debugComms"] = config.debugComms;
    doc["ledFlickering"] = config.ledFlickering;
    doc["volume"] = config.volume;

    JsonArray arr = doc["colorProfiles"].to<JsonArray>();
    for (const PortalGun::ColorProfile &profile : config.colorProfiles)
    {
        JsonObject profileObj = arr.add<JsonObject>();
        profileObj["primary"] = serializeHexString(profile.primaryColor);
        profileObj["secondary"] = serializeHexString(profile.secondaryColor);
    }

    String json;
    serializeJson(doc, json);
    return json;
}

bool ConfigStore::parse(const String &json, Config &out)
{
    // TODO: Update once Config is updated
    Config defaultConfig = getDefault();
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, json);
    if (!error)
    {
        out.debugComms = doc["debugComms"] | defaultConfig.debugComms;
        out.ledFlickering = doc["ledFlickering"] | defaultConfig.ledFlickering;
        out.volume = min(doc["volume"] | defaultConfig.volume, (uint8_t)30);

        JsonArray arr = doc["colorProfiles"];
        out.colorProfiles.clear();
        out.colorProfiles.reserve(arr.size());
        for (JsonObject profile : arr)
        {
            PortalGun::ColorProfile colorProfile;
            colorProfile.primaryColor = parseHexString(profile["primary"]);
            colorProfile.secondaryColor = parseHexString(profile["secondary"]);
            out.colorProfiles.push_back(colorProfile);
        }

        return true;
    }
    else
    {
        debugPrint("> Failed to parse '");
        debugPrint(configPath);
        debugPrintln("'");
        return false;
    }
}

String ConfigStore::serializeHexString(const CRGB &color)
{
    char hexString[8];
    snprintf(hexString, sizeof(hexString), "#%02X%02X%02X", color.r, color.g, color.b);
    return String(hexString);
}

CRGB ConfigStore::parseHexString(const String &hex)
{
    int beginIndex = 0;
    if (hex[0] == '#')
    {
        beginIndex = 1;
    }

    uint32_t rgbNum = strtoul(hex.substring(beginIndex).c_str(), NULL, 16);
    return CRGB(rgbNum);
}