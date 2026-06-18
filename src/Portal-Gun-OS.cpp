/*
  Portal Gun V2 © 2025 by EVARATE is licensed under CC BY-NC 4.0
*/

// Includes:
#include <Arduino.h>
#include <FastLED.h>
#include <ESP32TimerInterrupt.h>
#include <SoftwareSerial.h>
#include <DFRobotDFPlayerMini.h>
#include <RotaryEncoder.h>
#include <driver/adc.h>
#include "configuration.h"

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
//////////                                           INITIALIZATION                                           //////////

// Class for a LED Color:
// TODO: Replace w/ RGB? (investigate ease of dimming effects)
// TODO: Compare size to sizeof(CHSV)
struct ColorHSV
{
    uint8_t h = 0;
    uint8_t s = 0;
    uint8_t v = 0;
    ColorHSV(uint8_t h, uint8_t s, uint8_t v) : h(h), s(s), v(v) {};
};

// Struct for a color profile:
struct ColorProfile
{
    ColorHSV primaryColor;
    ColorHSV secondaryColor;
};

// Class containing all LED data:
class LEDData
{
public:
    // Returns the current portal color based on the active color profile and portal slot, or black if no portal has been shot yet.
    ColorHSV getPortalColor() { return portalColor; }

    // Returns the current claw color. Currently always white.
    ColorHSV getClawColor() { return {255, 255, 255}; }

    // Set the current color profile and update the active color accordingly. Index is modulo-bounded to the number of available profiles.
    // If the current portal color is black (first portal hasn't been shot), the new color profile will be set but the active color won't
    // be updated until a portal is shot.
    void setColorProfile(int index)
    {
        colorProfileIndex = (index % NUM_COLOR_PROFILES + NUM_COLOR_PROFILES) % NUM_COLOR_PROFILES;
        // If the current color is black (first portal hasn't been shot), don't set the new color
        if (!(portalColor.h == 0 && portalColor.s == 0 && portalColor.v == 0))
            updateColor();
    }

    // Set the current portal slot (primary or secondary) and update the active color accordingly
    void setPortalSlot(bool primary)
    {
        isPrimary = primary;
        updateColor();
    }

    float currentBrightness = 0.0;

    CRGB mainArray[LED_COUNT_MAIN];
    CRGB clawArray[LED_COUNT_CLAW];

private:
    int colorProfileIndex = 0;
    ColorHSV portalColor = {0, 0, 0};
    bool isPrimary = true;
    inline static const ColorProfile colorProfiles[] = {
        {{COL1_H, COL1_S, COL1_V}, {COL2_H, COL2_S, COL2_V}}, // Orange and Blue
        {{COL3_H, COL3_H, COL3_H}, {85, 255, 255}}            // Green and Red
    };
    static const size_t NUM_COLOR_PROFILES = sizeof(colorProfiles) / sizeof(colorProfiles[0]);

    void updateColor() { portalColor = isPrimary ? colorProfiles[colorProfileIndex].primaryColor : colorProfiles[colorProfileIndex].secondaryColor; }
};
LEDData leds; // Global LED Data

// Struct containing all Sound data:
#if ENABLE_SOUND
SoftwareSerial softSerial1(PIN_SPEAKER1_RX, PIN_SPEAKER1_TX);
SoftwareSerial softSerial2(PIN_SPEAKER2_RX, PIN_SPEAKER2_TX);
DFRobotDFPlayerMini dfPlayer1; // Idle-Hum      (5W)
DFRobotDFPlayerMini dfPlayer2; // Sound-Effects (3W)
uint8_t volume_spk1 = VOLUME_PLAYER1;
uint8_t volume_spk2 = VOLUME_PLAYER2;
#endif

enum SOUND_IDLE_FILE
{ // Soundfiles for Speaker 1
    SOUND0_IDLE = 1
};

