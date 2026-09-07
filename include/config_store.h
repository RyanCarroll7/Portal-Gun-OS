#pragma once

#include "portal_gun.h"

#include <vector>

class ConfigStore
{
public:
    struct Config
    {
        // TODO: add more options
        bool debugComms;
        bool ledFlickering;
        bool soundEnabled;
        uint8_t volume;
        std::vector<PortalGun::ColorProfile> colorProfiles;
    };

    /* Normal Mode */
    // Load the file into a Config struct. On failure, returns false and loads a default Config
    bool load();

    // Get the Config struct managed by ConfigStore
    const Config &get() const { return config; }

    /* Config Mode */
    // Gets the raw contents of the config file
    String readRaw() const;

    // Validates and saves raw JSON string to the config file
    bool saveRaw(const String &json) const;

private:
    static constexpr const char *configPath = "/config.json";
    Config config;

    static const Config &getDefaultConfig();
    static String serialize(const Config &config);
    static bool parse(const String &json, Config &out);
    static CRGB parseHexString(const String &hex);
};