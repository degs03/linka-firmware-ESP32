# LINKA ESP32 Firmware with PMS7003

ESP32 firmware for AireLibre.
It implements a captive portal with SPIFFS for WiFi and sensor configuration.

## Features

- PMS7003 sensor integration for PM1.0, PM2.5, and PM10 readings
- Captive portal for WiFi and sensor configuration
- Configuration stored in SPIFFS
- Automatic WiFi reconnection with fallback to AP mode
- API integration for sending sensor data
- Build marker to detect firmware changes and force reconfiguration

## Setup Instructions

### Installing the firmware

1. Clone this repository or download the source code
2. Open the project in Arduino IDE or PlatformIO
3. Install the required libraries:
   - WiFi
   - WebServer
   - DNSServer
   - EEPROM
   - ArduinoJson
   - HTTPClient
   - SPIFFS
   - Preferences
4. Upload the filesystem (SPIFFS):
   - Arduino IDE: Use "ESP32 Sketch Data Upload" tool
   - PlatformIO: Run the "Upload Filesystem Image" task
5. Upload the firmware to your ESP32

### Testing the firmware

1. After uploading the firmware, the ESP32 will automatically start in AP mode with SSID "LINKA-Setup-XXXX"
3. Your device should automatically open the captive portal, or you can navigate to 192.168.4.1, if dont open, type 192.168.4.1 in your browser
4. You'll see a configuration form with pre-loaded values for:
   - API URL (https://api.airelib.re/api/v1/measurements)
   - API Key -> Your api Key
   - Latitude 
   - Longitude 
   - Description 
5. Enter your WiFi credentials and adjust other settings if needed
6. Click "Save Configuration" - the ESP32 will attempt to connect to your WiFi
7. If connection is successful, it will start sending data to the API
8. If connection fails, it will return to AP mode for reconfiguration

### Resetting configuration

- Press and hold the BOOT button while powering on the ESP32 to clear WiFi credentials
- Any new firmware upload will automatically clear WiFi credentials and force reconfiguration

## Hardware Connections

- PMS7003 TX -> ESP32 GPIO17
- PMS7003 RX -> ESP32 GPIO16

## Debugging

Serial monitor is available at 115200 baud for debugging messages.