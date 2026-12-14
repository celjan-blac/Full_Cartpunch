// =============================================================================
// CartPunch firmware - hardware pins and behaviour settings
// =============================================================================
// Everything you may need to tweak lives in this file.
// Wi-Fi / Firebase passwords live in secrets.h (NOT in this file).
#pragma once

#define FIRMWARE_VERSION "1.0.0"

// -----------------------------------------------------------------------------
// PINS  (matches your breadboard wiring - see firmware/WIRING.md)
// -----------------------------------------------------------------------------
// Serial wires always CROSS: the other device's TX goes to the ESP32's RX.
//
// Your wiring:  Nextion TX wire -> D16 (ESP32 RX2),  Nextion RX wire -> D17 (ESP32 TX2)
// so the ESP32 LISTENS on 16 and TALKS on 17.
#define PIN_NEXTION_RX 16   // ESP32 receives here (Nextion TX wire)
#define PIN_NEXTION_TX 17   // ESP32 sends here    (Nextion RX wire)
#define NEXTION_BAUD 9600   // must match "baud=9600" in your HMI

// Your wiring:  GM65 RX wire -> D32,  GM65 TX wire -> D33
// If scans never appear in the Serial Monitor, swap these two numbers.
#define PIN_SCANNER_RX 33   // ESP32 receives here (GM65 TX wire)
#define PIN_SCANNER_TX 32   // ESP32 sends here    (GM65 RX wire)
#define SCANNER_BAUD 9600   // GM65 factory default

// microSD card module (optional BACKUP copy of finished sessions, SPI bus)
// Module pins:  CS -> D5,  SCK -> D18,  MOSI -> D23,  MISO ("MOSO") -> D19,
//               VCC -> 5 V rail,  GND -> GND
#define PIN_SD_CS 5
#define PIN_SD_SCK 18
#define PIN_SD_MOSI 23
#define PIN_SD_MISO 19

// Battery voltage divider: Battery+ -> 3 x 2.2k in series -> GPIO34 -> 1 x 2.2k -> GND
// Top = 6.6k, bottom = 2.2k  ->  pin voltage = battery / 4
#define PIN_BATTERY_ADC 34
#define BATTERY_DIVIDER_TOP_OHMS 6600
#define BATTERY_DIVIDER_BOTTOM_OHMS 2200
// 2S pack: 6.6 V = empty, 8.4 V = full
#define BATTERY_LOW_PERCENT 20

// -----------------------------------------------------------------------------
// BUDGET RULES
// -----------------------------------------------------------------------------
#define BUDGET_WARN_PERCENT 70        // "Budget Alert" page (new flow: 70%)
// New flow (Dec 2026): when the shopper skips the budget, use the separate
// "no budget" pages (waitingnb, scannb, viewcartnb, finalnb). Set to 0 only if
// your .tft does not have those pages yet (then the budget pages are used).
#define UI_NO_BUDGET_PAGES 1
// "No, skip for now" was removed from the getstart page (Dec 2026): a budget of
// 0 is refused, so every shopping session has a budget and the no-budget pages
// are never shown. Set to 1 to allow shopping without a budget again.
#define ALLOW_NO_BUDGET 0
#define MAX_BUDGET_PESOS 1000000      // reject silly inputs (P1,000,000)
#define MAX_CART_LINES 40             // different products in one cart
#define MAX_QTY_PER_LINE 99

// -----------------------------------------------------------------------------
// SESSION / INACTIVITY
// -----------------------------------------------------------------------------
// Spec said "initially 60 s". Testing showed 60 s closes carts of shoppers who
// are still walking between aisles, so the default is now 3 minutes.
// Set back to 60000UL / 50000UL for the original behaviour.
#define INACTIVITY_TIMEOUT_MS 180000UL
#define INACTIVITY_WARNING_MS 150000UL  // "Tap screen" warning after this long

// -----------------------------------------------------------------------------
// NEXTION TEXT LIMITS
// -----------------------------------------------------------------------------
// Long product names are cut to this many characters before being sent.
// In the Nextion Editor make txt_maxl of t_name / t_item0 / t_item1 /
// t_fitem0 / t_fitem1 at least this big.
#define NEXTION_NAME_MAX_CHARS 50

// Status bar (battery % + ONLINE/OFFLINE) drawn by the ESP32 itself, no HMI
// changes needed. Set to 0 if you add the status bar in the Nextion Editor
// instead (docs/NEXTION_STATUS_BAR.md).
#define NEXTION_STATUS_OVERLAY 0  // V2 HMI has its own status bar components
// -1 = draw the status text with built-in block letters (works with any HMI).
// Or use a font number from your HMI with the Serial command "nxfont 1".
#define NEXTION_STATUS_FONT -1

// -----------------------------------------------------------------------------
// CLOUD (Firebase) TIMING
// -----------------------------------------------------------------------------
#define WIFI_RETRY_INTERVAL_MS 8000UL       // rejoin Wi-Fi this often while disconnected
                                            // (joining takes 2-6 s, so not much lower)
#define HEARTBEAT_INTERVAL_MS 10000UL       // device status upload (website Online/Offline)
#define PRODUCT_CHECK_INTERVAL_MS 10000UL   // look for admin product changes (10 s).
                                            // Only reads productsMeta/version (a few bytes);
                                            // the full list downloads only when it changed.
#define INTERNET_CHECK_INTERVAL_MS 10000UL  // ask Firebase if no server answered this long
#define HTTP_TIMEOUT_MS 6000                // no answer by then = request failed
#define PRODUCT_PAGE_SIZE 100               // products downloaded per request
#define MAX_PRODUCTS 6000
#define SEARCH_RESULTS_MAX 30          // Search Results page: at most this many matches

// Firebase database paths (must match the website)
#define FB_PATH_PRODUCTS "products"
#define FB_PATH_PRODUCTS_VERSION "productsMeta/version"
#define FB_PATH_DEVICES "devices"
#define FB_PATH_CARTS "carts"          // website "Smart Carts" page reads carts/<id>/status
#define FB_PATH_SESSIONS "sessions"
