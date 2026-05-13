// https://docs.arduino.cc/arduino-cli/getting-started
// https://javl.github.io/image2cpp
// https://learn.adafruit.com/adafruit-feather-32u4-radio-with-lora-radio-module/pinouts
// https://learn.adafruit.com/adafruit-oled-featherwing/pinouts
// https://www.airspayce.com/mikem/arduino/RadioHead

#include "bitmaps.h"
#include "hockey.h"

#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <avr/power.h>
#include <RH_RF95.h>
#include <SPI.h>
#include <Wire.h>

#define BUTTON_B 6
#define BUTTON_C 5

RH_RF95 rf95(RFM95_CS, RFM95_INT);

Adafruit_SSD1306 display(128, 32, &Wire, -1);

void setup()
{
    pinMode(BUTTON_B, INPUT);  // Button B has a built-in pull-up
    pinMode(BUTTON_C, INPUT_PULLUP);

    pinMode(RFM95_RST, OUTPUT);
    digitalWrite(RFM95_RST, HIGH);

    pinMode(LED_BUILTIN, OUTPUT);

    Serial.begin(115200);

    delay(100);

    Serial.println("Hockey helmet coach startup");

    digitalWrite(RFM95_RST, LOW);
    delay(100);
    digitalWrite(RFM95_RST, HIGH);
    delay(100);

    while (!rf95.init()) {
        Serial.println("LoRa radio init failed");
        Serial.println("Uncomment '#define SERIAL_DEBUG' in RH_RF95.cpp for detailed debug info");
        delay(1000);
    }

    // Defaults after init are 434.0MHz, modulation GFSK_Rb250Fd250, +13dbM
    rf95.setFrequency(RFM95_FREQ);

    // Defaults after init are 434.0MHz, 13dBm, Bw = 125 kHz, Cr = 4/5, Sf = 128chips/symbol, CRC on

    // The default transmitter power is 13dBm, using PA_BOOST.
    // If you are using RFM95/96/97/98 modules which uses the PA_BOOST transmitter pin, then
    // you can set transmitter powers from 5 to 23 dBm:
    rf95.setTxPower(5, false);

    display.begin(SSD1306_SWITCHCAPVCC, 0x3C);

    power_timer1_disable();
    power_timer2_disable();

    power_usart0_disable();
    power_usart1_disable();
}

CoachPacket coachPacket;

uint8_t rxBuf[RH_RF95_MAX_MESSAGE_LEN];

bool connected = false;
bool button_pressed = false;
bool display_cleared = false;
uint8_t coach_bat = 69;
uint8_t player_bat = 32;

bool signal_box_a = true;
uint8_t signal_str = 0;

unsigned long last_render = 0;

void render()
{
    // Screen size is 128x32, the font size is 6x8.

    display.clearDisplay();
    display.drawBitmap(0, 0, hockey_Gemini, 128, 64, 1);

    // Small text box, offset (5,10)
    // 2 rows, 2 columns

    display.setTextSize(1);
    display.setTextColor(SSD1306_BLACK);

    display.setCursor(8, 10);
    display.print(coach_bat);

    if (connected) {
        display.setCursor(8, 18);
        display.print(player_bat);
    }

    // Signal strength indicator

    const unsigned char* bitmap = NULL;
    if (signal_box_a) {
        bitmap = hockey_signal_box_a;
    } else {
        bitmap = hockey_signal_box_b;
    }

    if (connected)
        display.drawBitmap(1, 22, bitmap, 5, 3, 0);

    if (signal_str > 1)
        display.drawBitmap(1, 18, bitmap, 5, 3, 0);
    if (signal_str > 2)
        display.drawBitmap(1, 14, bitmap, 5, 3, 0);
    if (signal_str > 3)
        display.drawBitmap(1, 10, bitmap, 5, 3, 0);

    display.display();
}

uint32_t battery_adc_count_to_millivolts(uint32_t counts)
{
    counts *= 1000;  // Multiplying first will increase accuracy
    counts *= 2;     // We divided by 2 on the board, so multiply back
    counts *= 3.3;   // Multiply by 3.3V, our reference voltage
    counts /= 1024;  // Convert to voltage
    return counts;
}

uint8_t battery_millivolts_to_percent(uint32_t millivolts)
{
    if (millivolts >= 4150)
        return 99;
    if (millivolts >= 4000)
        return map(millivolts, 4000, 4150, 80, 99);
    if (millivolts >= 3800)
        return map(millivolts, 3800, 4000, 50, 80);
    if (millivolts >= 3700)
        return map(millivolts, 3700, 3800, 20, 50);
    if (millivolts >= 3300)
        return map(millivolts, 3300, 3700, 5, 20);
    return 0;
}

uint8_t battery_adc_count_to_percent(uint16_t counts)
{
    uint32_t millivolts = battery_adc_count_to_millivolts(counts);
    uint8_t percent = battery_millivolts_to_percent(millivolts);
    return percent;
}

int get_signal_rating(int rssi, int snr)
{
    int rssiScore;
    int snrScore;

    // 1. Evaluate RSSI (Raw Strength)
    if (rssi > -70)
        rssiScore = 4;
    else if (rssi > -90)
        rssiScore = 3;
    else if (rssi > -105)
        rssiScore = 2;
    else if (rssi > -120)
        rssiScore = 1;
    else
        rssiScore = 0;

    // 2. Evaluate SNR (Clarity/Health)
    // LoRa SNR usually ranges from +10 down to -20
    if (snr > 5)
        snrScore = 4;
    else if (snr > 0)
        snrScore = 3;
    else if (snr > -10)
        snrScore = 2;
    else if (snr > -15)
        snrScore = 1;
    else
        snrScore = 0;

    // 3. Return the lower of the two (The "Bottleneck" principle)
    // This ensures that if the signal is loud but noisy, the bars drop.
    return min(rssiScore, snrScore);
}

void send_packet_to_player()
{
    connected = false;
    signal_str = 0;

    rf95.send((uint8_t*)&coachPacket, sizeof(coachPacket));
    rf95.waitPacketSent();

    digitalWrite(LED_BUILTIN, LOW);

    if (rf95.waitAvailableTimeout(1000)) {
        uint8_t rxLen = sizeof(rxBuf);
        if (rf95.recv(rxBuf, &rxLen)) {
            if (rxLen == sizeof(PlayerPacket)) {
                const PlayerPacket* playerPacket = (PlayerPacket*)rxBuf;
                connected = true;
                player_bat = battery_adc_count_to_percent(playerPacket->battery);
                signal_str = get_signal_rating(rf95.lastRssi(), rf95.lastSNR());
                signal_box_a = !signal_box_a;
            }
        } else {
            Serial.println("Receive failed");
        }
    }
}

void loop()
{
    coach_bat = battery_adc_count_to_percent(analogRead(BATTERY_GPIO));

    unsigned long now = millis();
    if (now - last_render > 3000) {
        display.dim(true);
    }

    if (now - last_render > 10000 && !display_cleared) {
        display.clearDisplay();
        display.display();
        display_cleared = true;
    }

    if (button_pressed) {
        last_render = now;
        button_pressed = false;
        display.dim(false);
        render();
        display_cleared = false;
    }

    if (!digitalRead(BUTTON_C)) {
        button_pressed = true;
        digitalWrite(LED_BUILTIN, HIGH);
        send_packet_to_player();
    }

    delay(10);
}
