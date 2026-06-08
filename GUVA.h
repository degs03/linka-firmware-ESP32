/**
 * GUVA.h - Header file for GUVA-S12D UV sensor library
 *
 * This file defines the class and functions for interfacing with the
 * analog GUVA-S12D UV sensor (SIG on an ADC1 pin, ~0-1V output).
 */

#ifndef GUVA_H
#define GUVA_H

#include <Arduino.h>
#include "config.h"

class GUVA
{
public:
    /**
     * Constructor
     */
    GUVA();

    /**
     * Initialize the GUVA-S12D sensor.
     * Sets the ADC attenuation to ADC_0db (~0-1.1V range), which gives the
     * highest resolution for the sensor's 0-1V output.
     */
    void begin();

    /**
     * Read the sensor voltage.
     * Averages 16 samples of analogReadMilliVolts() to reduce noise.
     * @return The averaged voltage in millivolts (stored as lastMv)
     */
    float readMv();

    /**
     * Convert the last read voltage to a UV index using a standard threshold
     * table, scaled by UV_CAL_FACTOR. Result is stored as lastUVIndex.
     * @return The UV index
     */
    float getUVIndex();

    /**
     * Get the last averaged voltage in millivolts
     * @return Last voltage reading in mV
     */
    float getLastMv();

    /**
     * Get the last computed UV index
     * @return Last UV index
     */
    float getLastUVIndex();

private:
    float lastMv;        // Last averaged voltage in mV
    float lastUVIndex;   // Last computed UV index
};

#endif // GUVA_H
