/**
 * config.h - Configuration parameters for ESP32 with PMS7003 firmware
 *
 * This file contains all the configuration parameters used by the firmware.
 */

#ifndef CONFIG_H
#define CONFIG_H

// API configuration - will be overwritten by values from config.json
extern char API_URL[128];
extern char API_KEY[64];

// PMS7003 pin configuration
#define PMS_RX_PIN 17 // GPIO pin connected to PMS7003 TX
#define PMS_TX_PIN 16 // GPIO pin connected to PMS7003 RX

// Sensor timing
#define WARM_UP_PERIOD 30000 // Warm-up period in milliseconds (30 seconds)
#define REPORT_PERIOD 120000 // Report period in milliseconds (120 seconds)

// Sensor metadata - will be overwritten by values from config.json
#define SENSOR_NAME "PMS7003"
#define SOURCE_NAME "ESP32"
extern char DESCRIPTION[64];
extern float LATITUDE;
extern float LONGITUDE;

#endif // CONFIG_H
