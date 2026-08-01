#pragma once

#include <FastLED.h>

#include <vector>

class PortalGun
{
public:
    // States of the Portal Gun state machine
    enum class State
    {
        Idle,
        ShootingPrimary,
        ShootingSecondary,
        HoldingItem
    };

    // Sounds that the Portal Gun can play
    enum class Sound
    {
        None,
        ShootPrimary,
        ShootSecondary,
        HoldStart,
        HoldStop
    };

    // Color profile data for the Portal Gun
    struct ColorProfile
    {
        CRGB primaryColor;
        CRGB secondaryColor;
    };

    // Creates a PortalGun instance, optionally with the given color profiles.
    // Profiles may be supplied later via setColorProfiles() (e.g. once ConfigStore has loaded)
    explicit PortalGun(const std::vector<ColorProfile> &profiles = {});

    // Replaces the color profiles used by the state machine and resets the active profile index
    void setColorProfiles(const std::vector<ColorProfile> &profiles)
    {
        colorProfiles = profiles;
        colorProfileIndex = 0;
    }

    /* Input requests, called BEFORE state machine tick(). Flags are reset after tick() */
    // Request to shoot the primary portal
    void shootPrimary() { reqShootPrimary = true; }
    // Request to shoot the secondary portal
    void shootSecondary() { reqShootSecondary = true; }
    // Request to toggle holding an item
    void toggleHold() { reqToggleHold = true; }
    // Request to cycle through `delta` color profiles
    void cycleProfile(int delta) { pendingRotate += delta; }

    // Advance the state machine by one tick. Consumes input requests, updates state, and resets flags
    void tick();

    /* Output state, called AFTER state machine tick() */
    // Get the current state of the Portal Gun state machine
    State getState() const { return state; }
    // Get the color of the most recently shot portal (black if none have been shot yet)
    CRGB getPortalColor() const { return portalColor; }
    // Get the color of the claws (currently always lime)
    // TODO: Make this configurable in the future and/or change with held item state
    CRGB getClawColor() const { return {206, 255, 46}; }
    // Get the current brightness of the Portal Gun lights (0-255). Always updates while shooting; if flicker is enabled, also updates while idle
    uint8_t getBrightness() const { return uint8_t(currentBrightness * 255.0f); }
    // Returns and clears the sound request for this tick
    Sound consumeSound()
    {
        Sound s = pendingSound;
        pendingSound = Sound::None;
        return s;
    }

private:
    void enter(State next);
    void updateColor();
    void tickIdle();
    void tickShooting();
    void tickHolding();
    void applyFlicker();

    std::vector<ColorProfile> colorProfiles;
    int colorProfileIndex = 0;
    bool isPrimary = true;
    CRGB portalColor = {0, 0, 0};
    float currentBrightness;

    /* State machine state and sound request, updated each tick() */
    State state = State::Idle;
    Sound pendingSound = Sound::None;

    /* Brightness control helpers, updated each tick() */
    uint16_t flashTick = 0;
    uint8_t flickerStep;

    /* Input event requests, reset each tick() */
    bool reqShootPrimary = false;
    bool reqShootSecondary = false;
    bool reqToggleHold = false;
    int pendingRotate = 0;
};
