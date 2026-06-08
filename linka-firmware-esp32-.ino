/**
 * Firmware ESP32 with PMS7003 and API Integration
 *
 */

#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <EEPROM.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <time.h>
#include <FS.h>
#include <SPIFFS.h>
#include <Preferences.h>
#include "PMS.h"
#include "GUVA.h"
#include "config.h"

// WiFi configuration
String ssid = "";
String password = "";

// Captive Portal
WebServer server(80);
DNSServer dnsServer;
const byte DNS_PORT = 53;
bool portalRunning = false;
IPAddress apIP(192, 168, 4, 1);

// Sensor state
bool sensorWarmedUp = false;
unsigned long warmUpStartTime = 0;
unsigned long lastReportTime = 0;

// PMS7003 Sensor
PMS pms;

// GUVA-S12D UV Sensor
GUVA guva;

// Build marker to detect firmware changes
#define BUILD_ID __DATE__ " " __TIME__
String currentBuildId = BUILD_ID;
Preferences preferences;

// Define pin for reset button
#define RESET_BUTTON_PIN 0  // BOOT/GPIO0 button on most ESP32 boards

// Forward declarations
void handleRoot();
void handleConfigure();
void handleGetConfig();
void handleHealth();
void handleNotFound();
String getContentType(String filename);
void serveFile(String path, bool isCompressed = false);
void setupDefaultConfig();
bool loadCredentials();
void clearWiFiCredentials();
void loadConfigFromJson();
void connectToWiFi();
void startCaptivePortal();
String createJsonData(bool includeUV);
void sendDataToAPI(const char* url, const char* key, String json);
String getFallbackHtml();
void printSensorData();
void checkSPIFFSContent();

void setup()
{
    Serial.begin(115200);
    Serial.println("\nInitializing ESP32 Firmware...");
    Serial.println("Build ID: " + String(BUILD_ID));

    // Configure reset button pin
    pinMode(RESET_BUTTON_PIN, INPUT_PULLUP);

    // Initialize preferences
    preferences.begin("linka", false);

    // Initialize SPIFFS
    if (!SPIFFS.begin(true)) {
        Serial.println("SPIFFS mount failed! Formatting...");
        SPIFFS.format();
        if (!SPIFFS.begin()) {
            Serial.println("SPIFFS mount failed after formatting!");
            return;
        }
    }
    Serial.println("SPIFFS mounted successfully");

    checkSPIFFSContent();

    // Check if firmware has changed
    String storedBuildId = preferences.getString("build_id", "");
    if (storedBuildId != currentBuildId) {
        Serial.println("New firmware detected. Clearing WiFi credentials.");
        preferences.remove("wifi_ssid");
        preferences.remove("wifi_pass");
        preferences.putString("build_id", currentBuildId);
        
        // Initialize config with default values
        setupDefaultConfig();
    }

    // Check if reset button is pressed during boot
    if (digitalRead(RESET_BUTTON_PIN) == LOW) {
        Serial.println("Reset button detected! Clearing WiFi credentials...");
        clearWiFiCredentials();
        delay(1000);
    }

    // Check if WiFi credentials exist in preferences
    if (!loadCredentials())
    {
        // If not, start captive portal
        startCaptivePortal();
    }
    else
    {
        // If yes, try to connect to WiFi
        connectToWiFi();
    }

    // Initialize the PMS7003 sensor
    pms.begin();

    // Initialize the GUVA-S12D UV sensor
    guva.begin();

    // Start warm-up timer
    warmUpStartTime = millis();
    Serial.println("Sensor warming up for " + String(WARM_UP_PERIOD / 1000) + " seconds...");
}

