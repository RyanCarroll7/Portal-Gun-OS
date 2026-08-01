#include "portal_gun.h"

#include "configuration.h"

#include <Arduino.h>

#include <vector>

/* Flash-curve constants, derived from the tick rate + flash duration */
#define NUM_FLASH_TICKS (FLASH_DURATION / (SM_TICK_RATE / 1000))
#define FLASH_TICK_DROP (NUM_FLASH_TICKS / 2)
#define FLASH_REBUILD_SLOPE float(((MIN_BRIGHTNESS - FLASH_DROP) / (NUM_FLASH_TICKS - FLASH_TICK_DROP)))

PortalGun::PortalGun(const std::vector<ColorProfile> &profiles = {})
    : colorProfiles(profiles),
      currentBrightness(MAX_BRIGHTNESS / 255.0f),
      flickerStep((MAX_BRIGHTNESS + MIN_BRIGHTNESS) / 2)
{
}

void PortalGun::tick()
{
    if (pendingRotate != 0 && !colorProfiles.empty())
    {
        const int n = colorProfiles.size();
        // Wrap the index around the number of profiles, allowing negative deltas to cycle backwards
        colorProfileIndex = ((colorProfileIndex + pendingRotate) % n + n) % n;
        // Don't update color until the first portal has been shot
        if (portalColor != CRGB(0, 0, 0))
            updateColor();
    }

    switch (state)
    {
    case State::Idle:
        tickIdle();
        break;
    case State::ShootingPrimary:
    case State::ShootingSecondary:
        tickShooting();
        break;
    case State::HoldingItem:
        tickHolding();
        break;
    }

    // Reset input flags
    pendingRotate = 0;
    reqShootPrimary = false;
    reqShootSecondary = false;
    reqToggleHold = false;
}

void PortalGun::enter(State next)
{
    state = next;
    switch (next)
    {
    case State::ShootingPrimary:
        isPrimary = true;
        updateColor();
        flashTick = 0;
        pendingSound = Sound::ShootPrimary;
        break;
    case State::ShootingSecondary:
        isPrimary = false;
        updateColor();
        flashTick = 0;
        pendingSound = Sound::ShootSecondary;
        break;
    case State::HoldingItem:
        pendingSound = Sound::HoldStart;
        break;
    case State::Idle:
        break;
    }
}

void PortalGun::tickIdle()
{
    if (reqToggleHold)
    {
        enter(State::HoldingItem);
        return;
    }
    else if (reqShootPrimary)
    {
        enter(State::ShootingPrimary);
        return;
    }
    else if (reqShootSecondary)
    {
        enter(State::ShootingSecondary);
        return;
    }
    applyFlicker();
}

void PortalGun::tickShooting()
{
    if (flashTick < FLASH_TICK_DROP)
    {
        // Full LED brightness (bright flash):
        currentBrightness = 1.0f;
        flashTick++;
    }
    else if (flashTick == FLASH_TICK_DROP)
    {
        // Drop brightness to 0:
        currentBrightness = 0.0f;
        flashTick++;
    }
    else if (flashTick < NUM_FLASH_TICKS)
    {
        // Rebuild brightness:
        currentBrightness += FLASH_REBUILD_SLOPE / 255.0f;
        flashTick++;
    }
    else
    {
        flashTick = 0;
        enter(State::Idle);
    }
}

void PortalGun::tickHolding()
{
    // Release when the rotary encoder is pressed again:
    if (reqToggleHold)
    {
        pendingSound = Sound::HoldStop;
        enter(State::Idle);
        return;
    }

    // TODO: Animate LEDs w/ "pulsing" lime color instead of reusing idle flicker.
    applyFlicker();
}

void PortalGun::applyFlicker()
{
#if ENABLE_LED_FLICKERING
    flickerStep += random(-FLICKER_STRENGTH + 1, FLICKER_STRENGTH);
    flickerStep = constrain(flickerStep, MIN_BRIGHTNESS, MAX_BRIGHTNESS);
    currentBrightness = flickerStep / 255.0f;
#endif
}

void PortalGun::updateColor()
{
    if (colorProfiles.empty())
        return;
    portalColor = isPrimary ? colorProfiles[colorProfileIndex].primaryColor
                            : colorProfiles[colorProfileIndex].secondaryColor;
}
