#pragma once

#include "portal_gun.h"

#include <vector>

// Static class that manages the Portal Gun configuration file
class ConfigStore
{
public:
    struct Config
    {
        // TODO: add more options
        bool debugComms;
        bool ledFlickering;
        uint8_t volume;
        std::vector<PortalGun::ColorProfile> colorProfiles;
    };

    ConfigStore() = delete;

    /* Normal Mode */
    // Load the file into a Config struct. On failure, returns false and loads a default Config
    static bool load();

    // Get the Config struct managed by ConfigStore. If load() has not been called yet, throws an exception.
    // Otherwise, returns the loaded Config (default Config if load() failed).
    static const Config &get();

    /* Config Mode */
    // Gets the raw contents of the config file
    static String readRaw();

    // Gets the default config as a serialized JSON string
    static String getDefaultRaw();

    // Validates and saves raw JSON string to the config file
    static bool saveRaw(const String &json);

private:
    static constexpr const char *configPath = "/config.json";
    static Config config;
    static bool loaded;

    static const Config &getDefault();
    static String serialize(const Config &config);
    static bool parse(const String &json, Config &out);
    static String serializeHexString(const CRGB &color);
    static CRGB parseHexString(const String &hex);
};