enum SOUND_EFFECT_FILE
{ // Soundfiles for Speaker 2
    SOUND1_ORANGE_1 = 1,
    SOUND1_ORANGE_2 = 2,
    SOUND1_ORANGE_3 = 3,
    SOUND1_ORANGE_4 = 4,
    SOUND1_BLUE_1 = 5,
    SOUND1_BLUE_2 = 6,
    SOUND1_BLUE_3 = 7,
    SOUND1_BLUE_4 = 8,
    SOUND1_SPEAKER_1 = 9,
    SOUND1_SPEAKER_2 = 10,
    SOUND1_HUE = 11,
    SOUND1_SATURATION = 12,
    SOUND1_BRIGHTNESS = 13,
    SOUND1_CONFIRM = 14,
    SOUND1_ERROR = 15,
    SOUND1_CLICK = 16,
    SOUND1_ACTIVATION = 17,
    SOUND1_LOW_BATTERY = 18,
    SOUND1_USE_ITEM_START = 19,
    SOUND1_USE_ITEM_LOOP = 20,
    SOUND1_USE_ITEM_STOP = 21
};

// Flickering Variables:
#if ENABLE_LED_FLICKERING
struct flickerData
{
    uint8_t step = (MAX_BRIGHTNESS + MIN_BRIGHTNESS) / 2;
    uint8_t max = MAX_BRIGHTNESS;
    uint8_t min = MIN_BRIGHTNESS;
};
flickerData flicker;
#endif

#define NUM_FLASH_TICKS (FLASH_DURATION / (SM_TICK_RATE / 1000))                                         // Number of ticks for the entire flash duration
#define FLASH_TICK_DROP NUM_FLASH_TICKS / 2                                                              // Number of ticks for full brightness. Brightens, then drops to 0 and rebuilds to MIN_BRIGHTNESS
#define FLASH_REBUILD_SLOPE float(((MIN_BRIGHTNESS - FLASH_DROP) / (NUM_FLASH_TICKS - FLASH_TICK_DROP))) // Slope for rebuilding brightness

// Battery Data:
struct batteryData
{
    uint16_t allReadings[20];
    uint8_t readingIndex = 0;
    uint16_t currentReading = 0;
    uint16_t sumReadings = 0;
    uint16_t averageReading = 0;
    float percentage = 0.0;
};
batteryData battery1;
batteryData battery2;

// Rotary Encoder:
RotaryEncoder rotaryEnc(PIN_ROTENC_DT, PIN_ROTENC_CLK, RotaryEncoder::LatchMode::FOUR3);

// State machine states:
enum SM_STATE
{
    IDLE,
    SHOOTING1,
    SHOOTING2,
    HOLD_ITEM
};
SM_STATE sm_state = IDLE;

// Variables and Flags:
volatile bool flagStateMachineTickIsDue = false;
volatile bool flagOrangePressed = false;
volatile bool flagBluePressed = false;
volatile bool flagREleft = false;
volatile bool flagREright = false;
volatile bool flagREpress = false;

// Timer for State Machine Tick:
ESP32Timer timer(0);

//////////                                           INITIALIZATION                                           //////////
////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
//////////                                         FUNCTION PROTOTYPES                                        //////////

// Setup Functions:
bool setupSerial();
bool setupLEDs();
bool setupPins();
bool setupSMTimer();
bool setupSound();

// Button press ISR Functions:
void IRAM_ATTR onOrangeButtonPress();
void IRAM_ATTR onBlueButtonPress();
void IRAM_ATTR onRotaryEncoderRotation();
void IRAM_ATTR onRotaryEncoderPress();

// State Machine Functions:
bool IRAM_ATTR flagStateMachineTick(void *timerNo); // Flag indicating readiness for state machine tick
bool IRAM_ATTR stateMachineTick();                  // Execute Machine Tick
void stateIdle();                                   // Idle State
void stateShooting1();                              // Shooting State for Orange Portal
void stateShooting2();                              // Shooting State for Blue Portal
void stateHoldItem();                               // Hold Item State

