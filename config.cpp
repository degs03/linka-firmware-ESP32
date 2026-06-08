/**
 * config.cpp - Implementation of global configuration variables
 * 
 * This file contains the actual definitions of the global variables
 * declared in config.h
 */

#include "config.h"

// API configuration with default values
char API_URL[128] = "https://api.airelib.re/api/v1/measurements";
char API_KEY[64] = "318c833ae0da4ee6b0389eb8b8402043";

// Second backend (user-owned) - empty by default, configured via portal
char API_URL_LOCAL[128] = "";
char API_KEY_LOCAL[64] = "";

// Sensor metadata with default values
char DESCRIPTION[64] = "Encarnacion-Playa San Jose";
float LATITUDE = -27.3355932;
float LONGITUDE = -55.872550;