void loop()
{
    // Handle DNS requests if portal is running
    if (portalRunning)
    {
        dnsServer.processNextRequest();
        server.handleClient();
        return;
    }

    // Check if WiFi is connected
    if (WiFi.status() != WL_CONNECTED)
    {
        Serial.println("WiFi disconnected. Trying to reconnect...");
        connectToWiFi();
        delay(5000);
        return;
    }

    // Check if sensor has finished warming up
    if (!sensorWarmedUp)
    {
        if (millis() - warmUpStartTime > WARM_UP_PERIOD)
        {
            sensorWarmedUp = true;
            Serial.println("Sensor warm-up complete!");
        }
        else
        {
            delay(1000);
            return;
        }
    }

    // Check if it's time to read sensor data and report
    unsigned long currentTime = millis();
    if (currentTime - lastReportTime > REPORT_PERIOD || lastReportTime == 0)
    {
        Serial.println("Reading sensor data...");

        // Request sensor to read data
        if (pms.readData())
        {
            // Read the UV sensor
            guva.readMv();
            guva.getUVIndex();

            // Print sensor data
            printSensorData();

            // Build the AireLibre payload (PM only - its schema has no "uv")
            String airelibreJson = createJsonData(false);

            if (airelibreJson.length() == 0)
            {
                // No valid NTP time yet: skip this cycle instead of sending a
                // fake timestamp. lastReportTime is not advanced, so it retries.
                Serial.println("No valid time yet, skipping report.");
            }
            else
            {
                // Send to AireLibre
                sendDataToAPI(API_URL, API_KEY, airelibreJson);

                // Send to the user-owned backend (PM + uv), if configured
                if (strlen(API_URL_LOCAL) > 0)
                {
                    String localJson = createJsonData(true);
                    sendDataToAPI(API_URL_LOCAL, API_KEY_LOCAL, localJson);
                }

                lastReportTime = currentTime;
            }
        }
        else
        {
            Serial.println("Failed to read data from PMS7003 sensor.");
        }
    }

    delay(1000);
}

/**
 * Connect to WiFi with stored credentials
 */
void connectToWiFi()
{
    Serial.println("Connecting to WiFi: " + ssid);

    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid.c_str(), password.c_str());

    // Set timeout for WiFi connection
    int timeout = 40; // 20 seconds (40 * 500ms)
    int attempts = 0;
    while (WiFi.status() != WL_CONNECTED && attempts < timeout)
    {
        delay(500);
        Serial.print(".");
        attempts++;
    }

    if (WiFi.status() == WL_CONNECTED)
    {
        Serial.println("\nWiFi connected!");
        Serial.println("IP address: " + WiFi.localIP().toString());

        // Configure time
        configTime(0, 0, "pool.ntp.org");
    }
    else
    {
        Serial.println("\nFailed to connect to WiFi.");
        startCaptivePortal();
    }
}

/**
 * Start captive portal for WiFi configuration
 */
