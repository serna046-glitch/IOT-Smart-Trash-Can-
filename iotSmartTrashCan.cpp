#include "Particle.h"
#include "neopixel.h" // led library
#include "LiquidCrystal_I2C_Spark.h" // lcd screen library 

SYSTEM_MODE(AUTOMATIC);
SYSTEM_THREAD(ENABLED);

#define TRIG_PIN D2
#define ECHO_PIN D3
#define LID_SERVO_PIN A5
#define TRAP_SERVO_PIN A2
#define DOUT D4
#define SCK  D5
#define PIXEL_PIN SPI
#define PIXEL_COUNT 3
#define PIXEL_TYPE WS2812

Servo lidServo;
Servo trapdoorServo;
Adafruit_NeoPixel strip(PIXEL_COUNT, PIXEL_PIN, PIXEL_TYPE);
LiquidCrystal_I2C lcd(0x27, 16, 2);

unsigned long lidOpenTime = 0;
bool lidIsOpen = false;
bool isFull = false;
bool fullEventPublished = false;
bool trapdoorIsOpen = false;

float calibrationFactor = 441.0;
long tareValue = 586807;

unsigned long lastWeightRead = 0;
unsigned long lastLCDUpdate = 0;
#define WEIGHT_INTERVAL 500
#define LCD_INTERVAL 1000

double currentWeight = 0.0;
String canStatus = "Not Full";

#define COLOR_GREEN  strip.Color(255, 0, 0)
#define COLOR_RED    strip.Color(0, 255, 0)
#define COLOR_YELLOW strip.Color(128, 128, 0)
#define COLOR_OFF    strip.Color(0, 0, 0)
//setting leds
void setAllLEDs(uint32_t color) {
    for (int i = 0; i < PIXEL_COUNT; i++) {
        strip.setPixelColor(i, color);
    }
    strip.show();
}
// hx711 chip for load cell 
long readHX711() {
    while (digitalRead(DOUT) == HIGH) {
        Particle.process();
    }

    long result = 0;

    for (int i = 0; i < 24; i++) {
        digitalWrite(SCK, HIGH);
        delayMicroseconds(1);
        result = result << 1;
        if (digitalRead(DOUT)) result++;
        digitalWrite(SCK, LOW);
        delayMicroseconds(1);
    }

    digitalWrite(SCK, HIGH);
    delayMicroseconds(1);
    digitalWrite(SCK, LOW);
    delayMicroseconds(1);

    if (result & 0x800000) {
        result |= 0xFF000000;
    }

    return result;
}
// reading for getting weight reading
float getWeightGrams() {
    long raw = readHX711();
    float weight = (raw - tareValue) / calibrationFactor;
    if (weight < 0) weight = 0;
    return weight;
}
// getting distance for the ultrasonic sensor 
float getDistanceCM() {
    digitalWrite(TRIG_PIN, LOW);
    delayMicroseconds(2);
    digitalWrite(TRIG_PIN, HIGH);
    delayMicroseconds(10);
    digitalWrite(TRIG_PIN, LOW);

    unsigned long duration = pulseIn(ECHO_PIN, HIGH);
    float distance = (duration * 0.0343) / 2.0;
    return distance;
}
// servo and lcd command for trapdoor 
int emptyTrash(String command) {
    trapdoorServo.write(80);
    trapdoorIsOpen = true;
    setAllLEDs(COLOR_YELLOW);

    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Emptying...");

    return 1;
}
// servo and lcd command for lid 
int openLid(String command) {
    lidServo.write(15);
    lidIsOpen = true;
    lidOpenTime = millis();
    return 1;
}

void setup() {
    pinMode(TRIG_PIN, OUTPUT);
    pinMode(ECHO_PIN, INPUT);
    digitalWrite(TRIG_PIN, LOW);

    pinMode(DOUT, INPUT);
    pinMode(SCK, OUTPUT);
    digitalWrite(SCK, LOW);

    lidServo.attach(LID_SERVO_PIN);
    lidServo.write(70);

    trapdoorServo.attach(TRAP_SERVO_PIN);
    trapdoorServo.write(0);

    strip.begin();
    strip.show();
    setAllLEDs(COLOR_GREEN);

    lcd.init();
    lcd.backlight();
    lcd.setCursor(0, 0);
    lcd.print("Smart Trash Can");
    lcd.setCursor(0, 1);
    lcd.print("Status: Not Full");
// particle varibles 
    Particle.variable("weight", currentWeight);
    Particle.variable("status", canStatus);
    Particle.function("emptyTrash", emptyTrash);
    Particle.function("openLid", openLid);
}

void loop() {
    unsigned long currentTime = millis();

    // ultrasonic and lid 
    float distance = getDistanceCM();

    if (distance > 0 && distance <= 10.0) {
        if (!lidIsOpen) {
            lidServo.write(15);
            lidIsOpen = true;
        }
        lidOpenTime = currentTime;
    }

    if (lidIsOpen && (currentTime - lidOpenTime >= 2000)) {
        lidServo.write(75);
        lidIsOpen = false;
    }

    // Weight Reading, Cloud, iLEDs
    if (currentTime - lastWeightRead >= WEIGHT_INTERVAL) {
        lastWeightRead = currentTime;
        float weight = getWeightGrams();
        currentWeight = weight;

        // Trapdoor auto-close when weight drops below 10g
        if (trapdoorIsOpen && weight < 10.0) {
            trapdoorServo.write(0);
            trapdoorIsOpen = false;
            isFull = false;
            fullEventPublished = false;
            canStatus = "Not Full";
            setAllLEDs(COLOR_GREEN);

            lcd.clear();
            lcd.setCursor(0, 0);
            lcd.print("Smart Trash Can");
            lcd.setCursor(0, 1);
            lcd.print("Status: Not Full");
        }

        // Fullness check
        if (weight >= 10.0 && !trapdoorIsOpen) {
            isFull = true;
            canStatus = "Full";

            if (!fullEventPublished) {
                Particle.publish("trash_can_full", "Weight threshold reached", PRIVATE);
                fullEventPublished = true;
            }
        } else if (!trapdoorIsOpen) {
            isFull = false;
            canStatus = "Not Full";
            fullEventPublished = false;
        }

        // iLED logic
        if (trapdoorIsOpen) {
            setAllLEDs(COLOR_YELLOW);
        } else if (lidIsOpen) {
            setAllLEDs(COLOR_YELLOW);
        } else if (isFull) {
            setAllLEDs(COLOR_RED);
        } else {
            setAllLEDs(COLOR_GREEN);
        }
    }

    // refreshung lcd 
    if (currentTime - lastLCDUpdate >= LCD_INTERVAL) {
        lastLCDUpdate = currentTime;

        lcd.clear();
        lcd.setCursor(0, 0);
        lcd.print("Wt: ");
        lcd.print((float)currentWeight, 1);
        lcd.print(" g");

        lcd.setCursor(0, 1);
        if (trapdoorIsOpen) {
            lcd.print("Emptying...");
        } else if (isFull) {
            lcd.print("Status: FULL");
        } else {
            lcd.print("Status: Not Full");
        }
    }
}