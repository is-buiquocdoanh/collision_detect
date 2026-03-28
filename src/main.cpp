#include <Arduino.h>

// Pin definitions (from your message)
#define RELAY_PIN 14
#define FRONT_BUMPER 18
#define REAR_BUMPER 19

// Configuration
const unsigned long DEBOUNCE_MS = 50;    // debounce window for bumpers
const unsigned long RELAY_ON_MS = 3000;  // relay active time in ms (3 seconds)

// State
int lastFrontState = LOW;
int lastRearState = LOW;
bool frontProcessed = false; // becomes true after we handle a rising event until it goes low again
bool rearProcessed = false;
unsigned long lastFrontChange = 0;
unsigned long lastRearChange = 0;
unsigned long relayEndTime = 0;
bool relayActive = false;

// Message helper: send a simple text message identifying which bumper triggered
// Assumption: Jetson is connected to the ESP32 USB serial (Serial) and will read
// incoming lines like: COLLISION:FRONT or COLLISION:REAR
void sendBumperMessage(const char* which) {
  // Main serial (USB) used for both debug and Jetson comms. If you use a UART
  // to Jetson, switch to Serial1 and configure pins appropriately.
  Serial.print("COLLISION:");
  Serial.println(which);
}

// The relay module is wired so that the coil/input is active LOW:
// - Writing LOW -> relay closes its contacts (activated)
// - Writing HIGH -> relay opens its contacts (deactivated)
// This matches your description: when there's no control signal the contact is
// open; when there is a control signal it closes.
void activateRelay(unsigned long now) {
  digitalWrite(RELAY_PIN, LOW); // close relay
  relayActive = true;
  relayEndTime = now + RELAY_ON_MS;
}

void deactivateRelay() {
  digitalWrite(RELAY_PIN, HIGH); // open relay
  relayActive = false;
}

void setup() {
  // Serial for debug + communication to Jetson
  Serial.begin(115200);
  delay(100);

  // Configure pins
  pinMode(RELAY_PIN, OUTPUT);
  digitalWrite(RELAY_PIN, HIGH); // ensure relay is OFF at startup (active LOW)

  // Bumpers: assume they pull HIGH when pressed. Use internal pulldown if available.
  // If your hardware uses pull-up, change to INPUT_PULLUP instead.
  pinMode(FRONT_BUMPER, INPUT_PULLDOWN);
  pinMode(REAR_BUMPER, INPUT_PULLDOWN);

  // initialize input states
  lastFrontState = digitalRead(FRONT_BUMPER);
  lastRearState = digitalRead(REAR_BUMPER);

  Serial.println("Collision detector started");
}

void loop() {
  unsigned long now = millis();

  // read inputs
  int front = digitalRead(FRONT_BUMPER);
  int rear = digitalRead(REAR_BUMPER);

  // --- FRONT bumper handling (debounced, rising-edge detect) ---
  if (front != lastFrontState) {
    // state changed, reset debounce timer
    lastFrontChange = now;
    lastFrontState = front;
  } else {
    // stable
    if (front == HIGH && !frontProcessed && (now - lastFrontChange) >= DEBOUNCE_MS) {
      // confirmed rising edge
      frontProcessed = true;
      Serial.println("Front bumper triggered");
      sendBumperMessage("FRONT");
      // activate or extend relay
      activateRelay(now);
    }
    if (front == LOW && frontProcessed) {
      // reset so next rising edge will be detected
      frontProcessed = false;
    }
  }

  // --- REAR bumper handling ---
  if (rear != lastRearState) {
    lastRearChange = now;
    lastRearState = rear;
  } else {
    if (rear == HIGH && !rearProcessed && (now - lastRearChange) >= DEBOUNCE_MS) {
      rearProcessed = true;
      Serial.println("Rear bumper triggered");
      sendBumperMessage("REAR");
      activateRelay(now);
    }
    if (rear == LOW && rearProcessed) {
      rearProcessed = false;
    }
  }

  // Relay timeout handling
  if (relayActive && (long)(now - relayEndTime) >= 0) {
    // relayEndTime may overflow but subtraction cast handles it
    deactivateRelay();
    Serial.println("Relay turned OFF (timeout)");
  }

  // small delay to avoid busy-loop; keeps responsiveness while providing stable polling
  delay(10);
}