void startCaptivePortal()
{
    Serial.println("Starting Captive Portal...");

    // Generate a unique SSID with the last 4 characters of the MAC address
    String macAddr = WiFi.macAddress();
    String macTail = macAddr.substring(macAddr.length() - 5);
    macTail.replace(":", "");
    String apSsid = "LINKA-Setup-" + macTail;
    
    // Disconnect any previous WiFi connection and clear modes
    WiFi.disconnect(true);
    delay(500);
    
    // Configure access point
    WiFi.mode(WIFI_AP);
    WiFi.softAPConfig(apIP, apIP, IPAddress(255, 255, 255, 0));
    
    // Start AP without password
    if(WiFi.softAP(apSsid.c_str())) {
        Serial.println("AP started successfully");
    } else {
        Serial.println("AP failed to start!");
    }
    
    Serial.print("AP IP address: ");
    Serial.println(WiFi.softAPIP());

    // Start DNS server for captive portal - respond to all domains
    dnsServer.setErrorReplyCode(DNSReplyCode::NoError);
    if(dnsServer.start(DNS_PORT, "*", apIP)) {
        Serial.println("DNS Server started");
    } else {
        Serial.println("DNS Server failed to start!");
    }

    // Setup web server routes with more captive portal endpoints
    server.on("/", HTTP_GET, handleRoot);
    server.on("/configure", HTTP_POST, handleConfigure);
    server.on("/config", HTTP_GET, handleGetConfig);
    server.on("/health", HTTP_GET, handleHealth);
    
    // Add more captive portal detection URLs for different devices
    server.on("/generate_204", HTTP_GET, handleRoot);  // Android/Chrome OS
    server.on("/gen_204", HTTP_GET, handleRoot);       // Android alternate
    server.on("/ncsi.txt", HTTP_GET, handleRoot);      // Windows
    server.on("/connecttest.txt", HTTP_GET, handleRoot); // Windows
    server.on("/redirect", HTTP_GET, handleRoot);      // Windows
    server.on("/hotspot-detect.html", HTTP_GET, handleRoot); // iOS/macOS
    server.on("/canonical.html", HTTP_GET, handleRoot); // Ubuntu
    server.on("/success.txt", HTTP_GET, handleRoot);   // Others
    server.on("/fwlink", HTTP_GET, handleRoot);        // Microsoft captive portal
    
    // Serve files from SPIFFS with proper MIME types
    server.onNotFound(handleNotFound);
    
    // Start server with higher timeout
    server.begin();

    portalRunning = true;
    Serial.println("Captive Portal started with SSID: " + apSsid);
    Serial.println("Navigate to 192.168.4.1");
}

/**
 * Setup default config values
 */
void setupDefaultConfig() {
    DynamicJsonDocument doc(1024);
    doc["api_url"] = "https://api.airelib.re/api/v1/measurements";
    doc["api_key"] = "318c833ae0da4ee6b0389eb8b8402043";
    // Pre-filled with the user's local backend (PC on the LAN). The API key is
    // left empty on purpose and must be entered through the captive portal.
    doc["api_url_local"] = "http://192.168.100.11:8000/api/v1/measurements";
    doc["api_key_local"] = "";
    doc["latitude"] = -27.3355932;
    doc["longitude"] = -55.872550;
    doc["description"] = "Encarnacion-Playa San Jose";
    
    File configFile = SPIFFS.open("/config.json", "w");
    if (!configFile) {
        Serial.println("Failed to open config file for writing");
        return;
    }
    
    if (serializeJson(doc, configFile) == 0) {
        Serial.println("Failed to write to config file");
    } else {
        Serial.println("Default config saved to /config.json");
    }
    
    configFile.close();
}

/**
 * Handle root path in captive portal
 */
void handleRoot()
{
    // Serve index.html from SPIFFS
    if (SPIFFS.exists("/index.html.gz")) {
        // Check if compressed version exists
        File file = SPIFFS.open("/index.html.gz", "r");
        if (file) {
            server.sendHeader("Content-Encoding", "gzip");
            server.streamFile(file, "text/html");
            file.close();
            return;
        }
    }
    
    if (SPIFFS.exists("/index.html")) {
        File file = SPIFFS.open("/index.html", "r");
        if (file) {
            server.streamFile(file, "text/html");
            file.close();
            return;
        }
    }
    
    // If file doesn't exist or can't be opened, use fallback
    server.send(200, "text/html", getFallbackHtml());
}

/**
 * Handle serving files from SPIFFS
 */
void handleNotFound() {
    String path = server.uri();
    Serial.println("Request for: " + path);
    
    // Serve files from SPIFFS with appropriate MIME types
    if (SPIFFS.exists(path)) {
        serveFile(path);
        return;
    } 
    
    // Check for compressed version
    if (SPIFFS.exists(path + ".gz")) {
        serveFile(path + ".gz", true);
        return;
    }
    
    // For captive portal functionality - redirect to root
    // Use HTTP redirect for better compatibility
    server.sendHeader("Location", "http://192.168.4.1/", true);
    server.send(302, "text/plain", "");
}

