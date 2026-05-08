#include <Wire.h>
#include <LiquidCrystal_I2C.h>



// AD7746 I2C address and register map (AD7746 datasheet)
const uint8_t AD7746_ADDR    = 0x48;
const uint8_t REG_STATUS     = 0x00;
const uint8_t REG_CAP_DATA_H = 0x01;
const uint8_t REG_CAP_SETUP  = 0x07;
const uint8_t REG_EXC_SETUP  = 0x09;
const uint8_t REG_CONFIG     = 0x0A;

// LED pin assignments (Arduino Nano ESP32 datasheet) 
const int LED_D2 = 2;   // Blue     below dry baseline, condensation detected   Max HVAC
const int LED_D4 = 4;   // Red      0.3750–0.3950 pF (baseline)                 No HVAC
const int LED_D6 = 6;   // Yellow   0.3950–0.4200 pF (low humidity)             Low HVAC
const int LED_D8 = 8;   // Green    above 0.4200 pF (high humidity)             High HVAC

// LCD
LiquidCrystal_I2C lcd(0x27, 20, 4);
byte backSlash[8] = {0b00000, 0b10000, 0b01000, 0b00100,
                     0b00010, 0b00001, 0b00000, 0b00000};

// Capacitance conversion constants (AD7746 datasheet, equation 1) 
const float    CAP_RANGE     = 8.192;       // full-scale range in pF
const uint32_t CAP_ZERO_CODE = 0x800000;    // mid-scale code = 0 pF differential

// Humidity offset for dual channel testing
// comment the below in and out
// #define HUMIDITY_OFFSET_ENABLED
const float HUMIDITY_OFFSET = 0.3700; 


// Humidity thresholds (calibrated from characterisation tests) 

const float HUM_THRESH_D6       = 0.3950;  // low humidity
const float HUM_THRESH_D8       = 0.4200;  // high humidity
const float HUM_THRESH_LOW      = 0.3750;  // max humidity
const float RAIN_HUM_SHIFT      = 0.0050;  // Shift applied to thresholds on rain event

// Channel selection 
enum CapChannel { CHANNEL_HUMIDITY = 0, CHANNEL_RAIN = 1 };
CapChannel currentChannel = CHANNEL_HUMIDITY;

// Measured values
uint32_t rainRaw = 0, humidityRaw = 0;
float    rainCap = 0.0, humidityCap = 0.0;
bool     firstRun = true;

// Rain event detection
const int   RAIN_BASELINE_SIZE  = 20;       // rolling mean
const float RAIN_DIP_THRESHOLD  = 0.0010;   // transient drop below rolling mean required to trigger wiper

float rainBaselineBuf[RAIN_BASELINE_SIZE];
int   rainBufIdx    = 0;
bool  rainBufFull   = false;
bool  rainEventActive = false;  // true during active wiper cycle — prevents re-trigger

//  Rain-triggered humidity threshold shift state
bool  rainShiftActive = false;  // true when rain has been detected and shift applied

// Wiper animation state
int  cycleStep = 0;

// AD7746 COMMUNICATION FUNCTIONS

void writeRegister(uint8_t reg, uint8_t value) {
    Wire.beginTransmission(AD7746_ADDR);
    Wire.write(reg);
    Wire.write(value);
    Wire.endTransmission();
}

uint8_t readRegister(uint8_t reg) {
    Wire.beginTransmission(AD7746_ADDR);
    Wire.write(reg);
    Wire.endTransmission(false);
    Wire.requestFrom(AD7746_ADDR, (uint8_t)1);
    return Wire.read();
}

void selectChannel(CapChannel channel) {
    // CIN1 = 0x80 (humidity), CIN2 = 0xC0 (rain)
    writeRegister(REG_CAP_SETUP, (channel == CHANNEL_HUMIDITY) ? 0x80 : 0xC0);
    currentChannel = channel;
}

uint32_t readCapacitanceRaw() {
    Wire.beginTransmission(AD7746_ADDR);
    Wire.write(REG_CAP_DATA_H);
    Wire.endTransmission(false);
    Wire.requestFrom(AD7746_ADDR, (uint8_t)3);
    return (uint32_t)Wire.read() << 16 | (uint32_t)Wire.read() << 8 | Wire.read();
}

// Implements AD7746 datasheet formula: C (pF) = (Raw - 0x800000) / 0x800000 * 8.192
float rawToCapacitance(uint32_t raw) {
    int32_t signedRaw = (int32_t)raw - (int32_t)CAP_ZERO_CODE;
    return (float)signedRaw / 16777216.0 * CAP_RANGE;
}


// RAIN BASELINE FUNCTIONS

void updateRainBaseline(float val) {
    rainBaselineBuf[rainBufIdx] = val;
    rainBufIdx = (rainBufIdx + 1) % RAIN_BASELINE_SIZE;
    if (rainBufIdx == 0) rainBufFull = true;
}

float getRollingRainMean() {
    int n = rainBufFull ? RAIN_BASELINE_SIZE : rainBufIdx;
    if (n == 0) return rainCap;
    float sum = 0;
    for (int i = 0; i < n; i++) sum += rainBaselineBuf[i];
    return sum / (float)n;
}


// WIPER ANIMATION (two states: active sweep cycle / parked)

void showParked() {
    lcd.clear();
    lcd.setCursor(10, 3);
    lcd.print("----------");
}

