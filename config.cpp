/**
 * config.cpp - Implementation of global configuration variables
 * 
 * This file contains the actual definitions of the global variables
 * declared in config.h
 */

#include "config.h"

// API configuration with default values
char API_URL[128] = "https://api.airelib.re/api/v1/measurements";
char API_KEY[64] = "your api key here"; // Replace with your actual API key

// Sensor metadata with default values
char DESCRIPTION[64] = "your location here"; // Replace with your actual description
float LATITUDE = -27.3355932;
float LONGITUDE = -55.872550;