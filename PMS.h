/**
 * PMS.h - Header file for PMS7003 sensor library
 *
 * This file defines the class and functions for interfacing with the PMS7003 sensor.
 */

#ifndef PMS_H
#define PMS_H

#include <Arduino.h>
#include "config.h"

class PMS
{
public:
    /**
     * Constructor
     */
    PMS();

    /**
     * Initialize the PMS7003 sensor
     */
    void begin();

    /**
     * Read data from PMS7003 sensor
     * @return True if data was successfully read, false otherwise
     */
    bool readData();

    /**
     * Put the sensor to sleep
     */
    void sleep();

    /**
     * Wake the sensor up
     */
    void wakeUp();

    /**
     * Get PM1.0 value in μg/m³
     * @return PM1.0 value
     */
    int getPM1();

    /**
     * Get PM2.5 value in μg/m³
     * @return PM2.5 value
     */
    int getPM2_5();

    /**
     * Get PM10 value in μg/m³
     * @return PM10 value
     */
    int getPM10();

private:
    int pm1;      // PM1.0 value in μg/m³
    int pm2_5;    // PM2.5 value in μg/m³
    int pm10;     // PM10 value in μg/m³

    // Communication buffer
    uint8_t buffer[32];

    /**
     * Calculate checksum of PMS data
     * @param data The data array
     * @param length Length of the data array
     * @return The calculated checksum
     */
    uint16_t calculateChecksum(const uint8_t *data, size_t length);
};

#endif // PMS_H