// Other Functions:
void Serial_printLogo();
void readAndIndicateBattery();

//////////                                         FUNCTION PROTOTYPES                                        //////////
////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
//////////                                                SETUP                                               //////////

void setup()
{
    // Setup Serial Communication:
    setupSerial();

// Setup Sound:
#if ENABLE_SOUND
    setupSound();
#endif

    // Setup LEDs:
    setupLEDs();

    // Setup Pins:
    setupPins();

    // Setup State Machine Timer:
    setupSMTimer();

    debugPrint("> Setup Complete. Starting State Machine @ ");
    debugPrint(SM_TICK_RATE / 1000);
    debugPrintln("ms\n//////////////////////////////////////////////");
    Serial.flush();
}

// Setup Function for Serial Communication:
bool setupSerial()
{
    // Setup Serial and print startup message:
    Serial.begin(115200);
    while (!Serial)
        ;
    Serial.println("+------------------------------------------------------------------+");
    Serial.println("|  Portal Gun V2 © 2025 by EVARATE is licensed under CC BY-NC 4.0  |");
    Serial.println("+------------------------------------------------------------------+\n");
    Serial_printLogo();

    Serial.print("Starting Portal Gun V2 on '");
    Serial.print(ARDUINO_BOARD);
    Serial.print("' @ ");
    Serial.print(F_CPU / 1000000);
    Serial.println("MHz\n");

    return true;
}

// Setup Function for LEDs:
bool setupLEDs()
{
    // Setup Main and Claw LEDs:
    debugPrint("> Setup LEDs... ");
    FastLED.addLeds<WS2812B, PIN_LED_MAIN, GRB>(leds.mainArray, LED_COUNT_MAIN);
    FastLED.addLeds<WS2812B, PIN_LED_CLAW, GRB>(leds.clawArray, LED_COUNT_CLAW);

    // Set all LEDs to the initial color:
    ColorHSV clawColor = leds.getClawColor();
    fill_solid(leds.clawArray, LED_COUNT_CLAW, CHSV(clawColor.h, clawColor.s, clawColor.v));
    FastLED.show();
    delay(10);

    debugPrintln("Done.");
    return true;
}

bool setupPins()
{
    debugPrint("> Setup Pins... ");
    // Input Buttons:
    pinMode(PIN_BUTTON_ORANGE, INPUT_PULLUP);
    pinMode(PIN_BUTTON_BLUE, INPUT_PULLUP);
    pinMode(PIN_ROTENC_CLK, INPUT_PULLUP);
    pinMode(PIN_ROTENC_DT, INPUT_PULLUP);
    pinMode(PIN_ROTENC_SW, INPUT_PULLUP);

    // Input Battery:
    pinMode(PIN_ANALOG_BAT1, INPUT);
    pinMode(PIN_ANALOG_BAT2, INPUT);
    adc1_config_width(ADC_WIDTH_BIT_10);

    // Output LEDs:
    pinMode(PIN_LED_CHARGE_R, OUTPUT);
    pinMode(PIN_LED_CHARGE_G, OUTPUT);

    // Setup Button Interrupts:
    attachInterrupt(PIN_BUTTON_ORANGE, onOrangeButtonPress, FALLING);
    attachInterrupt(PIN_BUTTON_BLUE, onBlueButtonPress, FALLING);

    // Setup Rotary Encoder:
    attachInterrupt(PIN_ROTENC_CLK, onRotaryEncoderRotation, CHANGE);
    attachInterrupt(PIN_ROTENC_DT, onRotaryEncoderRotation, CHANGE);
    attachInterrupt(PIN_ROTENC_SW, onRotaryEncoderPress, FALLING);

    debugPrintln("Done.");
    return true;
}

