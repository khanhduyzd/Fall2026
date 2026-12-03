#include <Arduino.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <HX711.h>

// HX711 wiring
#define HX711_DT  D5
#define HX711_SCK D6

#define CALIBRATION_FACTOR 348.0

HX711 scale;

U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(
    U8G2_R0,
    U8X8_PIN_NONE
);

void drawCentered(const char* text, int y) {
    int width = oled.getStrWidth(text);
    oled.drawStr((128 - width) / 2, y, text);
}

void setup() {
    Serial.begin(115200);
    delay(1000);

    // Start OLED
    Wire.begin(D2, D1);
    oled.begin();

    oled.clearBuffer();
    oled.setFont(u8g2_font_ncenB14_tr);
    drawCentered("STARTING", 38);
    oled.sendBuffer();

    // Start HX711
    scale.begin(HX711_DT, HX711_SCK);
    scale.set_scale(CALIBRATION_FACTOR);

    Serial.println("Starting HX711...");

    if (!scale.wait_ready_timeout(3000)) {
        Serial.println("HX711 not responding.");

        oled.clearBuffer();
        oled.setFont(u8g2_font_ncenB14_tr);
        drawCentered("HX711 ERROR", 38);
        oled.sendBuffer();

        return;
    }

    Serial.println("HX711 ready.");
    Serial.println("Remove everything from the scale.");

    oled.clearBuffer();
    oled.setFont(u8g2_font_ncenB14_tr);
    drawCentered("REMOVE FOOD", 38);
    oled.sendBuffer();

    delay(3000);

    // Tare with nothing on the scale
    scale.tare();

    Serial.println("Tare complete.");

    oled.clearBuffer();
    oled.setFont(u8g2_font_ncenB14_tr);
    drawCentered("READY", 38);
    oled.sendBuffer();

    delay(1000);
}

void loop() {
    if (!scale.wait_ready_timeout(1000)) {
        Serial.println("HX711 not responding.");
        return;
    }

    // Use the tested interface: average 15 readings
    float weight = scale.get_units(15);

    if (weight < 0) {
        weight = 0;
    }

    // Remove the small empty-scale offset
    if (weight < 5.0) {
        weight = 0;
    }

    Serial.print("Weight: ");
    Serial.print(weight, 2);
    Serial.println(" g");

    char weightText[20];
    snprintf(weightText, sizeof(weightText), "%.1f g", weight);

    oled.clearBuffer();
    oled.setFont(u8g2_font_ncenB14_tr);
    drawCentered(weightText, 38);
    oled.sendBuffer();

    delay(1000);
}