void runWiperFrame() {
    lcd.clear();
    switch (cycleStep) {
        case 0: case 8: showParked(); break;
        case 1: case 7:
            for (int i = 0; i < 4; i++) { lcd.setCursor(13 - i, i); lcd.print("/"); }
            break;
        case 2: case 6:
            for (int i = 0; i < 4; i++) { lcd.setCursor(10, i); lcd.print("|"); }
            break;
        case 3: case 5:
            for (int i = 0; i < 4; i++) { lcd.setCursor(7 + i, i); lcd.write(1); }
            break;
        case 4:
            lcd.setCursor(1, 3); lcd.print("---------");
            break;
    }
}

// SETUP

void setup() {
    Serial.begin(115200);

    pinMode(LED_D2, OUTPUT);
    pinMode(LED_D4, OUTPUT);
    pinMode(LED_D6, OUTPUT);
    pinMode(LED_D8, OUTPUT);

    Wire.begin();

    lcd.init();
    lcd.backlight();
    lcd.createChar(1, backSlash);
    showParked();

    // AD7746 initialisation sequence (register values from datasheet)
    writeRegister(REG_CONFIG, 0x80);     // software reset to power-on defaults
    delay(10);
    writeRegister(REG_EXC_SETUP, 0x0B); // enable EXCA, VDD/8 excitation
    writeRegister(REG_CONFIG, 0x01);     // start continuous conversion mode
    selectChannel(CHANNEL_HUMIDITY);

    // Initate rain with baseline value
    for (int i = 0; i < RAIN_BASELINE_SIZE; i++) rainBaselineBuf[i] = 0.0095;
    rainBufFull = true;
}

// MAIN LOOP

void loop() {
    static unsigned long lastPrint        = 0;
    static unsigned long lastWiperMove    = 0;
    static unsigned long channelSwitchTime = 0;
    static bool waitingForData = true;

    // SENSOR ACQUISITION 
   
    if (waitingForData && !(readRegister(REG_STATUS) & 0x01)) {
        uint32_t raw = readCapacitanceRaw();

        if (currentChannel == CHANNEL_HUMIDITY) {
            humidityRaw = raw;
            humidityCap = rawToCapacitance(raw);

            // Apply visualisation offset for integrated dual-channel testing
            #ifdef HUMIDITY_OFFSET_ENABLED
            humidityCap -= HUMIDITY_OFFSET;
            #endif

            selectChannel(CHANNEL_RAIN);
        } else {
            rainRaw = raw;
            rainCap = rawToCapacitance(raw);

            // Only update rolling baseline when no rain event is currently active

            if (!rainEventActive) {
                updateRainBaseline(rainCap);
            }

            selectChannel(CHANNEL_HUMIDITY);
        }
        channelSwitchTime = millis();
        waitingForData = false;
    }
    // 20 ms settling delay after channel switch before next conversion read
    if (!waitingForData && (millis() - channelSwitchTime > 20)) waitingForData = true;

    // RAIN EVENT DETECTION

    float rollingMean = getRollingRainMean();
    float dip = rollingMean - rainCap;  // positive when rainCap drops below mean

    if (dip > RAIN_DIP_THRESHOLD && !rainEventActive) {
        rainEventActive  = true;
        rainShiftActive  = true;   // activate humidity threshold shift
        cycleStep        = 0;
        lastWiperMove    = millis();
        lcd.clear();
    }

    // WIPER ANIMATION SEQUENCER
    if (rainEventActive) {
        if (millis() - lastWiperMove > 500) {
            lastWiperMove = millis();
            runWiperFrame();
            cycleStep++;
            if (cycleStep > 8) {
                // Cycle complete 
                cycleStep = 0;
                rainEventActive = false;
                showParked();
            }
        }
    } else if (firstRun) {
        showParked();
        firstRun = false;
    }

    // HUMIDITY LED LOGIC
    // Shifted down by RAIN_HUM_SHIFT if a rain event detected
 
    float activeD6  = HUM_THRESH_D6  - (rainShiftActive ? RAIN_HUM_SHIFT : 0.0);
    float activeD8  = HUM_THRESH_D8  - (rainShiftActive ? RAIN_HUM_SHIFT : 0.0);
 

    bool d2 = false, d4 = false, d6 = false, d8 = false;

    #ifdef HUMIDITY_OFFSET_ENABLED
        // Thresholds adjusted for offset visualisation mode
        float adj = HUMIDITY_OFFSET;
        if      (humidityCap < (HUM_THRESH_LOW - adj))  d2 = true;  // max HVAC
        else if (humidityCap >= (activeD8 - adj))        d8 = true;  // high HVAC
        else if (humidityCap >= (activeD6 - adj))        d6 = true;  // low HVAC
        else                                             d4 = true;  // no HVAC
    #else
        if      (humidityCap < HUM_THRESH_LOW)  d2 = true;  // max HVAC
        else if (humidityCap >= activeD8)        d8 = true;  // green — high HVAC
        else if (humidityCap >= activeD6)        d6 = true;  // yellow — low HVAC
        else                                     d4 = true;  //  no HVAC 
    #endif

    digitalWrite(LED_D2, d2 ? HIGH : LOW);
    digitalWrite(LED_D4, d4 ? HIGH : LOW);
    digitalWrite(LED_D6, d6 ? HIGH : LOW);
    digitalWrite(LED_D8, d8 ? HIGH : LOW);

    // SERIAL OUTPUT (50 ms interval)
    // Outputs both channels for dual-channel Serial Plotter / CoolTerm logging
    // Comment in and Out as needed
    if (millis() - lastPrint >= 50) {
        lastPrint = millis();
        Serial.print("Humidity:");
        Serial.print(humidityCap, 4);
        Serial.print(",");
        Serial.print("Rain:");
        Serial.println(rainCap, 4);
    }
}