bool setupSMTimer()
{
    // Setup Timer for State Machine:
    if (timer.attachInterruptInterval(SM_TICK_RATE, flagStateMachineTick))
    {
        debugPrint("> Setup State Machine Timer @ ");
        debugPrint(SM_TICK_RATE);
        debugPrint("us (");
        debugPrint(1000000 / SM_TICK_RATE);
        debugPrintln("Hz)");
    }
    else
    {
        debugPrintln("> Failed to start State-Machine Timer.");
        return false;
    }
    return true;
}

#if ENABLE_SOUND
bool setupSound()
{
    // Setup Sound:
    debugPrintln("> Setup Sound... ");

    softSerial1.begin(9600);
    softSerial2.begin(9600);
    dfPlayer1.begin(softSerial1);
    dfPlayer2.begin(softSerial2);

    delay(1000);

    dfPlayer1.volume(volume_spk1);
    dfPlayer2.volume(volume_spk2);
    delay(200);

    // Play Idle Sound:
    dfPlayer1.loop(SOUND_IDLE_FILE::SOUND0_IDLE);

    // Play Activation Sound:
    dfPlayer2.play(SOUND_EFFECT_FILE::SOUND1_ACTIVATION);

    debugPrint(">   Player 1 Tracks: ");
    debugPrintln(dfPlayer1.readFileCounts());
    debugPrint(">   Player 2 Tracks: ");
    debugPrintln(dfPlayer2.readFileCounts());

    debugPrintln("> Done.");

    return true;
}
#endif

//////////                                                SETUP                                               //////////
////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
//////////                                                LOOP                                                //////////

void loop()
{
    // Run State Machine:
    if (flagStateMachineTickIsDue)
    {
        stateMachineTick();
    }
    else
    {
        delay(1);
    }
}

//////////                                                LOOP                                                //////////
////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
//////////                                        FUNCTION DEFINITIONS                                        //////////

// ISR Function for Orange Button Press:
void IRAM_ATTR onOrangeButtonPress()
{
    flagOrangePressed = true;
}

// ISR Function for Blue Button Press:
void IRAM_ATTR onBlueButtonPress()
{
    flagBluePressed = true;
}

void IRAM_ATTR onRotaryEncoderRotation()
{
    rotaryEnc.tick();
}

void IRAM_ATTR onRotaryEncoderPress()
{
    // Debounce:
    static unsigned long lastPressTime = 0;
    unsigned long currentTime = millis();
    if (currentTime - lastPressTime < 300)
    {
        return;
    }
    lastPressTime = currentTime;

    flagREpress = true;
}

// State Machine Functions:
bool IRAM_ATTR flagStateMachineTick(void *timerNo)
{
    flagStateMachineTickIsDue = true;
    return true;
}

bool IRAM_ATTR stateMachineTick()
{
    // Get rotary Encoder Position:
    rotaryEnc.tick();
    static long rotEnc_lastPosition = 0;
    long rotEnc_position = rotaryEnc.getPosition();
    if (rotEnc_position != rotEnc_lastPosition)
    {
        if (rotEnc_position > rotEnc_lastPosition)
            flagREright = true;
        else if (rotEnc_position < rotEnc_lastPosition)
            flagREleft = true;
        rotEnc_lastPosition = rotEnc_position;
        debugPrint("> Rotary Encoder: ");
        debugPrint(flagREleft ? "Left " : "Right");
        debugPrint(" (");
        debugPrint(rotEnc_position);
        debugPrintln(")");
        // TODO: Move to stateIdle() to prevent updates during other actions?
        leds.setColorProfile(rotEnc_position);
    }

    switch (sm_state)
    {
    case IDLE:
        stateIdle();
        break;
    case SHOOTING1:
        stateShooting1();
        break;
    case SHOOTING2:
        stateShooting2();
        break;
    case HOLD_ITEM:
        stateHoldItem();
        break;
    default:
        break;
    }

    // Reset Flags:
    flagStateMachineTickIsDue = false;
    flagOrangePressed = false;
    flagBluePressed = false;
    flagREleft = false;
    flagREright = false;
    flagREpress = false;

    // Read Battery:
    readAndIndicateBattery();

// Debug Interval measurement:
#if 0
    static long tickTimer = 0;
    long tickLength = micros() - tickTimer;
    tickTimer = micros();
    debugPrint("Tick Intervall: ");
    debugPrint(tickLength);
    debugPrintln("us");
#endif

    return true;
}

