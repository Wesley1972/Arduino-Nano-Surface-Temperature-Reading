#include <Wire.h>
#include <Adafruit_MLX90614.h>
#include <SoftwareWire.h>
#include <LiquidCrystal_SoftI2C.h>

Adafruit_MLX90614 mlx = Adafruit_MLX90614();
const int relayPin = 2;
const int buttonPin = 3;
unsigned long lastUpdate = 0;
bool relayActivatedByHighTemperature = false;
const float lowVoltageLimit = 4.3;  // Nano USB normally runs ~4.6V-4.7V
bool powerOK = true;
bool labelsPrinted = false;
SoftwareWire lcdWire(4, 5);  // Create a software A4/A5 to D4/D5
LiquidCrystal_I2C lcd(0x27, 16, 2, &lcdWire);

void setup() {
  Serial.begin(9600);
  delay(1000);
  Wire.begin();
  Wire.setWireTimeout(3000, true);  // If loss wire happens, the board will freeze. This line resets the board
  lcdWire.setTimeout(50);
  lcd.begin();
  lcd.backlight();
  pinMode(buttonPin, INPUT_PULLUP);  // Start the pin at high, turn low on input
  pinMode(relayPin, OUTPUT);
  digitalWrite(relayPin, LOW);
  mlx.begin();
}

// ---------------------------------------------------------------------------------------------
void loop() {
  buttonCheckRelay();  // Instant button response, test relay and fan function

  if (millis() - lastUpdate >= 1000) {  // Update board every 1 second
    bool temperatureSensorModuleOK = isModuleConnected(0x5A);
    bool lcdModuleOK = isModuleConnected(0x27);
    lastUpdate = millis();

    checkModuleConnection("Temperature sensor", temperatureSensorModuleOK);
    checkModuleConnection("LCD Display", lcdModuleOK);
    LCD_AutoRecover(lcdModuleOK, temperatureSensorModuleOK);

    if (!checkUSBPower(lcdModuleOK)) return;                                        // Stops here if USB power is low
    if (temperatureSensorModuleOK) DisplayNonContactTemperatureSensorReading();     // Read temperature
    if (lcdModuleOK) Turn_On_LiquidCrystal_I2C_Display(temperatureSensorModuleOK);  // Display temperature readings, and error mgs
    activateControlRelay(temperatureSensorModuleOK); // activate relay by temperature
  }
}
// ---------------------------------------------------------------------------------------------
bool checkUSBPower(bool lcdModuleOK) {
  float vcc = readVcc();  // Measure and store the Nano's current 5V USB rail voltage

  powerOK = (vcc >= lowVoltageLimit);  // Set true if USB voltage meets or exceeds the safe limit (4.3V)

  Serial.print("USB Power: ");
  Serial.print(vcc, 2);
  Serial.println(powerOK ? "V (OK)" : "V (LOW!)");

  return handleLowUSBPower(lcdModuleOK, vcc);  // If power is low, cut relay and show LCD warning if LCD is connected
}

void activateControlRelay(bool temperatureSensorModuleOK) {
  if (digitalRead(buttonPin) == LOW) return;                // Skip this method when btn is pressed for checking relay and fan
  if (!is_Sensor_Ready(temperatureSensorModuleOK)) return;  // skip if temp sensor is not detected

  float tempF = mlx.readObjectTempF();       // edge case to prevent relay activation from bad temp reading
  if (!is_Valid_Temperature(tempF)) return;  // skip if temp reading is bad
  check_Temperature_Threshold(tempF);        // activate relay if temp reading is good
}

void buttonCheckRelay() {
  static bool wasPressed = false;
  if (digitalRead(buttonPin) == LOW && !relayActivatedByHighTemperature && powerOK) {
    digitalWrite(relayPin, HIGH);  // Button held -> relay ON immediately
    wasPressed = true;
  } else if (wasPressed) {
    digitalWrite(relayPin, LOW);  // Just released -> relay OFF immediately
    wasPressed = false;
  }
}

void LCD_AutoRecover(bool lcdOK, bool sensorOK) {
  static bool wasLcdOK = true;
  static bool wasSensorOK = true;

  bool lcdReconnected = (lcdOK && !wasLcdOK);           // Detect LCD reconnect (was off, now on)
  bool sensorReconnected = (sensorOK && !wasSensorOK);  // Detect sensor reconnect (was off, now on)

  reset_LCD_If_Reconnected(lcdOK, lcdReconnected, sensorReconnected);  // Re-init LCD and reset labels if the LCD or sensor just reconnected

  wasLcdOK = lcdOK;
  wasSensorOK = sensorOK;
}

void checkModuleConnection(const char* moduleName, bool isOK) {
  Serial.print(moduleName);
  if (isOK) {
    Serial.println(": Connected");
  } else {
    Serial.println(": Disconnected");
    Serial.println("Check module connections");
    Serial.println();
  }
}

