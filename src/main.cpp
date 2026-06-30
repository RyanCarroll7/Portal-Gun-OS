/*
  Portal Gun V2 © 2025 by EVARATE is licensed under CC BY-NC 4.0
  https://creativecommons.org/licenses/by-nc/4.0/

  Modifications © 2026 Ryan Carroll.
  This is a modified fork of the original work; changes have been made.
  Licensed under CC BY-NC 4.0 (same terms as the original).
*/

// Includes:
#define ARDUINOJSON_ENABLE_COMMENTS 1

#include <Arduino.h>
#include <FastLED.h>
#include <ESP32TimerInterrupt.h>
#include <SoftwareSerial.h>
#include <DFRobotDFPlayerMini.h>
#include <RotaryEncoder.h>
#include <driver/adc.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <vector>
#include "configuration.h"
#include "portal_gun.h"

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
//////////                                           INITIALIZATION                                           //////////

// Load color profiles from onboard storage. If no valid profiles are found, use a default Blue/Orange profile
std::vector<PortalGun::ColorProfile> loadColorProfiles()
{
    std::vector<PortalGun::ColorProfile> profiles;
    LittleFS.begin();
    File file = LittleFS.open("/color_profiles.jsonc", "r");
    LittleFS.end();
    if (file)
    {
        JsonDocument doc;
        DeserializationError error = deserializeJson(doc, file);
        file.close();
        if (!error)
        {
            JsonArray arr = doc.as<JsonArray>();
            profiles.reserve(arr.size());
            for (JsonObject profile : arr)
            {
                PortalGun::ColorProfile colorProfile;
                JsonArray primary = profile["primary"];
                JsonArray secondary = profile["secondary"];
                colorProfile.primaryColor = CRGB(primary[0], primary[1], primary[2]);
                colorProfile.secondaryColor = CRGB(secondary[0], secondary[1], secondary[2]);
                profiles.push_back(colorProfile);
            }
            debugPrint("> Loaded ");
            debugPrint(profiles.size());
            debugPrintln(" color profiles.");
        }
        else
        {
            debugPrintln("> Failed to parse color_profiles.jsonc");
        }
    }
    else
    {
        debugPrintln("> Failed to open 'color_profiles.jsonc'");
    }

    if (profiles.empty())
    {
        // When no profiles exist, use Blue and Orange (default)
        debugPrintln(">   No valid color profiles found, using default.");
        PortalGun::ColorProfile defaultProfile = {CRGB(0, 149, 255), CRGB(255, 55, 0)};
        profiles.push_back(defaultProfile);
    }
    return profiles;
}

// PortalGun instance drives logical state
PortalGun portalGun(loadColorProfiles());

// LED buffers:
CRGB mainLedArray[LED_COUNT_MAIN];
CRGB clawLedArray[LED_COUNT_CLAW];

// Sound devices and data:
#if ENABLE_SOUND
SoftwareSerial softSerial1(PIN_SPEAKER1_RX, PIN_SPEAKER1_TX);
SoftwareSerial softSerial2(PIN_SPEAKER2_RX, PIN_SPEAKER2_TX);
DFRobotDFPlayerMini dfPlayer1; // Idle-Hum      (5W)
DFRobotDFPlayerMini dfPlayer2; // Sound-Effects (3W)
uint8_t volume_spk1 = VOLUME_PLAYER1;
uint8_t volume_spk2 = VOLUME_PLAYER2;
#endif

// Soundfiles for Speaker 1
enum SOUND_IDLE
{
    IDLE_HUM = 1
};

// Sound effects for Speaker 2
enum SOUND_EFFECT
{
    SECONDARY_FIRE_1 = 1,
    SECONDARY_FIRE_2 = 2,
    SECONDARY_FIRE_3 = 3,
    SECONDARY_FIRE_4 = 4,
    PRIMARY_FIRE_1 = 5,
    PRIMARY_FIRE_2 = 6,
    PRIMARY_FIRE_3 = 7,
    PRIMARY_FIRE_4 = 8,
    VOLUME_1 = 9,
    VOLUME_2 = 10,
    HUE = 11,
    SATURATION = 12,
    BRIGHTNESS = 13,
    CONFIRM = 14,
    ERROR = 15,
    CLICK = 16,
    ACTIVATION = 17,
    LOW_BATTERY = 18,
    HOLD_ITEM_START = 19,
    HOLD_ITEM_LOOP = 20,
    HOLD_ITEM_STOP = 21
};

// Battery Data:
struct BatteryData
{
    uint16_t allReadings[20];
    uint8_t readingIndex = 0;
    uint16_t currentReading = 0;
    uint16_t sumReadings = 0;
    uint16_t averageReading = 0;
    float percentage = 0.0;
};
BatteryData battery1;
BatteryData battery2;

// Rotary Encoder:
RotaryEncoder rotaryEnc(PIN_ROTENC_DT, PIN_ROTENC_CLK, RotaryEncoder::LatchMode::FOUR3);

// Variables and Flags:
volatile bool flagStateMachineTickIsDue = false;
volatile bool flagPrimaryPressed = false;
volatile bool flagSecondaryPressed = false;
volatile bool flagRotEncPressed = false;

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
void IRAM_ATTR onPrimaryButtonPress();
void IRAM_ATTR onSecondaryButtonPress();
void IRAM_ATTR onRotaryEncoderRotation();
void IRAM_ATTR onRotaryEncoderPress();