void stateIdle()
{
    // Check for button press:
    if (flagREpress)
        sm_state = HOLD_ITEM;
    else if (flagOrangePressed)
        sm_state = SHOOTING1;
    else if (flagBluePressed)
        sm_state = SHOOTING2;

// Update Flickering brightness:
#if ENABLE_LED_FLICKERING
    flicker.step += random(-FLICKER_STRENGTH + 1, FLICKER_STRENGTH);
    flicker.step = constrain(flicker.step, flicker.min, flicker.max);
    leds.currentBrightness = flicker.step / 255.0;
#endif

    // Update LED brightness:
    ColorHSV currentColor = leds.getPortalColor();
    fill_solid(leds.mainArray, LED_COUNT_MAIN, CHSV(currentColor.h, currentColor.s, currentColor.v * leds.currentBrightness));
    // TODO: Should claws be static color? Off entirely?
    fill_solid(leds.clawArray, LED_COUNT_CLAW, CHSV(currentColor.h, currentColor.s, currentColor.v));
    FastLED.show();
}

// Gets executed when the Orange Button is pressed. Switches Color, plays sound and returns to idle state:
void stateShooting1()
{
    static uint16_t flashTick = 0;

    if (flashTick == 0)
    {
        debugPrintln("> Shot Portal: Orange");

// Play random shooting sound:
#if ENABLE_SOUND
        long soundToPlay = random(SOUND1_ORANGE_1, SOUND1_ORANGE_4 + 1);
        debugPrint(">   Playing Sound: ");
        debugPrintln(soundToPlay);
        dfPlayer2.play(soundToPlay);
#endif
    }

    if (flashTick < FLASH_TICK_DROP)
    {
        // Full LED Brightness (Bright Flash):
        leds.currentBrightness = 1.0;
        flashTick++;
    }
    else if (flashTick == FLASH_TICK_DROP)
    {
        // Drop brightness to 0:
        leds.currentBrightness = 0.0;
        flashTick++;
    }
    else if (flashTick < NUM_FLASH_TICKS)
    {
        // Rebuild brightness:
        leds.currentBrightness += FLASH_REBUILD_SLOPE / 255.0;
        flashTick++;
    }
    else
    {
        flashTick = 0;

        // Return to IDLE:
        sm_state = IDLE;
    }

    // Update LED Color:
    leds.setPortalSlot(true);
    ColorHSV currentColor = leds.getPortalColor();
    fill_solid(leds.mainArray, LED_COUNT_MAIN, CHSV(currentColor.h, currentColor.s, currentColor.v * leds.currentBrightness));
    // TODO: Should claws be static color? Off entirely?
    ColorHSV clawColor = leds.getClawColor();
    fill_solid(leds.clawArray, LED_COUNT_CLAW, CHSV(clawColor.h, clawColor.s, clawColor.v));
    FastLED.show();
}

