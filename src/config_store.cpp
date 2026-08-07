#include "config_store.h"

#include "configuration.h"
#include "portal_gun.h"

#include <LittleFS.h>
#include <Arduino.h>
#include <ArduinoJson.h>

#include <vector>

/* Normal Mode */
bool ConfigStore::load()
{
    File file = LittleFS.open(configPath);
    if (!file)
    {
        debugPrintln("> Failed to open 'color_profiles.jsonc'");
        return false;
    }

    bool result = parse(file.readString(), config);
    file.close();
    if (!result)
    {
        debugPrintln("> Failed to parse 'color_profiles.jsonc'");
        // TODO: load default config
    }

    return result;
}

/* Config Mode */
String ConfigStore::readRaw() const
{
    File file = LittleFS.open(configPath);
    if (!file)
    {
        debugPrintln("> Failed to open 'color_profiles.jsonc'");
        return emptyString;
    }

    String json = file.readString();
    file.close();
    return json;
}

bool ConfigStore::saveRaw(const String &json) const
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
        debugPrintln("> Failed to open 'color_profiles.jsonc'");
        return false;
    }

    int result = file.println(json);
    file.close();
    if (result == 0)
    {
        debugPrintln("> Failed to write to 'color_profiles.jsonc'");
        return false;
    }

    return true;
}

bool ConfigStore::parse(const String &json, Config &out)
{
    // TODO: Accept partial body, populate with current values
    // TODO: Update once Config is updated
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, json);
    if (!error)
    {
        out.debugComms = doc["debugComms"] | false;
        out.ledFlickering = doc["ledFlickering"] | true;
        out.soundEnabled = doc["sound"]["enabled"] | true;
        out.volume = doc["sound"]["volume"] | 50;
        JsonArray arr = doc["colorProfiles"];
        out.colorProfiles.clear();
        out.colorProfiles.reserve(arr.size());
        for (JsonObject profile : arr)
        {
            PortalGun::ColorProfile colorProfile;
            String primary = profile["primary"];
            String secondary = profile["secondary"];
            colorProfile.primaryColor = parseHexString(primary);
            colorProfile.secondaryColor = parseHexString(secondary);
            out.colorProfiles.push_back(colorProfile);
            debugPrint("> Loaded [{");
            debugPrint(colorProfile.primaryColor.r);
            debugPrint(", ");
            debugPrint(colorProfile.primaryColor.g);
            debugPrint(", ");
            debugPrint(colorProfile.primaryColor.b);
            debugPrint("}, {");
            debugPrint(colorProfile.secondaryColor.r);
            debugPrint(", ");
            debugPrint(colorProfile.secondaryColor.g);
            debugPrint(", ");
            debugPrint(colorProfile.secondaryColor.b);
            debugPrintln("}]");
        }
        debugPrint("> Loaded ");
        debugPrint(out.colorProfiles.size());
        debugPrintln(" color profiles.");
        return true;
    }
    else
    {
        debugPrintln("> Failed to parse color_profiles.jsonc");
        return false;
    }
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