/**
 * Serve a file from SPIFFS with the correct MIME type
 */
void serveFile(String path, bool isCompressed) {
    String contentType = getContentType(path);
    
    File file = SPIFFS.open(path, "r");
    if (file) {
        if (isCompressed) {
            server.sendHeader("Content-Encoding", "gzip");
        }
        server.streamFile(file, contentType);
        file.close();
    } else {
        server.send(500, "text/plain", "Failed to open file");
    }
}

/**
 * Get the MIME type for a file based on extension
 */
String getContentType(String filename) {
    if (filename.endsWith(".html") || filename.endsWith(".html.gz")) {
        return "text/html";
    } else if (filename.endsWith(".css") || filename.endsWith(".css.gz")) {
        return "text/css";
    } else if (filename.endsWith(".js") || filename.endsWith(".js.gz")) {
        return "application/javascript";
    } else if (filename.endsWith(".json") || filename.endsWith(".json.gz")) {
        return "application/json";
    } else if (filename.endsWith(".png")) {
        return "image/png";
    } else if (filename.endsWith(".jpg") || filename.endsWith(".jpeg")) {
        return "image/jpeg";
    } else if (filename.endsWith(".ico")) {
        return "image/x-icon";
    }
    return "text/plain";
}

/**
 * Handle WiFi configuration form submission
 */
void handleConfigure()
{
    if (server.method() != HTTP_POST)
    {
        server.send(405, "text/plain", "Method Not Allowed");
        return;
    }

    ssid = server.arg("ssid");
    password = server.arg("password");
    
    // Get config parameters
    String apiUrl = server.arg("api_url");
    String apiKey = server.arg("api_key");
    String apiUrlLocal = server.arg("api_url_local");
    String apiKeyLocal = server.arg("api_key_local");
    String latitude = server.arg("latitude");
    String longitude = server.arg("longitude");
    String description = server.arg("description");

    // URLs must not contain whitespace: a stray space or line break (e.g. from
    // pasting on a phone) would produce a malformed HTTP request line.
    apiUrl.trim();      apiUrl.replace(" ", "");      apiUrl.replace("\r", "");      apiUrl.replace("\n", "");
    apiUrlLocal.trim(); apiUrlLocal.replace(" ", ""); apiUrlLocal.replace("\r", ""); apiUrlLocal.replace("\n", "");

    if (ssid.length() > 0)
    {
        Serial.println("Received new WiFi credentials:");
        Serial.println("SSID: " + ssid);
        Serial.println("Password: [REDACTED]");
        
        Serial.println("Received new configuration:");
        Serial.println("API URL: " + apiUrl);
        Serial.println("API Key: [REDACTED]");
        Serial.println("Local API URL: " + apiUrlLocal);
        Serial.println("Local API Key: [REDACTED]");
        Serial.println("Latitude: " + latitude);
        Serial.println("Longitude: " + longitude);
        Serial.println("Description: " + description);

        // Save WiFi credentials to preferences
        preferences.putString("wifi_ssid", ssid);
        preferences.putString("wifi_pass", password);
        
        // Save other config to JSON file
        DynamicJsonDocument doc(1024);
        doc["api_url"] = apiUrl;
        doc["api_key"] = apiKey;
        doc["api_url_local"] = apiUrlLocal;
        doc["api_key_local"] = apiKeyLocal;
        doc["latitude"] = latitude.toFloat();
        doc["longitude"] = longitude.toFloat();
        doc["description"] = description;
        
        File configFile = SPIFFS.open("/config.json", "w");
        if (configFile) {
            if (serializeJson(doc, configFile) == 0) {
                Serial.println("Failed to write config to file");
            }
            configFile.close();
        }

        String response = "<!DOCTYPE html><html><head>";
        response += "<meta name='viewport' content='width=device-width, initial-scale=1.0'>";
        response += "<title>Configuration Saved</title>";
        response += "<style>body{font-family:Arial,sans-serif;text-align:center;padding:20px;background:#f5f5f5;}";
        response += "h1{color:#0066cc;}";
        response += ".container{max-width:400px;margin:0 auto;background:white;padding:20px;border-radius:5px;box-shadow:0 2px 10px rgba(0,0,0,0.1);}";
        response += "</style></head><body>";
        response += "<div class='container'>";
        response += "<h1>Configuration Saved</h1>";
        response += "<p>The ESP32 will now attempt to connect to the WiFi network.</p>";
        response += "<p>If the connection is successful, this captive portal will be disabled.</p>";
        response += "<p>If the connection fails, the portal will be available again.</p>";
        response += "</div></body></html>";

        server.send(200, "text/html", response);

        // Stop the portal and try to connect
        delay(3000);
        portalRunning = false;
        server.stop();
        dnsServer.stop();
        
        // Load config values into the system
        loadConfigFromJson();
        
        connectToWiFi();
    }
    else
    {
        server.send(400, "text/plain", "Invalid SSID");
    }
}