void stateShooting2()
{
    // Perform Flashing:
    static uint16_t flashTick = 0;
    if (flashTick == 0)
    {
        debugPrintln("> Shot Portal: Blue");

// Play random shooting sound:
#if ENABLE_SOUND
        long soundToPlay = random(SOUND1_BLUE_1, SOUND1_BLUE_4 + 1);
        debugPrint(">   Playing Sound: ");
        debugPrintln(soundToPlay);
        dfPlayer2.play(soundToPlay);
#endif
    }

    if (flashTick < FLASH_TICK_DROP)
    {
        // Full LED Brightness (Bright Flash):
        leds.currentBrightness = 1.0;
        flashTick++;
    }
    else if (flashTick == FLASH_TICK_DROP)
    {
        // Drop brightness to 0:
        leds.currentBrightness = 0.0;
        flashTick++;
    }
    else if (flashTick < NUM_FLASH_TICKS)
    {
        // Rebuild brightness:
        leds.currentBrightness += FLASH_REBUILD_SLOPE / 255.0;
        flashTick++;
    }
    else
    {
        flashTick = 0;

        // Return to IDLE:
        sm_state = IDLE;
    }

    // Update LED Color:
    leds.setPortalSlot(false);
    ColorHSV currentColor = leds.getPortalColor();
    fill_solid(leds.mainArray, LED_COUNT_MAIN, CHSV(currentColor.h, currentColor.s, currentColor.v * leds.currentBrightness));
    ColorHSV clawColor = leds.getClawColor();
    fill_solid(leds.clawArray, LED_COUNT_CLAW, CHSV(clawColor.h, clawColor.s, clawColor.v));
    FastLED.show();
}

void stateHoldItem()
{
    static bool isFirstTick = true;
    if (isFirstTick)
    {
        debugPrintln("> Holding Item");
#if ENABLE_SOUND
        dfPlayer2.play(SOUND_EFFECT_FILE::SOUND1_USE_ITEM_START);
        // TODO Adjust transition timing
        delay(550);
        // loop() alone was just playing the previous track again - this switches the track, then loops it
        dfPlayer2.play(SOUND_EFFECT_FILE::SOUND1_USE_ITEM_LOOP);
        delay(200);
        dfPlayer2.loop(SOUND_EFFECT_FILE::SOUND1_USE_ITEM_LOOP);
#endif
        isFirstTick = false;
    }

// TODO: Animate LEDs w/ "pulsing" lime color, copy idle flicker for main array
// Update Flickering brightness:
#if ENABLE_LED_FLICKERING
    flicker.step += random(-FLICKER_STRENGTH + 1, FLICKER_STRENGTH);
    flicker.step = constrain(flicker.step, flicker.min, flicker.max);
    leds.currentBrightness = flicker.step / 255.0;
#endif

    // Update LED brightness:
    ColorHSV currentColor = leds.getPortalColor();
    fill_solid(leds.mainArray, LED_COUNT_MAIN, CHSV(currentColor.h, currentColor.s, currentColor.v * leds.currentBrightness));
    // TODO: Should claws be static color? Off entirely?
    ColorHSV clawColor = leds.getClawColor();
    fill_solid(leds.clawArray, LED_COUNT_CLAW, CHSV(clawColor.h, clawColor.s, clawColor.v));
    FastLED.show();

    // Release when rotary encoder is pressed again:
    if (flagREpress)
    {
        debugPrintln("> Released Item");
#if ENABLE_SOUND
        dfPlayer2.play(SOUND_EFFECT_FILE::SOUND1_USE_ITEM_STOP);
#endif
        sm_state = IDLE;
        isFirstTick = true;
    }
}