bool isModuleConnected(byte address) {
  if (address == 0x5A) {  // Checks if the temp sensor is connected on hardware I2C (A4/A5)
    Wire.beginTransmission(address);
    return Wire.endTransmission() == 0;
  }

  if (address == 0x27) {  // Checks if the LCD is connected on Software I2C (D4/D5)
    lcdWire.beginTransmission(address);
    return lcdWire.endTransmission() == 0;
  }

  return false;
}

void Turn_On_LiquidCrystal_I2C_Display(bool temperatureSensorModuleOK) {
  float tempF = temperatureSensorModuleOK ? mlx.readObjectTempF() : NAN;
  float tempC = temperatureSensorModuleOK ? mlx.readObjectTempC() : NAN;

  if (!temperatureSensorModuleOK || isnan(tempC) || isnan(tempF) || tempC < -70.0 || tempC > 380.0) {
    if (labelsPrinted) {  // Clear once when switching from temps to error
      lcd.clear();
      labelsPrinted = false;
    }

    lcd.setCursor(0, 0);
    lcd.print("Sensor Disconn.");
    lcd.setCursor(0, 1);
    lcd.print("Check TempSensor");
    return;
  }

  // Print the static "Surface: " labels only once
  if (!labelsPrinted) {
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Surface: ");
    lcd.setCursor(0, 1);
    lcd.print("Surface: ");
    labelsPrinted = true;
  }

  // Update only the changing numbers (column 9 onward)
  lcd.setCursor(9, 0);
  lcd.print(tempF, 1);
  lcd.print((char)223);
  lcd.print("F  ");

  lcd.setCursor(9, 1);
  lcd.print(tempC, 1);
  lcd.print((char)223);
  lcd.print("C  ");
}

void DisplayNonContactTemperatureSensorReading() {
  Serial.print("Ambient = ");
  Serial.print(mlx.readAmbientTempC());
  Serial.print(" °C\tObject = ");
  Serial.print(mlx.readObjectTempC());
  Serial.println(" °C");

  Serial.print("Ambient = ");
  Serial.print(mlx.readAmbientTempF());
  Serial.print(" °F\tObject = ");
  Serial.print(mlx.readObjectTempF());
  Serial.println(" °F");

  Serial.println();
}

bool is_Sensor_Ready(bool temperatureSensorModuleOK) {
  if (!temperatureSensorModuleOK) {
    digitalWrite(relayPin, LOW);
    relayActivatedByHighTemperature = false;
    return false;
  }
  return true;
}

void check_Temperature_Threshold(float tempF) {
  if (tempF > 130.0) {  // Temperature check to control relay
    digitalWrite(relayPin, HIGH);
    relayActivatedByHighTemperature = true;
  } else if (tempF < 125.0) {  // Buffer prevents rapid clicking
    digitalWrite(relayPin, LOW);
    relayActivatedByHighTemperature = false;
  }
}

bool is_Valid_Temperature(float tempF) {
  if (isnan(tempF) || tempF < -94.0 || tempF > 716.0) {  // Edge case to prevent relay activation from bad temp reading
    digitalWrite(relayPin, LOW);
    relayActivatedByHighTemperature = false;
    return false;
  }
  return true;
}

bool handleLowUSBPower(bool lcdModuleOK, float vcc) {
  if (!powerOK) {
    digitalWrite(relayPin, LOW);
    relayActivatedByHighTemperature = false;

    if (lcdModuleOK) {
      lcd.clear();
      labelsPrinted = false;
      lcd.setCursor(0, 0);
      lcd.print("Low USB Power!");
      lcd.setCursor(0, 1);
      lcd.print("Voltage: ");
      lcd.print(vcc, 2);
      lcd.print("V");
    }
    return false;
  }
  return true;
}

float readVcc() {
  // Measure internal 1.1V reference against the Nano's 5V rail
  ADMUX = _BV(REFS0) | _BV(MUX3) | _BV(MUX2) | _BV(MUX1);
  delay(2);
  ADCSRA |= _BV(ADSC);
  while (bit_is_set(ADCSRA, ADSC))
    ;

  uint8_t low = ADCL;
  uint8_t high = ADCH;
  long result = (high << 8) | low;
  return (result > 0) ? (1125.3 / result) : 0.0;
}

void reset_LCD_If_Reconnected(bool lcdOK, bool lcdReconnected, bool sensorReconnected) {
  if (lcdOK && (lcdReconnected || sensorReconnected)) {
    delay(250);  // Let 5V power and wire contact settle
    lcd.begin();
    lcd.backlight();
    labelsPrinted = false;
  }
}
// Arduino Nano Surface Temperature Reading
// Arduino Nano
// Medium breadboard size
// 5V  → 5V -- Red wire
// GND  → GND - Black wire

