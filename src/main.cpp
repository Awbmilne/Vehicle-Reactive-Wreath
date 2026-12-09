#include <Arduino.h>
#include <Bounce2.h>
#include <FastLED.h>
// #include <boost/preprocessor/repetition/enum.hpp>

#define LEDS_OUTPUT 6
#define STRING_LENGTH 100
#define LEDS_TYPE WS2811
#define TURN_SIGNAL_ANIMATION_TIME 200 // Animation time in milliseconds
#define TURN_SIGNAL_CYCLE_TIMEOUT 750 // Timeout for turn signal cycling in milliseconds
#define SIGNAL_DEBOUNCE_INTERVAL 25 // Debounce interval for light signals in milliseconds
#define BOOT_ANIMATION_TIME 4000 // Boot animation time in milliseconds

#define BRAKE_COLOR CRGB::Red
#define REVERSE_COLOR CRGB::White
#define REAR_DRL_COLOR CRGB(0x7F, 0x00, 0x00) // Half Red for DRL
#define FRONT_DRL_COLOR CRGB::FairyLight
// #define FRONT_PARKING_COLOR CRGB::FairyLight
#define REAR_TURN_SIGNAL_COLOR CRGB::Orange
#define BOOT_ANIMATION_COLOR CRGB::FairyLight

#define pass (void)0
#define BERNOULLI(p) random(10000) < (p * 10000.0)


bool booting = true;
CRGB rearLights[STRING_LENGTH];
CRGB frontLights[STRING_LENGTH];


struct SignalState{
  // Directioning enum for turn signals
  enum StateDirection {
    On,
    Off,
    None
  };

  // Enum for light signals
  enum Signal {
    LeftTurn,
    RightTurn,
    Brake,
    Reverse,
    DRL,
    Parking
  };

  // Bounce objects for each light signal
  Bounce leftTurn = Bounce(LeftTurn, SIGNAL_DEBOUNCE_INTERVAL);
  Bounce rightTurn = Bounce(RightTurn, SIGNAL_DEBOUNCE_INTERVAL);
  Bounce brake = Bounce(Brake, SIGNAL_DEBOUNCE_INTERVAL);
  Bounce reverse = Bounce(Reverse, SIGNAL_DEBOUNCE_INTERVAL);
  Bounce drl = Bounce(DRL, SIGNAL_DEBOUNCE_INTERVAL);
  Bounce parking = Bounce(Parking, SIGNAL_DEBOUNCE_INTERVAL);
 
  // State struct for turn signals
  struct SignalSet {
    bool enabled = false;
    int transitionDirection = None;
    unsigned long transitionStart = 0;
    const unsigned long transitionTime = TURN_SIGNAL_ANIMATION_TIME; 
    const unsigned long timeout = TURN_SIGNAL_CYCLE_TIMEOUT;
  }leftState, rightState;

  // Update all Bounce objects
  void update() {
    leftTurn.update();
    rightTurn.update();
    brake.update();
    reverse.update();
    drl.update();
    parking.update();
  }
} signalState;


// Function to handle turn signal animation
void handleTurnSignal(Bounce& turnSignal,  SignalState::SignalSet& turnState, const char* signalName, CRGB (&ledSet)[]) {
  // Handle timed out of active signal
  if (turnSignal.currentDuration() >= turnState.timeout) {
    turnState.transitionDirection = SignalState::None;
    Serial.print(signalName);
    Serial.println(" Cancelled");
    return;
  }
  // Handle turn signal state change
  if (turnSignal.changed()){
    // Store signal activation state
    if (!turnState.enabled) {
      Serial.print(signalName);
      Serial.println(" Activated");
    }
    turnState.enabled = true;
    // Store the transition start time and direction
    if (turnSignal.read()) {
      turnState.transitionDirection = SignalState::On;
      turnState.transitionStart = millis();
    }
    else {
      turnState.transitionDirection = SignalState::Off;
      turnState.transitionStart = millis();
    }
  }
  // Handle animation for transitions
  if (turnState.transitionDirection != SignalState::None) {
    // Check if the transition time has elapsed
    if (millis() - turnState.transitionStart >= turnState.transitionTime) {
      turnState.transitionDirection = SignalState::None;
    }
    // Handle on transition animation
    if (turnState.transitionDirection == SignalState::On) {
      float transitionProportion = (millis() - turnState.transitionStart) / (float)turnState.transitionTime;
      // TODO: SET LIGHTS ON BY PROPORTION OF TRANSITION
      return;
    }
    // Handle off transition animation
    if (turnState.transitionDirection == SignalState::Off) {
      float transitionProportion = 1.0 - (millis() - turnState.transitionStart) / (float)turnState.transitionTime;
      // TODO: SET LIGHTS OFF BY PROPORTION OF TRANSITION
      return;
    }
  }
  // Handle static signal state
  if (turnState.enabled && turnSignal.read()){
    for (int i = 0; i < STRING_LENGTH/2; i++){
      ledSet[i] = REAR_TURN_SIGNAL_COLOR;
    }
  }
}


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

  // Solid lights for DRL and Parking
  if (signalState.drl.read() || signalState.parking.read()) {
    for (int i = 0; i < STRING_LENGTH; i++) {
      frontLights[i] = FRONT_DRL_COLOR;
    }
  } 
  
  // Else lights are off
  else {
    for (int i = 0; i < STRING_LENGTH; i++) {
      frontLights[i] = CRGB::Black;
    }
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

  // Handle turn signals with animation
  handleTurnSignal(signalState.leftTurn, signalState.leftState, "Left Signal", leftRange);
  handleTurnSignal(signalState.rightTurn, signalState.rightState, "Right Signal", rightRange);

  // Handle brake lights
  if (signalState.brake.read()) {
    for (int i = 0; i < STRING_LENGTH/2; i++) {
      if (!signalState.leftState.enabled) {
        rearLights[leftRange[i]] = BRAKE_COLOR;
      }
      if (!signalState.rightState.enabled) {
        rearLights[rightRange[i]] = BRAKE_COLOR;
      }
    }
  }

  // Handle reverse lights
  if (signalState.reverse.read()) {
    for (int i = 0; i < STRING_LENGTH; i++) {
      rearLights[i] = REVERSE_COLOR;
    }
  }
}


/* ###### Setup Function ###### */
void setup() {
  Serial.begin(115200);
  
  // Configure the RGB LED strings
  FastLED.addLeds<WS2811, LEDS_OUTPUT>(rearLights, STRING_LENGTH);
  FastLED.addLeds<WS2811, LEDS_OUTPUT>(frontLights, STRING_LENGTH);
  
  
  Serial.println("Jeep wreath controller ready");
}
/* ###### End of Setup Function ###### */


/* ###### Main Loop ###### */
void loop() {
  // Update the state of all light signals
  signalState.update();

  handleRearLights();
  handleFrontLights();

  booting = false;
  FastLED.show();
}
/* ###### End of Main Loop ###### */
