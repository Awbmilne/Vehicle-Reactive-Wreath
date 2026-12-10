#include <Arduino.h>
#include <Bounce2.h>
#include <FastLED.h>

#define STRING_LENGTH 100
#define LEDS_TYPE WS2811
#define FRONT_LEDS_SIGNAL 11 // Signal pin for the Front light string
#define REAR_LEDS_SIGNAL 12 // Signal pin for the Rear light string
#define LEFT_INPUT_PIN 2 // Input pin for left turn signal / brake
#define RIGHT_INPUT_PIN 3 // Input pin for right turn signal / brake
#define REVERSE_INPUT_PIN 4 // Input pin for the reverse signal
#define DRL_INPUT_PIN 5 // Input for the DRL / Parking Lights

#define SIGNAL_DEBOUNCE_INTERVAL 25 // Debounce interval for light signals in milliseconds
#define BOOT_ANIMATION_TIME 4000 // Boot animation time in milliseconds

#define REAR_TURN_SIGNAL_COLOR CRGB::Red
#define REVERSE_COLOR CRGB::White
#define FRONT_DRL_COLOR CRGB::FairyLight
#define REAR_DRL_COLOR CRGB(0x7F, 0x00, 0x00) // Half Red for DRL
#define BOOT_ANIMATION_COLOR CRGB::FairyLight

#ifdef DEBUG_BUILD
  #define DEBUG_SERIAL(x) Serial.print(x);
  #define DEBUG_SERIALLN(x) Serial.println(x);
#else
  #define DEBUG_SERIAL(x) ((void)0);
  #define DEBUG_SERIALLN(x) ((void)0);
#endif
#define BERNOULLI(p) random(10000) < (p * 10000.0)

class PullupBounce : public Bounce{
  public:
    PullupBounce(int pin, int mode, int interval){
      pinMode(pin, mode);
      attach(pin, interval);
    }
    bool read(){
      return !this->Bounce::read();
    }
    bool fell(){
      return !this->Bounce::rose();
    }
    bool rose(){
      return !this->Bounce::fell();
    }
};

bool booting = true;
CRGB rearLights[STRING_LENGTH];
CRGB frontLights[STRING_LENGTH];

struct SignalState{
  SignalState(){
    pinMode(LEFT_INPUT_PIN, INPUT_PULLUP);
    pinMode(RIGHT_INPUT_PIN, INPUT_PULLUP);
    pinMode(REVERSE_INPUT_PIN, INPUT_PULLUP);
    pinMode(DRL_INPUT_PIN, INPUT_PULLUP);
  }
  // Enum for light signals
  enum Signal {
    LeftTurn,
    RightTurn,
    Reverse,
    DRL,
  };

  // Bounce objects for each light signal
  PullupBounce leftTurn = PullupBounce(LEFT_INPUT_PIN, INPUT_PULLUP, SIGNAL_DEBOUNCE_INTERVAL);
  PullupBounce rightTurn = PullupBounce(RIGHT_INPUT_PIN, INPUT_PULLUP, SIGNAL_DEBOUNCE_INTERVAL);
  PullupBounce reverse = PullupBounce(REVERSE_INPUT_PIN, INPUT_PULLUP, SIGNAL_DEBOUNCE_INTERVAL);
  PullupBounce drl = PullupBounce(DRL_INPUT_PIN, INPUT_PULLUP, SIGNAL_DEBOUNCE_INTERVAL);
  
  //LATER: Determine if Jeep JL 7 pin has trailer brakes signaling. Incorporate into lighting logic.

  // Update all Bounce objects
  void update() {
    leftTurn.update();
    rightTurn.update();
    reverse.update();
    drl.update();
  }
} signalState;