/**
 * Load WiFi credentials from preferences
 */
bool loadCredentials()
{
    ssid = preferences.getString("wifi_ssid", "");
    password = preferences.getString("wifi_pass", "");

    if (ssid.length() > 0)
    {
        Serial.println("WiFi credentials loaded from preferences");
        Serial.println("SSID: " + ssid);
        Serial.println("Password: [REDACTED]");
        
        // Also load config from JSON
        loadConfigFromJson();
        
        return true;
    }

    return false;
}

/**
 * Clear WiFi credentials from preferences
 */
void clearWiFiCredentials() {
    preferences.remove("wifi_ssid");
    preferences.remove("wifi_pass");
    
    Serial.println("WiFi credentials cleared from preferences");
    
    // Restart ESP32
    ESP.restart();
}

/**
 * Load configuration from JSON file
 */
void loadConfigFromJson() {
    if (SPIFFS.exists("/config.json")) {
        File configFile = SPIFFS.open("/config.json", "r");
        if (configFile) {
            DynamicJsonDocument doc(1024);
            DeserializationError error = deserializeJson(doc, configFile);
            if (!error) {
                // If config values are found, update global defines
                if (doc.containsKey("api_url")) {
                    strlcpy(API_URL, doc["api_url"] | "https://api.airelib.re/api/v1/measurements", sizeof(API_URL));
                }
                
                if (doc.containsKey("api_key")) {
                    strlcpy(API_KEY, doc["api_key"] | "318c833ae0da4ee6b0389eb8b8402043", sizeof(API_KEY));
                }

                if (doc.containsKey("api_url_local")) {
                    strlcpy(API_URL_LOCAL, doc["api_url_local"] | "", sizeof(API_URL_LOCAL));
                }

                if (doc.containsKey("api_key_local")) {
                    strlcpy(API_KEY_LOCAL, doc["api_key_local"] | "", sizeof(API_KEY_LOCAL));
                }

                if (doc.containsKey("latitude")) {
                    LATITUDE = doc["latitude"] | -27.3355932;
                }
                
                if (doc.containsKey("longitude")) {
                    LONGITUDE = doc["longitude"] | -55.872550;
                }
                
                if (doc.containsKey("description")) {
                    strlcpy(DESCRIPTION, doc["description"] | "Encar-Playa", sizeof(DESCRIPTION));
                }
                
                Serial.println("Loaded configuration from /config.json");
            } else {
                Serial.println("Failed to parse JSON config");
            }
            configFile.close();
        }
    } else {
        Serial.println("No config file found, using defaults");
        setupDefaultConfig();
    }
}

/**
 * Handle GET /config endpoint
 */
