#include "hockey.h"

#include <avr/power.h>
#include <RH_RF95.h>
#include <SPI.h>

#define LED_HELMET 11

RH_RF95 rf95(RFM95_CS, RFM95_INT);

void setup()
{
    pinMode(LED_BUILTIN, OUTPUT);
    pinMode(LED_HELMET, OUTPUT);
    pinMode(RFM95_RST, OUTPUT);
    digitalWrite(RFM95_RST, HIGH);

    Serial.begin(115200);

    delay(200);

    digitalWrite(RFM95_RST, LOW);
    delay(10);
    digitalWrite(RFM95_RST, HIGH);
    delay(10);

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

    ADCSRA &= ~(1 << ADEN);
    power_adc_disable();

    power_timer1_disable();
    power_timer2_disable();

    power_usart0_disable();
    power_usart1_disable();

    power_twi_disable();
}

CoachPacket perfectCoachPacket;
PlayerPacket playerPacket;

uint8_t rxBuf[RH_RF95_MAX_MESSAGE_LEN];

int16_t button_cooldown = 1000;

unsigned long last_time = 0;

void loop()
{
    if (button_cooldown > 0) {
        digitalWrite(LED_BUILTIN, HIGH);
        digitalWrite(LED_HELMET, HIGH);
        unsigned long now = millis();
        button_cooldown -= now - last_time;
        last_time = now;
    } else {
        digitalWrite(LED_BUILTIN, LOW);
        digitalWrite(LED_HELMET, LOW);
    }

    if (rf95.available()) {
        uint8_t rxLen = sizeof(rxBuf);
        rf95.recv(rxBuf, &rxLen);
        if (rxLen == sizeof(CoachPacket) && ((CoachPacket*)rxBuf)->id == perfectCoachPacket.id) {
            playerPacket.battery = analogRead(BATTERY_GPIO);
            rf95.send((const uint8_t*)&playerPacket, sizeof(playerPacket));
            rf95.waitPacketSent();
            button_cooldown = 250;
        }
        rf95.setModeRx();
    }

    delay(100);
}