// Function for printing the Portal Gun Logo:
void Serial_printLogo()
{
    // Taken from https://emojicombos.com/portal-ascii-art
    static const char logo[] =
        "⠀⠀⠀⠀⢀⣠⣤⣤⣴⡶⣶⢶⣶⣶⣶⣶⣦⣤⣄⡀\n"
        "⠀⠀⢠⡾⠿⣭⢳⣍⢶⡹⢎⡗⡞⣬⢓⠭⣹⡿⣿⣿⣿⡶⣄⡀\n"
        "⠀⠀⣿⢏⡻⢴⠳⣜⡲⣙⠞⡼⡱⢎⡭⢚⡥⣚⠱⢦⡙⡟⣯⣽⢦⣄\n"
        "⠀⢸⡿⣜⢣⡟⡻⣄⢻⡘⢿⣠⠻⡜⣠⠟⣠⢃⡟⣄⢛⠣⡜⢻⢿⣼⣧⣄⠀⠀⠀⠀⠀⠀⣀⣀⣄⣀\n"
        "⠀⠘⣿⣜⣣⠽⡱⢎⡣⡝⢦⡱⢣⢝⡰⡹⢄⡳⣸⡾⢞⠷⣮⣓⣮⣿⣿⡿⠀⢀⣠⡶⠞⠛⠉⠁⠉⠙⢷⡄\n"
        "⠀⠀⢻⣶⣩⢞⡵⣋⠶⡙⣆⠳⣍⠖⣱⠑⡮⢜⡱⢯⣬⢢⣽⣿⣿⣿⣿⣿⠚⠉⠁⠀⠀⠀⠀⠀⠀⠀⣬⣿⣤⣀⠀⠀⠀⢀⣼⣦⣄⣀\n"
        "⠀⠀⠀⠹⣶⣋⡞⣥⢫⡕⣎⠳⣬⠙⣆⠛⡴⢉⠖⣩⢚⣿⣿⣿⣿⣿⣿⣿⣿⣶⣤⣀⡀⠀⠀⠀⠀⠀⣽⣼⣿⣸⣧⣶⠾⠟⠋⠛⠻⠿⢿⣷⣶⣤⣄⡀⠀⣠⣤⡀\n"
        "⠀⠀⠀⠀⠉⠷⣝⢦⠳⣜⢬⠳⣌⡛⣌⠳⡘⣌⠚⣤⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣷⣦⣠⣶⣾⣿⣿⣿⣿⣅⡀⠀⠀⠀⠀⠀⠀⠀⠀⠈⠉⠙⠛⠿⠿⣿⣷⡀\n"
        "⠀⠀⠀⠀⠀⠀⠈⠻⣗⣜⣺⡷⣿⣿⣬⢧⣱⣢⣽⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣇⡀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠈⢿⣷\n"
        "⠀⠀⠀⠀⠀⠀⠀⠀⠈⠙⠛⠷⣭⠿⣟⡿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣧⣀⡀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⣻⡧\n"
        "⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠈⠙⠶⣏⠛⠿⣿⣿⡿⣿⣿⣿⣿⣿⣿⣿⣿⡿⣿⠻⢿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣷⣦⣴⡀⠀⠀⠀⠀⠀⠀⠀⠀⠉⠁\n"
        "⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠈⠻⢦⣄⠀⠀⠀⠙⣻⣿⣿⡿⠿⣍⡳⢥⡛⡴⢂⡛⠿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⠆\n"
        "⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠈⢻⣄⠀⠀⠀⣿⣿⣯⡗⡶⣙⠧⣎⢣⡕⢮⡑⢆⡙⢿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⣿⡿\n"
        "⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠿⣆⠀⠀⠙⢿⣿⣯⠷⣭⢳⡬⢳⡌⢧⡚⣤⢋⢆⠻⣿⣿⣿⣿⣿⣿⣿⣿⣿⡿⠯⢷⣦⣀⡀\n"
        "⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠙⣧⠀⠀⠀⠉⠻⢿⣽⣷⣿⣷⣾⡥⣛⠴⣋⣌⠣⠽⣿⣿⣿⣿⣿⣿⣿⡿⠁⠀⠀⠈⠙⠻⢶⣾⣦⡄\n"
        "⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠹⣧⠀⠀⠀⢠⡖⣻⣿⣿⣿⣿⣷⢫⣞⡱⢎⡝⢦⡙⢿⣿⣿⣿⣿⡏⠀⠀⠀⠀⠀⠀⠀⠀⠉⠟⣿⣧\n"
        "⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠙⠶⢦⡴⠿⠻⠿⣥⢿⡄⠈⠉⠛⠾⠽⠾⣼⣧⣞⣥⣫⣝⣿⣿⡇⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠉\n"
        "⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⢸⣷⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠉⠉⠀⠉⠁\n"
        "⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠐⢻⡄\n"
        "⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠻⣿⣦⣄\n"
        "⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠙⢻⣷⣴⢠\n"
        "⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠉⠻⣷⣔⡀\n"
        "⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠙⢿⣦⡀⢀⣀⣀⣤⣦\n"
        "⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠻⢿⠿⠿⠛⠛⠉⠁\n\n";
    Serial.println(logo);
}