// State Machine Functions:
bool IRAM_ATTR flagStateMachineTick(void *timerNo); // Flag indicating readiness for state machine tick
bool IRAM_ATTR stateMachineTick();                  // Execute Machine Tick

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
    FastLED.addLeds<WS2812B, PIN_LED_MAIN, GRB>(mainLedArray, LED_COUNT_MAIN);
    FastLED.addLeds<WS2812B, PIN_LED_CLAW, GRB>(clawLedArray, LED_COUNT_CLAW);

    // Set all LEDs to the initial color:
    fill_solid(clawLedArray, LED_COUNT_CLAW, portalGun.getClawColor());
    FastLED.show();

    debugPrintln("Done.");
    return true;
}

bool setupPins()
{
    debugPrint("> Setup Pins... ");
    // Input Buttons:
    pinMode(PIN_BUTTON_PRIMARY, INPUT_PULLUP);
    pinMode(PIN_BUTTON_SECONDARY, INPUT_PULLUP);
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
    attachInterrupt(PIN_BUTTON_PRIMARY, onPrimaryButtonPress, FALLING);
    attachInterrupt(PIN_BUTTON_SECONDARY, onSecondaryButtonPress, FALLING);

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
    delay(200);
    dfPlayer2.volume(volume_spk2);
    delay(200);

    // Play Idle Sound:
    dfPlayer1.loop(SOUND_IDLE::IDLE_HUM);

    // Play Activation Sound:
    dfPlayer2.play(SOUND_EFFECT::ACTIVATION);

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

// ISR Function for Primary Button Press:
void IRAM_ATTR onPrimaryButtonPress()
{
    flagPrimaryPressed = true;
}

// ISR Function for Secondary Button Press:
void IRAM_ATTR onSecondaryButtonPress()
{
    flagSecondaryPressed = true;
}

// ISR Function for Rotary Encoder Rotation:
void IRAM_ATTR onRotaryEncoderRotation()
{
    rotaryEnc.tick();
}

// ISR Function for Rotary Encoder Press:
void IRAM_ATTR onRotaryEncoderPress()
{
    static unsigned long lastPressTime = 0;
    unsigned long currentTime = millis();
    // Debounce (reject presses under 300ms apart):
    if (currentTime - lastPressTime >= 300)
    {
        lastPressTime = currentTime;
        flagRotEncPressed = true;
    }
}

// State Machine Functions:
bool IRAM_ATTR flagStateMachineTick(void *timerNo)
{
    flagStateMachineTickIsDue = true;
    return true;
}

bool IRAM_ATTR stateMachineTick()
{
    // Feed rotary encoder rotation to the brain as profile cycling:
    rotaryEnc.tick();
    static long rotEnc_lastPosition = 0;
    long rotEnc_position = rotaryEnc.getPosition();
    if (rotEnc_position != rotEnc_lastPosition)
    {
        portalGun.cycleProfile(rotEnc_position - rotEnc_lastPosition);
        debugPrint("> Rotary Encoder: ");
        debugPrint(rotEnc_position > rotEnc_lastPosition ? "Right" : "Left ");
        debugPrint(" (");
        debugPrint(rotEnc_position);
        debugPrintln(")");
        rotEnc_lastPosition = rotEnc_position;
    }

    // Pass input to PortalGun:
    if (flagPrimaryPressed)
        portalGun.shootPrimary();
    else if (flagSecondaryPressed)
        portalGun.shootSecondary();
    else if (flagRotEncPressed)
        portalGun.toggleHold();

    // Advance the PortalGun state machine:
    portalGun.tick();

    // Retrieve and display resulting color:
    fill_solid(mainLedArray, LED_COUNT_MAIN, portalGun.getPortalColor());
    fill_solid(clawLedArray, LED_COUNT_CLAW, portalGun.getClawColor());
    FastLED.setBrightness(portalGun.getBrightness());
    FastLED.show();

    // Retrieve and play resulting sound:
    switch (portalGun.consumeSound())
    {
    case PortalGun::Sound::ShootPrimary:
        debugPrintln("> Shot Portal: Primary");
#if ENABLE_SOUND
        {
            long soundToPlay = random(PRIMARY_FIRE_1, PRIMARY_FIRE_4 + 1);
            debugPrint(">   Playing Sound: ");
            debugPrintln(soundToPlay);
            dfPlayer2.play(soundToPlay);
        }
#endif
        break;
    case PortalGun::Sound::ShootSecondary:
        debugPrintln("> Shot Portal: Secondary");
#if ENABLE_SOUND
        {
            long soundToPlay = random(SECONDARY_FIRE_1, SECONDARY_FIRE_4 + 1);
            debugPrint(">   Playing Sound: ");
            debugPrintln(soundToPlay);
            dfPlayer2.play(soundToPlay);
        }
#endif
        break;
    case PortalGun::Sound::HoldStart:
        debugPrintln("> Holding Item");
#if ENABLE_SOUND
        dfPlayer2.play(SOUND_EFFECT::HOLD_ITEM_START);
        // TODO: Adjust transition timing
        delay(550);
        // loop() alone was just playing the previous track again - this switches the track, then loops it
        dfPlayer2.play(SOUND_EFFECT::HOLD_ITEM_LOOP);
        delay(200);
        dfPlayer2.loop(SOUND_EFFECT::HOLD_ITEM_LOOP);
#endif
        break;
    case PortalGun::Sound::HoldStop:
        debugPrintln("> Released Item");
#if ENABLE_SOUND
        dfPlayer2.play(SOUND_EFFECT::HOLD_ITEM_STOP);
#endif
        break;
    default:
        break;
    }

    // Reset Flags:
    flagStateMachineTickIsDue = false;
    flagSecondaryPressed = false;
    flagPrimaryPressed = false;
    flagRotEncPressed = false;

    // Read Battery:
    readAndIndicateBattery();

    return true;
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
