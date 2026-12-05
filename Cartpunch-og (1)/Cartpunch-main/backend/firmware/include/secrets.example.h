// =============================================================================
// CartPunch secrets - COPY this file to "secrets.h" and fill in your values.
// secrets.h is listed in .gitignore so it is never uploaded to GitHub.
// =============================================================================
#pragma once

// Your Wi-Fi (2.4 GHz only - the ESP32 cannot use 5 GHz)
#define WIFI_SSID "YOUR_WIFI_NAME"
#define WIFI_PASSWORD "YOUR_WIFI_PASSWORD"

// Firebase project (same project as the website: cartpunch-a2267)
// The web API key is not secret, it only identifies the project.
#define FIREBASE_API_KEY "AIzaSyAnpeLs7fpfkWIxdlqttvd9N_kQM1fss0E"
#define FIREBASE_DB_HOST "cartpunch-a2267-default-rtdb.asia-southeast1.firebasedatabase.app"

// The cart's OWN low-privilege login (create it in Firebase Console ->
// Authentication -> Users -> Add user). NEVER put the admin account here.
#define DEVICE_EMAIL "cart01@cartpunch.device"
#define DEVICE_PASSWORD "YOUR_CART_PASSWORD"

// Must match the value you put in Firebase at deviceAccounts/<uid>
#define DEVICE_ID "cart01"
#define DEVICE_NAME "cart01"
