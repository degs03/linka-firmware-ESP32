/**
 * PMS.cpp - Implementation file for PMS7003 sensor library
 *
 * This file implements the functions for interfacing with the PMS7003 sensor.
 */

#include "PMS.h"

// Commands for PMS7003
const uint8_t CMD_SLEEP[] = {0x42, 0x4D, 0xE4, 0x00, 0x00, 0x01, 0x73};
const uint8_t CMD_WAKEUP[] = {0x42, 0x4D, 0xE4, 0x00, 0x01, 0x01, 0x74};

PMS::PMS()
{
    pm1 = 0;
    pm2_5 = 0;
    pm10 = 0;
}

void PMS::begin()
{
    // Initialize Serial2 for communication with PMS7003
    Serial2.begin(9600, SERIAL_8N1, PMS_RX_PIN, PMS_TX_PIN);

    // Flush any data in the buffer
    while (Serial2.available())
    {
        Serial2.read();
    }

    // Wake up the sensor
    wakeUp();
    
    // Add delay after wake up to give sensor time to stabilize
    delay(2000);

    Serial.println("PMS7003 sensor initialized");
}

bool PMS::readData()
{
    // Check if Serial2 is working properly
    if (!Serial2) {
        Serial.println("Serial2 not available, reinitializing...");
        Serial2.end();
        delay(100);
        begin();
        return false;
    }
    
    // Clear the buffer
    memset(buffer, 0, sizeof(buffer));

    // Wait for data from the sensor
    unsigned long timeout = millis();
    int idx = 0;

    // Wait for start characters (0x42, 0x4D)
    while (Serial2.available() < 1)
    {
        if (millis() - timeout > 3000)
        {
            Serial.println("Timeout waiting for sensor data");
            return false;
        }
        delay(10);
    }

    if (Serial2.read() != 0x42)
    {
        Serial.println("Invalid start character 1");
        return false;
    }

    timeout = millis();
    while (Serial2.available() < 1)
    {
        if (millis() - timeout > 1000)
        {
            Serial.println("Timeout waiting for second start character");
            return false;
        }
        delay(10);
    }

    if (Serial2.read() != 0x4D)
    {
        Serial.println("Invalid start character 2");
        return false;
    }

    // Read the next 30 bytes (32 total - 2 start bytes)
    buffer[0] = 0x42;
    buffer[1] = 0x4D;
    idx = 2;

    timeout = millis();
    while (idx < 32)
    {
        if (Serial2.available() > 0)
        {
            buffer[idx] = Serial2.read();
            idx++;
        }

        if (millis() - timeout > 3000)
        {
            Serial.println("Timeout reading sensor data");
            return false;
        }
    }

    // Check data integrity through checksum
    uint16_t checksum = buffer[30] * 256 + buffer[31];
    uint16_t calculatedChecksum = calculateChecksum(buffer, 30);

    if (checksum != calculatedChecksum)
    {
        Serial.println("Checksum mismatch");
        return false;
    }

    // Extract PM values
    pm1 = buffer[10] * 256 + buffer[11];
    pm2_5 = buffer[12] * 256 + buffer[13];
    pm10 = buffer[14] * 256 + buffer[15];

    Serial.println("PM1.0: " + String(pm1) + " μg/m³");
    Serial.println("PM2.5: " + String(pm2_5) + " μg/m³");
    Serial.println("PM10: " + String(pm10) + " μg/m³");

    return true;
}

void PMS::sleep()
{
    Serial2.write(CMD_SLEEP, sizeof(CMD_SLEEP));
    Serial.println("PMS7003 sensor set to sleep mode");
}

void PMS::wakeUp()
{
    Serial2.write(CMD_WAKEUP, sizeof(CMD_WAKEUP));
    Serial.println("PMS7003 sensor woken up");
}

int PMS::getPM1()
{
    return pm1;
}

int PMS::getPM2_5()
{
    return pm2_5;
}

int PMS::getPM10()
{
    return pm10;
}

uint16_t PMS::calculateChecksum(const uint8_t *data, size_t length)
{
    uint16_t sum = 0;
    for (size_t i = 0; i < length; i++)
    {
        sum += data[i];
    }
    return sum;
}
