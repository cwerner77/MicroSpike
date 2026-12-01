#include <Wire.h>
#include <Preferences.h>

// ==========================================
// CONFIGURATION & CONSTANTS
// ==========================================
#define TCA9548A_ADDR 0x70  // Default I2C address for TCA9548A
#define MCP4451_ADDR 0x2C   // Base I2C address for MCP4451 Quad Potentiometer

const uint8_t NUM_NEURONS = 8;
const uint8_t PARAMS_PER_NEURON = 10;

// Digital Input Pins (Arbitrary mapping for 8 pins)
const uint8_t DIGITAL_IN_PINS[8] = { 2, 3, 4, 5, 6, 7, 8, 9 };
// Analog Input Pins (Arbitrary mapping for 4 pins)
const uint8_t ANALOG_IN_PINS[4] = { A0, A1, A2, A3 };

// Pulse measurement structures
struct PulseRecord {
  unsigned long startTime;
  unsigned long duration;
  bool active;
};
volatile PulseRecord pulseData[8];

Preferences preferences;

// Neuron parameter state cache (8 neurons x 10 parameters)
// Parameters 0-3: Inhibitory weights, 4-7: Excitatory weights, 8: Leak Resistance, 9: Spiking Threshold
uint8_t neuronParams[NUM_NEURONS][PARAMS_PER_NEURON];

// ==========================================
// INTERRUPT SERVICE ROUTINES (ISRs)
// ==========================================
void IRAM_ATTR handlePulse0() {
  evaluateEdge(0);
}
void IRAM_ATTR handlePulse1() {
  evaluateEdge(1);
}
void IRAM_ATTR handlePulse2() {
  evaluateEdge(2);
}
void IRAM_ATTR handlePulse3() {
  evaluateEdge(3);
}
void IRAM_ATTR handlePulse4() {
  evaluateEdge(4);
}
void IRAM_ATTR handlePulse5() {
  evaluateEdge(5);
}
void IRAM_ATTR handlePulse6() {
  evaluateEdge(6);
}
void IRAM_ATTR handlePulse7() {
  evaluateEdge(7);
}

void (*isrTable[8])() = {
  handlePulse0, handlePulse1, handlePulse2, handlePulse3,
  handlePulse4, handlePulse5, handlePulse6, handlePulse7
};

void evaluateEdge(uint8_t pinIndex) {
  unsigned long currentTime = micros();
  int pinState = digitalRead(DIGITAL_IN_PINS[pinIndex]);

  if (pinState == HIGH) {
    // Rising edge
    pulseData[pinIndex].startTime = currentTime;
    pulseData[pinIndex].active = true;
  } else {
    // Falling edge
    if (pulseData[pinIndex].active) {
      pulseData[pinIndex].duration = currentTime - pulseData[pinIndex].startTime;
      pulseData[pinIndex].active = false;

      // Log to NVS (Preferences)
      preferences.begin("uspike_log", false);
      String keyStart = "p" + String(pinIndex) + "_start";
      String keyDur = "p" + String(pinIndex) + "_dur";
      preferences.putULong(keyStart.c_str(), pulseData[pinIndex].startTime);
      preferences.putULong(keyDur.c_str(), pulseData[pinIndex].duration);
      preferences.end();
    }
  }
}

// ==========================================
// I2C SWITCH & POTENTIOMETER FUNCTIONS
// ==========================================
void selectTCAChannel(uint8_t channel) {
  if (channel > 7) return;
  Wire.beginTransmission(TCA9548A_ADDR);
  Wire.write(1 << channel);
  Wire.endTransmission();
}

void setMCP4451Pot(uint8_t tcaChannel, uint8_t potAddress, uint8_t wiperValue) {
  selectTCAChannel(tcaChannel);

  // MCP4451 command format: [Command Byte (C3-C0, Wiper bits)] [Data Byte]
  // Wiper 0: 0x00, Wiper 1: 0x10, Wiper 2: 0x60, Wiper 3: 0x70 (depending on chip register map)
  Wire.beginTransmission(MCP4451_ADDR);
  Wire.write(potAddress << 4);  // Target specific wiper register
  Wire.write(wiperValue);
  Wire.endTransmission();
}

void updateNeuronHardware(uint8_t neuronId) {
  // Map 10 parameters across the MCP4451 chips connected to TCA channel `neuronId`
  // Assuming 3 MCP4451 chips or multi-wiper mapping:
  for (uint8_t p = 0; p < PARAMS_PER_NEURON; p++) {
    uint8_t potReg = p % 4;  // Map to available wipers
    setMCP4451Pot(neuronId, potReg, neuronParams[neuronId][p]);
  }
}

