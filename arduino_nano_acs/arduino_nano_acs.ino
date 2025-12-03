const int   ACS_PIN     = A0;
const float VCC         = 5.0;
const float ADC_RES     = 1023.0;
const float SENSITIVITY = 0.100;  // V/A (e.g., 20A = 0.100, 5A = 0.185, 30A = 0.066)
const float LINE_VRMS   = 120.0;  // mains voltage for apparent power calc
float offsetVoltage = VCC / 2.0;

float calibrateOffset(unsigned int samples);
float computeIrms(unsigned int numSamples);

void setup() {
  Serial.begin(115200);   // must match TTGO Serial2 baudrate
  delay(500);

  // Calibrate with no load
  offsetVoltage = calibrateOffset(2000);
}

void loop() {
  const unsigned int NUM_SAMPLES = 2000;   // covers several AC cycles

  float Irms = computeIrms(NUM_SAMPLES);
  float apparentPower = Irms * LINE_VRMS;

  // Send JSON line
  Serial.print("{\"irms\":");
  Serial.print(Irms, 4);
  Serial.print(",\"power\":");
  Serial.print(apparentPower, 2);
  Serial.println("}");

  delay(1000);
}

float calibrateOffset(unsigned int samples) {
  long sum = 0;

  for (unsigned int i = 0; i < samples; i++) {
    sum += analogRead(ACS_PIN);
    delayMicroseconds(200);
  }

  float avgADC = sum / (float)samples;
  return (avgADC * VCC) / ADC_RES;
}

float computeIrms(unsigned int numSamples) {
  double sumSquares = 0.0;

  for (unsigned int i = 0; i < numSamples; i++) {
    int   raw   = analogRead(ACS_PIN);
    float volts = (raw * VCC) / ADC_RES;
    float amps  = (volts - offsetVoltage) / SENSITIVITY;

    sumSquares += (double)amps * (double)amps;

    delayMicroseconds(100);
  }

  double meanSquares = sumSquares / (double)numSamples;
  return sqrt(meanSquares);
}