// TODO: Either reduce to one battery, or allow for any number of batteries
void readAndIndicateBattery()
{
    static uint16_t loopsSkipped = 0;
    if (++loopsSkipped >= BAT_READING_SKIP)
    {
        loopsSkipped = 0;

        // Subtract old reading from sum:
        battery1.sumReadings -= battery1.allReadings[battery1.readingIndex];
        battery2.sumReadings -= battery2.allReadings[battery2.readingIndex];

        // Read new value:
        battery1.allReadings[battery1.readingIndex] = analogRead(PIN_ANALOG_BAT1);
        battery2.allReadings[battery2.readingIndex] = analogRead(PIN_ANALOG_BAT2);

        // Add new value to sum:
        battery1.sumReadings += battery1.allReadings[battery1.readingIndex];
        battery2.sumReadings += battery2.allReadings[battery2.readingIndex];

        // Increment reading index:
        battery1.readingIndex++;
        battery2.readingIndex++;

        // Wrap index back to 0:
        if (battery1.readingIndex >= 20)
            battery1.readingIndex = 0;
        if (battery2.readingIndex >= 20)
            battery2.readingIndex = 0;

        // Calculate average:
        battery1.averageReading = battery1.sumReadings / 20;
        battery2.averageReading = battery2.sumReadings / 20;

        // Calculate percentage:
        battery1.percentage = map(battery1.averageReading, BAT_ADC_MIN, BAT_ADC_MAX, 0, 100);
        battery2.percentage = map(battery2.averageReading, BAT_ADC_MIN, BAT_ADC_MAX, 0, 100);

        // Check if batteries differ by more than  5%:
        if (abs(battery1.averageReading - battery2.averageReading) > 18)
        {
            // Blink charge LED red:
            static bool ledState = false;
            if (ledState)
            {
                digitalWrite(PIN_LED_CHARGE_R, HIGH);
                digitalWrite(PIN_LED_CHARGE_G, LOW);
            }
            else
            {
                digitalWrite(PIN_LED_CHARGE_R, LOW);
                digitalWrite(PIN_LED_CHARGE_G, LOW);

                // Print warning:
                debugPrint("> Warning: Batteries differ by more than 5%: ");
                debugPrint(battery1.averageReading);
                debugPrint(" vs ");
                debugPrint(battery2.averageReading);
                debugPrintln(" (5% = 18)");
            }
        }

        // If lowest battery is above BAT_FULL, set charge LED to green:
        if (battery1.averageReading > BAT_FULL || battery2.averageReading > BAT_FULL)
        {
            digitalWrite(PIN_LED_CHARGE_R, LOW);
            digitalWrite(PIN_LED_CHARGE_G, HIGH);
        }
        // If both batteries are above BAT_LOW, set charge LED to orange:
        else if (battery1.averageReading > BAT_LOW && battery2.averageReading > BAT_LOW)
        {
            digitalWrite(PIN_LED_CHARGE_R, HIGH);
            digitalWrite(PIN_LED_CHARGE_G, HIGH);
        }
        // If either battery is below BAT_LOW, set charge LED to red:
        else
        {
            digitalWrite(PIN_LED_CHARGE_R, HIGH);
            digitalWrite(PIN_LED_CHARGE_G, LOW);
        }
    }
}

//////////                                        FUNCTION DEFINITIONS                                        //////////
////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