// MLX90614 Temperature Sensor (0x5A) --- Arduino Nano
// VIN ---------------------------------- → 5V -- Red short wire
// GND ---------------------------------- → GND - Black short wire
// SDA ---------------------------------- → A4 -- Orange short wire
// SCL ---------------------------------- → A5 -- Blue short wire

// 1602A I2C LCD Display (0x27) --------- Arduino Nano
// VCC ---------------------------------- → 5V -- Red long wire
// GND ---------------------------------- → GND - Black long wire
// SDA ---------------------------------- → D4 -- White long wire
// SCL ---------------------------------- → D5 -- Brown long wire

// 5V Relay Module (SRD-05VDC-SL-C) ----- Arduino Nano
// + (VCC) ------------------------------ → 5V  -- Red long wire
// - (GND) ------------------------------ → GND -- Black long wire
// S (IN) ------------------------------- → D2  -- Yellow long wire
// USB fan connected to relay with own USB power supply

// Fan Power Cord ----------------------- Relay Blue Terminals
// Cut wire (end 1) --------------------- → COM (Middle)
// Cut wire (end 2) --------------------- → NO  (Top)
// (Uncut wire stays intact; NC is unused)

// Push Button (Fan Test) --------------- Arduino Nano
// Leg 1 -------------------------------- → D3  -- Yellow short wire
// Leg 2 (diagonally opposite) ---------- → GND -- Black short wire

// ---------------------------------------------------------------------------------------------------------------------------------------
// Code functions and bugs/edge cases
// System setup
// -----
// 1. Arduino Nano (ATmega328P) & USB Power
//    - Runs a non-blocking 1s millis() loop, polls the button continuously,
//      and checks internal 5V USB rail voltage via checkUSBPower().
//
// 2. MLX90614 Non-Contact IR Temperature Sensor (0x5A, A4/A5)
//    - Reads ambient and object temps (°C/°F) over hardware I2C (Wire) and
//      logs status and readings to Serial.
//
// 3. 1602A I2C LCD Display (0x27, D4/D5)
//    - Shows live surface temps (°F/°C) using flicker-free partial screen
//      updates and status/error alerts over an isolated SoftwareWire bus on
//      D4/D5, with auto-recovery via LCD_AutoRecover().
//
// 4. 5V Relay Module (D2) & USB Fan
//    - Switches an externally powered fan on COM/NO: ON above 125.0°F, OFF
//      below 120.0°F.
//
// 5. Push Button (D3)
//    - Uses INPUT_PULLUP and buttonCheckRelay() to manually test the relay
//      while held.
// -----

// bugs/edge cases
// -----
// Arduino Nano / System Core
//    - Used millis() instead of delay(1000) for instant button response.
//    - Added Wire.setWireTimeout(3000, true) to reset bus hangs after 3 ms.
//    - Added checkUSBPower() (4.3V limit) to cut the relay, block the button,
//        show "Low USB Power!" on the LCD, and reset labelsPrinted.
//    - Added return false; fallback in isModuleConnected() for unknown IDs.
//
// MLX90614 Temperature Sensor (0x5A)
//    - Calls mlx.begin() once at boot without a halting while(1) loop so the
//        board still runs and recovers cleanly if the sensor starts unplugged.
//    - Polls connection every second to skip reads when disconnected.
//    - Rejects NAN and out-of-range temps (-70°C to 380°C / -94°F to 716°F).
//    - Kept on A4/A5 so sensor power loss cannot pull down the LCD bus.
//
// 1602A I2C LCD Display (0x27)
//    - Moved to SoftwareWire (D4/D5) with a 50 ms timeout to isolate it.
//    - Added LCD_AutoRecover() to re-init (250 ms delay) and reset
//       labelsPrinted after LCD or sensor reconnects.
//    - Uses global labelsPrinted flag to print "Surface: " once and update
//        only column 9 onward with trailing spaces to stop flicker and ghost
//        digits; clears once when switching to/from disconnect warnings.
//
// 5V Relay Module & USB Fan (D2)
//    - Added 123.0°F / 118.0°F hysteresis to prevent rapid clicking.
//    - Forces relay LOW and clears the high-temp flag on disconnect, bad
//        readings, or low USB power.
//    - Wired to COM/NO with separate fan power for safe fail-off and spike
//        isolation.
//    - Skips auto control while the button is held.
//
// Push Button (D3)
//    - Uses INPUT_PULLUP to prevent floating noise triggers.
//    - Uses static wasPressed instead of a blocking while loop.
//    - Skips override when heat-triggered or when USB power is low; resets
//       flag on disconnect or low power.
// ---------------------------------------------------------------------------------------------------------------------------------------