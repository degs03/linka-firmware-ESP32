/**
 * GUVA.cpp - Implementation file for GUVA-S12D UV sensor library
 *
 * This file implements the functions for interfacing with the GUVA-S12D
 * analog UV sensor.
 */

#include "GUVA.h"

GUVA::GUVA()
{
    lastMv = 0.0f;
    lastUVIndex = 0.0f;
}

void GUVA::begin()
{
    // ADC_0db gives ~0-1.1V range, maximum resolution for the 0-1V signal.
    analogSetPinAttenuation(GUVA_PIN, ADC_0db);

    Serial.println("GUVA-S12D UV sensor initialized");
}

float GUVA::readMv()
{
    // Average 16 samples to reduce noise
    uint32_t acc = 0;
    for (int i = 0; i < 16; i++)
    {
        acc += analogReadMilliVolts(GUVA_PIN);
        delay(5);
    }

    lastMv = acc / 16.0f;
    return lastMv;
}

float GUVA::getUVIndex()
{
    float mv = lastMv;

    // Standard GUVA-S12D voltage-to-UV-index threshold table
    const float t[12] = {50, 227, 318, 408, 503, 606, 696, 795, 881, 976, 1079, 1170};

    int i;
    for (i = 0; i < 12; i++)
    {
        if (mv < t[i]) break;
    }

    float uv = (i >= 11) ? 11.0f : mv / t[i] * (i + 1);

    // UV_CAL_FACTOR defaults to 1.0 (matches the standard table). Tune it to
    // correct the gain of this particular GUVA module if needed.
    lastUVIndex = uv * UV_CAL_FACTOR;
    return lastUVIndex;
}

float GUVA::getLastMv()
{
    return lastMv;
}

float GUVA::getLastUVIndex()
{
    return lastUVIndex;
}