// ==========================================
// SETUP
// ==========================================
void setup() {
  Serial.begin(115200);
  while (!Serial)
    ;

  Wire.begin();  // Join I2C bus

  for (uint8_t i = 0; i < 8; i++) {
    pinMode(DIGITAL_IN_PINS[i], INPUT_PULLUP);
    attachInterrupt(digitalPinToInterrupt(DIGITAL_IN_PINS[i]), isrTable[i], CHANGE);
    pulseData[i].active = false;
    pulseData[i].duration = 0;
  }

  for (uint8_t i = 0; i < 4; i++) {
    pinMode(ANALOG_IN_PINS[i], INPUT);
  }

  // Initialize default parameter states
  for (uint8_t n = 0; n < NUM_NEURONS; n++) {
    for (uint8_t p = 0; p < PARAMS_PER_NEURON; p++) {
      neuronParams[n][p] = 128;  // Mid-scale default (128 steps)
      updateNeuronHardware(n);
    }
  }

  delay(500);
}

// ==========================================
// TEXT UI RENDERING
// ==========================================
void renderUI() {
  Serial.write("\x1B[2J\x1B[H");  // Clear terminal screen

  // ASCII Art Banner
  Serial.println(F("================================================================"));
  Serial.println(F("       ____        _ _"));
  Serial.println(F(" _   _/ ___| _ __ (_) | _____"));
  Serial.println(F("| | | \\___ \\|  _ \\| | |/ / _ \\"));
  Serial.println(F("| |_| |___) | |_) | |   <  __/"));
  Serial.println(F("| ._,_|____/| .__/|_|_|\\_\\___| project 1.0"));
  Serial.println(F("|_|         |_|"));
  Serial.println(F("================================================================"));
  Serial.println(F(" [C] Change Parameter | [R] Reset | [Q] Quit/Refresh"));
  Serial.println(F("----------------------------------------------------------------"));

  Serial.print("DIGITAL INPUTS (Pins ");
  for(int i=0; i<8; i++) {
    Serial.print(DIGITAL_IN_PINS[i]);
    if (i < 7) Serial.print(",");
  }
  Serial.println("):");
  Serial.print("State: [ ");
  for (int i = 0; i < 8; i++) {
    Serial.print(digitalRead(DIGITAL_IN_PINS[i]));
    Serial.print(i < 7 ? " | " : " ");
  }
  Serial.println("]");


  Serial.print("\nANALOG INPUTS: ");
  for (int i = 0; i < 4; i++) {
    int val = analogRead(ANALOG_IN_PINS[i]);
    Serial.print("A");
    Serial.print(i);
    Serial.print("=");
    Serial.print(val);
    if (i < 3) Serial.print(" | ");
  }
  Serial.println("\n----------------------------------------------------------------");

  // Neurons Parameter Matrix Overview
  Serial.println("NEURON PARAMETERS (N0 - N7 | 10 Parameters Each):");
  Serial.println("ID | Inh(0-3)  | Exc(4-7)  | Leak(8) | Thresh(9)");
  Serial.println("---|-----------|-----------|---------|----------");
  
  for (uint8_t n = 0; n < NUM_NEURONS; n++) {
    Serial.print("N");
    Serial.print(n);
    Serial.print(" | ");
    // Print Inhibitory weights (0-3)
    for (uint8_t p = 0; p < 4; p++) {
      Serial.print(neuronParams[n][p]);
      Serial.print(p < 3 ? "," : " ");
    }
    Serial.print("| ");
    // Print Excitatory weights (4-7)
    for (uint8_t p = 4; p < 8; p++) {
      Serial.print(neuronParams[n][p]);
      Serial.print(p < 7 ? "," : " ");
    }
    Serial.print("| ");
    // Leak resistance (8) & Threshold (9)
    Serial.print(neuronParams[n][8]);
    Serial.print("    | ");
    Serial.println(neuronParams[n][9]);
  }
  Serial.println("================================================================");
  Serial.println("Command format: <Neuron(0-7)>.<Param(0-9)>,<Value(0-255)> (e.g. 2.9,200)");
  Serial.print("> ");
}

// ==========================================
// SERIAL COMMAND PARSER
// ==========================================
void handleSerialInput() {
  if (Serial.available() > 0) {
    String input = Serial.readStringUntil('\n');
    input.trim();

    if (input.length() == 0) return;

    int dotIndex = input.indexOf('.');
    int commaIndex = input.indexOf(',');

    if (dotIndex != -1 && commaIndex != -1 && commaIndex > dotIndex) {
      uint8_t neuronId = input.substring(0, dotIndex).toInt();
      uint8_t paramId = input.substring(dotIndex + 1, commaIndex).toInt();
      uint8_t val = input.substring(commaIndex + 1).toInt();

      if (neuronId < NUM_NEURONS && paramId < PARAMS_PER_NEURON) {
        neuronParams[neuronId][paramId] = val;
        updateNeuronHardware(neuronId);
        Serial.println("\n[SUCCESS] Parameter updated.");
      } else {
        Serial.println("\n[ERROR] Invalid Neuron or Parameter index!");
      }
      delay(500);
    }
  }
}


void loop() {
  renderUI();
  unsigned long startMillis = millis();

  while (millis() - startMillis < 1000) {
    handleSerialInput();
  }
}