void handleGetConfig() {
    DynamicJsonDocument doc(1024);
    
    // Read current config values
    if (SPIFFS.exists("/config.json")) {
        File configFile = SPIFFS.open("/config.json", "r");
        if (configFile) {
            DeserializationError error = deserializeJson(doc, configFile);
            if (error) {
                Serial.println("Failed to read config file");
            }
            configFile.close();
        }
    } else {
        // Use current global values
        doc["api_url"] = API_URL;
        doc["api_key"] = API_KEY;
        doc["api_url_local"] = API_URL_LOCAL;
        doc["api_key_local"] = API_KEY_LOCAL;
        doc["latitude"] = LATITUDE;
        doc["longitude"] = LONGITUDE;
        doc["description"] = DESCRIPTION;
    }
    
    // Add WiFi SSID but not password
    doc["wifi_ssid"] = ssid;
    
    String response;
    serializeJson(doc, response);
    
    server.send(200, "application/json", response);
}

/**
 * Handle GET /health endpoint
 */
void handleHealth() {
    DynamicJsonDocument doc(256);
    
    doc["uptime"] = millis() / 1000;
    doc["wifi_status"] = WiFi.status();
    doc["ip"] = WiFi.localIP().toString();
    doc["rssi"] = WiFi.RSSI();
    doc["sensor_warmed_up"] = sensorWarmedUp;
    
    String response;
    serializeJson(doc, response);
    
    server.send(200, "application/json", response);
}

/**
 * Create JSON data for API
 */
String createJsonData(bool includeUV)
{
    // Load current config values
    loadConfigFromJson();

    // Get current time. If NTP time is not available, skip this measurement
    // instead of sending a stale, hardcoded timestamp.
    struct tm timeinfo;
    if (!getLocalTime(&timeinfo))
    {
        Serial.println("Failed to obtain time");
        return "";
    }

    char timestamp[30];
    strftime(timestamp, sizeof(timestamp), "%Y-%m-%dT%H:%M:%S.000Z", &timeinfo);

    // Create JSON data. PM values are always included; "uv" is added only for
    // the user-owned backend (AireLibre's schema has no "uv" field).
    String json = "[{";
    json += "\"sensor\": \"" + String(SENSOR_NAME) + "\", ";
    json += "\"source\": \"" + String(SOURCE_NAME) + "\", ";
    json += "\"description\": \"" + String(DESCRIPTION) + "\", ";
    json += "\"pm1dot0\": " + String(pms.getPM1()) + ", ";
    json += "\"pm2dot5\": " + String(pms.getPM2_5()) + ", ";
    json += "\"pm10\": " + String(pms.getPM10()) + ", ";
    if (includeUV)
    {
        json += "\"uv\": " + String(guva.getLastUVIndex(), 2) + ", ";
    }
    json += "\"longitude\": " + String(LONGITUDE, 6) + ", ";
    json += "\"latitude\": " + String(LATITUDE, 6) + ", ";
    json += "\"recorded\": \"" + String(timestamp) + "\" ";
    json += "}]";

    return json;
}

/**
 * Send data to API
 */
void sendDataToAPI(const char* url, const char* key, String json)
{
    Serial.println("Sending data to API: " + String(url));
    Serial.println(json);

    HTTPClient http;
    http.begin(url);
    http.addHeader("Content-Type", "application/json");

    http.addHeader("X-API-Key", String(key));

    // http.addHeader("Authorization", "Bearer " + String(key));

    int httpResponseCode = http.POST(json);

    if (httpResponseCode == 200)
    {
        Serial.println("Data sent successfully! Response code: " + String(httpResponseCode));
    }
    else
    {
        Serial.println("Error sending data. Response code: " + String(httpResponseCode));
        String response = http.getString();
        Serial.println("Response: " + response);

        // Show URL for diagnostics
        Serial.println("API URL: " + String(url));
        Serial.println("API Key used: [REDACTED]");
    }

    http.end();
}

/**
 * Get fallback HTML for the captive portal
 */