void handleFrontLights() {
  // Handle boot animation (Sparkle effect fading into full brightness)
  static unsigned long boot_start = 0;
  static unsigned long boot_last_update = 0;
  if (booting) boot_start = millis();
  if ((millis() - boot_start < BOOT_ANIMATION_TIME)) {
    if (millis() - boot_last_update >= 100) { // Refresh every 100ms
      boot_last_update = millis();
      float proportion = (millis() - boot_start) / (float)BOOT_ANIMATION_TIME;
      for (int i = 0; i < STRING_LENGTH; i++) {
        frontLights[i] = BERNOULLI(proportion) ? FRONT_DRL_COLOR : CRGB::Black;
      }
    }
    return;
  }

  // Handle front DRL Lights
  for (int i = 0; i < STRING_LENGTH; i++) {
    frontLights[i] = signalState.drl.read() ? FRONT_DRL_COLOR : CRGB::Black;
  }
}


void handleRearLights() {
  // Handle boot animation (Sparkle effect fading into full brightness)
  static unsigned long boot_start = 0;
  static unsigned long boot_last_update = 0;
  if (booting) boot_start = millis();
  if ((millis() - boot_start < BOOT_ANIMATION_TIME)) {
    if (millis() - boot_last_update >= 100) { // Refresh every 100ms
      boot_last_update = millis();
      float proportion = (millis() - boot_start) / (float)BOOT_ANIMATION_TIME;
      for (int i = 0; i < STRING_LENGTH; i++) {
        rearLights[i] = BERNOULLI(proportion) ? BOOT_ANIMATION_COLOR : CRGB::Black;
      }
    }
    return;
  }

  // Create ranges for left and right halves of the LED string
  // #define ORDER(z, n, data) n
  // constexpr int leftRange[] = {BOOST_PP_ENUM(STRING_LENGTH/2, ORDER, NULL)};
  // constexpr int rightRange[] = {BOOST_PP_ENUM(STRING_LENGTH/2, ORDER, NULL)};
  constexpr int leftRange[] =  {00,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49};
  constexpr int rightRange[] = {50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95, 96, 97, 98 ,99};

  // Handle DRL lights
  for (int i = 0; i < STRING_LENGTH; i++){
    rearLights[i] = signalState.drl.read() ? REAR_DRL_COLOR : CRGB::Black;
  }

  // Handle turn and brake lights
  if (signalState.leftTurn.read()){
    for (int i = 0; i < STRING_LENGTH/2; i++){
      rearLights[leftRange[i]] = REAR_TURN_SIGNAL_COLOR;
    }
  }
  if (signalState.rightTurn.read()){
    for (int i = 0; i < STRING_LENGTH/2; i++){
      rearLights[rightRange[i]] = REAR_TURN_SIGNAL_COLOR;
    }
  }

  // Handle reverse lights
  if (signalState.reverse.read()) {
    for (int i = 0; i < STRING_LENGTH; i++) {
      rearLights[i] = REVERSE_COLOR;
    }
  }
}


void setup() {
  #if DEBUG_BUILD
  Serial.begin(115200);
  #endif
  
  // Configure the RGB LED strings
  FastLED.addLeds<WS2811, FRONT_LEDS_SIGNAL>(frontLights, STRING_LENGTH);
  FastLED.addLeds<WS2811, REAR_LEDS_SIGNAL>(rearLights, STRING_LENGTH);

  // signalState.leftTurn.pinMode(LEFT_INPUT_PIN, INPUT_PULLUP);

  DEBUG_SERIALLN("Jeep wreath controller ready");
}


void loop() {
  // Update the state of all light signals
  signalState.update();

  handleFrontLights();
  handleRearLights();

  // Serial Log light state changes
  if (signalState.leftTurn.changed()){
    DEBUG_SERIAL("Left Turn Signal ");
    DEBUG_SERIALLN(signalState.leftTurn.read() ? "Active" : "Inactive");
  }
  if (signalState.rightTurn.changed()){
    DEBUG_SERIAL("Right Turn Signal ");
    DEBUG_SERIALLN(signalState.rightTurn.read() ? "Active" : "Inactive");
  }
  if (signalState.reverse.changed()){
    DEBUG_SERIAL("Reverse Lights ");
    DEBUG_SERIALLN(signalState.reverse.read() ? "Active" : "Inactive");
  }
  if (signalState.drl.changed()){
    DEBUG_SERIAL("DRL Lights ");
    DEBUG_SERIALLN(signalState.drl.read() ? "Active" : "Inactive");
  }

  booting = false;
  FastLED.show();
}