String getFallbackHtml()
{
    // This is used only if index.html is not found in SPIFFS
    String html = "<!DOCTYPE html><html><head>";
    html += "<meta name='viewport' content='width=device-width, initial-scale=1.0'>";
    html += "<title>ESP32 Configuration</title>";
    html += "<style>";
    html += "body{font-family:Arial,sans-serif;text-align:center;padding:20px;background:#f5f5f5;}";
    html += "h1{color:#0066cc;}";
    html += ".container{max-width:400px;margin:0 auto;background:white;padding:20px;border-radius:8px;box-shadow:0 2px 10px rgba(0,0,0,0.1);}";
    html += "input[type=text],input[type=password]{width:100%;padding:10px;margin:8px 0;display:inline-block;border:1px solid #ccc;border-radius:4px;box-sizing:border-box;}";
    html += "label{text-align:left;display:block;margin-top:10px;font-weight:bold;}";
    html += "button{background-color:#0066cc;color:white;padding:12px 20px;margin:15px 0;border:none;border-radius:4px;cursor:pointer;width:100%;}";
    html += "button:hover{background-color:#004080;}";
    html += "</style>";
    html += "</head><body>";
    html += "<div class='container'>";
    html += "<h1>ESP32 Configuration</h1>";
    html += "<form action='/configure' method='post'>";
    html += "<label for='ssid'>WiFi Network Name (SSID):</label>";
    html += "<input type='text' id='ssid' name='ssid' required>";
    html += "<label for='password'>WiFi Password:</label>";
    html += "<input type='password' id='password' name='password'>";
    html += "<label for='api_url'>API URL:</label>";
    html += "<input type='text' id='api_url' name='api_url' value='" + String(API_URL) + "'>";
    html += "<label for='api_key'>API Key:</label>";
    html += "<input type='password' id='api_key' name='api_key' value='" + String(API_KEY) + "'>";
    html += "<label for='api_url_local'>Local Backend - API URL:</label>";
    html += "<input type='text' id='api_url_local' name='api_url_local' value='" + String(API_URL_LOCAL) + "'>";
    html += "<label for='api_key_local'>Local Backend - API Key:</label>";
    html += "<input type='password' id='api_key_local' name='api_key_local' value='" + String(API_KEY_LOCAL) + "'>";
    html += "<label for='latitude'>Latitude:</label>";
    html += "<input type='text' id='latitude' name='latitude' value='" + String(LATITUDE, 6) + "'>";
    html += "<label for='longitude'>Longitude:</label>";
    html += "<input type='text' id='longitude' name='longitude' value='" + String(LONGITUDE, 6) + "'>";
    html += "<label for='description'>Description:</label>";
    html += "<input type='text' id='description' name='description' value='" + String(DESCRIPTION) + "'>";
    html += "<button type='submit'>Save Configuration</button>";
    html += "</form>";
    html += "</div>";
    html += "</body></html>";
    return html;
}

/**
 * Print sensor data to Serial Monitor
 */
void printSensorData()
{
    Serial.println("PM1.0: " + String(pms.getPM1()) + " μg/m³");
    Serial.println("PM2.5: " + String(pms.getPM2_5()) + " μg/m³");
    Serial.println("PM10: " + String(pms.getPM10()) + " μg/m³");
    Serial.println("UV: " + String(guva.getLastUVIndex(), 2) + " (" + String(guva.getLastMv(), 0) + " mV)");
}

/**
 * Check and print SPIFFS content
 */
void checkSPIFFSContent() {
    Serial.println("SPIFFS content:");
    File root = SPIFFS.open("/");
    File file = root.openNextFile();
    while(file) {
        Serial.print("  ");
        Serial.print(file.name());
        Serial.print(" - ");
        Serial.println(file.size());
        file = root.openNextFile();
    }
    
    // Specifically check for index.html
    if(SPIFFS.exists("/index.html")) {
        Serial.println("index.html exists");
    } else {
        Serial.println("WARNING: index.html not found!");
    }
}
