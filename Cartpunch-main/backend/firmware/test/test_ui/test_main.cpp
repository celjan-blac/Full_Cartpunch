// Runs the REAL shopping logic (src/ui.cpp) on a PC with a fake screen,
// fake product list and fake storage. Run with:  pio test -e native
#include <unity.h>

#include <map>
#include <string>
#include <vector>

#include "../../src/ui.cpp"  // include the real code so internal functions are testable

uint32_t g_fakeMillis = 1000;
FakeSerial Serial;

// ---------------- fake Nextion: remembers every instruction -----------------
static std::vector<std::string> nx;
void NextionDisplay::begin() {}
bool NextionDisplay::poll(char*, size_t, bool*, int32_t*) { return false; }
void NextionDisplay::page(const char* n) { nx.push_back(std::string("page ") + n); }
void NextionDisplay::setText(const char* o, const char* t, size_t) { nx.push_back(std::string(o) + ".txt=" + t); }
void NextionDisplay::setVal(const char* o, int32_t v) { nx.push_back(std::string(o) + ".val=" + std::to_string(v)); }
void NextionDisplay::setVisible(const char* o, bool v) { nx.push_back(std::string("vis ") + o + (v ? ",1" : ",0")); }
void NextionDisplay::raw(const char* i) { nx.push_back(i); }
void NextionDisplay::keepAlive() {}
bool NextionDisplay::alive() const { return true; }
const char* NextionDisplay::currentPage() const { return "wait_scan"; }
bool NextionDisplay::takeRestart() { return false; }
bool BarcodeScanner::poll(char*, size_t) { return false; }
const char* BarcodeScanner::status() const { return "Ready"; }
int32_t BatteryMonitor::millivolts() const { return 8000; }
int16_t BatteryMonitor::percent() const { return 80; }
NextionDisplay nextion;
BarcodeScanner scanner;
BatteryMonitor battery;

// ---------------- fake product list ----------------------------------------
static std::map<std::string, std::pair<std::string, int32_t>> products = {
    {"111", {"Corn", 3000}}, {"222", {"Cheese Ring", 2000}}, {"333", {"Coffee", 5000}}};
bool ProductDB::findByBarcode(const char* b, ProductRecord* out) {
  auto it = products.find(b);
  if (it == products.end()) return false;
  memset(out, 0, sizeof(*out));
  cpCopy(out->barcode, sizeof(out->barcode), b);
  cpCopy(out->name, sizeof(out->name), it->second.first.c_str());
  out->priceC = it->second.second;
  return true;
}
bool ProductDB::findByName(const char* t, ProductRecord* out) {
  for (auto& p : products)
    if (strcasestr(p.second.first.c_str(), t)) return findByBarcode(p.first.c_str(), out);
  return false;
}
int ProductDB::searchByName(const char* t, ProductRecord* out, int max) {
  int n = 0;  // starts-with first, then contains (like the real one)
  for (int pass = 0; pass < 2; pass++)
    for (auto& p : products) {
      const char* hit = strcasestr(p.second.first.c_str(), t);
      if (hit && (hit == p.second.first.c_str()) == (pass == 0) && n < max)
        findByBarcode(p.first.c_str(), &out[n++]);
    }
  return strlen(t) < 2 ? 0 : n;
}
uint32_t ProductDB::count() { return products.size(); }
bool ProductDB::ok() { return true; }
String ProductDB::sourceVersion() { return "test"; }
ProductDB productDb;

// ---------------- fake storage + cloud --------------------------------------
static std::string sessionFile;
static std::map<std::string, std::string> queue;
static std::string lastPublished;
bool storageOk() { return true; }
bool storageSaveSession(const String& j) { sessionFile = j; return true; }
bool storageLoadSession(String& j) { j = sessionFile; return !j.empty(); }
void storageDeleteSession() { sessionFile.clear(); }
void storageSetAsideSession() { sessionFile.clear(); }
bool storageQueueAdd(const char* id, const String& j) { queue[id] = j; return true; }
void storageLog(const char* f, ...) {}
void cloudPublishSession(const String& j) { lastPublished = j; }
static int sdBackups = 0;
void sdBackupSession(const char*, const String&) { sdBackups++; }
void cloudRequestProductSync() {}
void cloudNotifyQueue() {}
CloudStatus cloudGetStatus() { CloudStatus c; c.wifi = true; return c; }
uint64_t cloudEpochMs() { return 0; }
void deviceStatusSet(const DeviceStatus&) {}

// ---------------- helpers ----------------------------------------------------
static bool sent(const std::string& s) {
  for (auto& x : nx) if (x == s) return true;
  return false;
}
static void cmd(const char* c) { nx.clear(); handleCommand(c, false, 0); }
static void scan(const char* b) { nx.clear(); handleCode(b, false); }
static JsonDocument published() {
  JsonDocument d;
  deserializeJson(d, lastPublished);
  return d;
}

void setUp() {
  allowNoBudget = true;  // most tests below still cover the no-budget pages
  sessionActive = false;
  cart.clear();
  sessionFile.clear();
  queue.clear();
  page = Page::Unknown;
  pending.kind = PendingKind::None;
  listOffset = 0;
  scanUndo.active = false;
  resultCount = 0;
  editReturn = Page::Cart;
  g_fakeMillis += 1000;
  lastActivityMs = g_fakeMillis;
}
void tearDown() {}

// Budget P100. The Budget Alert (70%) waits until "Add to Cart" is tapped.
static void test_budget_flow_and_70_alert() {
  cmd("BUDGET:100");
  TEST_ASSERT_TRUE(sessionActive);
  TEST_ASSERT_TRUE(sent("page waiting"));
  TEST_ASSERT_TRUE(sent("g_bud=100"));
  TEST_ASSERT_TRUE(sent("tsetbud.txt=100.00"));  // Ready to scan: "of P100.00 budget"
  TEST_ASSERT_TRUE(sent("tremain.txt=100.00"));
  TEST_ASSERT_TRUE(sent("jspent.val=0"));
  scan("111");
  TEST_ASSERT_TRUE(sent("page scandetect"));
  TEST_ASSERT_TRUE(sent("xprice.val=3000"));
  TEST_ASSERT_TRUE(sent("tname.txt=Corn"));
  TEST_ASSERT_TRUE(sent("tbarcode.txt=111"));
  TEST_ASSERT_TRUE(sent("nqty.val=1"));
  TEST_ASSERT_TRUE(sent("tremain.txt=70.00"));   // Budget left after adding
  TEST_ASSERT_TRUE(sent("xleft.val=7000"));       // (Xfloat version on the team HMI)
  cmd("ADD_CONFIRM");                            // Add to Cart
  TEST_ASSERT_TRUE(sent("page waiting"));
  TEST_ASSERT_TRUE(sent("xtotal.val=3000"));     // Spent
  TEST_ASSERT_TRUE(sent("ncount.val=1"));
  TEST_ASSERT_TRUE(sent("titems.txt=1"));
  TEST_ASSERT_TRUE(sent("jspent.val=30"));
  scan("222");
  cmd("ADD_CONFIRM");
  scan("111");  // same product again -> qty 2, total 80 = past 70%
  TEST_ASSERT_EQUAL(8000, cart.totalC());
  TEST_ASSERT_TRUE(sent("page yellowwarn"));      // Budget Alert right away
  TEST_ASSERT_TRUE(sent("tsetbud.txt=100.00"));
  TEST_ASSERT_TRUE(sent("xtotal.val=8000"));
  TEST_ASSERT_TRUE(sent("tremain.txt=20.00"));
  TEST_ASSERT_TRUE(sent("jspent.val=80"));
  TEST_ASSERT_TRUE(sent("jspent.pco=64512"));     // orange from 70%
  cmd("CLOSE_WARN");                              // "Got it" -> back to the item
  TEST_ASSERT_TRUE(sent("page scandetect"));
  TEST_ASSERT_TRUE(sent("nqty.val=2"));
  cmd("QTY_SUB");  // back to 1 corn: 5000
  cmd("QTY_ADD");  // 8000 again: alert already shown, values refreshed in place
  TEST_ASSERT_FALSE(sent("page yellowwarn"));
  TEST_ASSERT_FALSE(sent("page scandetect"));
  TEST_ASSERT_TRUE(sent("xsub.val=6000"));
  cmd("ADD_CONFIRM");
  TEST_ASSERT_TRUE(sent("page waiting"));
  scan("222");        // 100% - alert already shown once
  cmd("ADD_CONFIRM");
  TEST_ASSERT_FALSE(sent("page yellowwarn"));
  TEST_ASSERT_TRUE(sent("page waiting"));
  JsonDocument d = published();
  TEST_ASSERT_EQUAL(10000, d["totalC"].as<int>());
  TEST_ASSERT_EQUAL_STRING("limit", d["warnLevel"]);
}

// "Cancel" on Item scanned undoes the scan
static void test_cancel_scan() {
  cmd("BUDGET:1000");
  scan("111");
  cmd("CANCEL_SCAN");
  TEST_ASSERT_EQUAL(0, cart.lineCount());  // new item removed again
  TEST_ASSERT_TRUE(sent("page waiting"));
  scan("111");
  cmd("ADD_CONFIRM");
  scan("111");                             // qty 2
  cmd("QTY_ADD");                          // qty 3
  TEST_ASSERT_EQUAL(3, cart.line(0).qty);
  cmd("CANCEL_SCAN");
  TEST_ASSERT_EQUAL(1, cart.lineCount());
  TEST_ASSERT_EQUAL(1, cart.line(0).qty);  // back to what it was before this scan
  cmd("CANCEL_SCAN");                      // nothing to undo: just Ready to scan
  TEST_ASSERT_EQUAL(1, cart.line(0).qty);
}

// "No, skip for now": the no-budget pages are used
static void test_no_budget_pages() {
  cmd("BUDGET:0");
  TEST_ASSERT_TRUE(sent("page waitingnb"));
  TEST_ASSERT_TRUE(sent("xtotal.val=0"));          // Total so far
  TEST_ASSERT_FALSE(sent("tremain.txt=0.00"));
  scan("111");
  TEST_ASSERT_TRUE(sent("page scandetectnb"));
  TEST_ASSERT_TRUE(sent("xcart.val=3000"));        // Cart total after adding
  TEST_ASSERT_TRUE(sent("tremain.txt=30.00"));      // same total in tremain (team HMI)
  cmd("ADD_CONFIRM");
  TEST_ASSERT_TRUE(sent("page waitingnb"));
  TEST_ASSERT_TRUE(sent("ncount.val=1"));
  nx.clear();
  handleCommand("SEARCH_SKU:333", false, 0);
  TEST_ASSERT_TRUE(sent("page scandetectnb"));           // manual search too
  cmd("ADD_CONFIRM");
  cmd("VIEW_CART");
  TEST_ASSERT_TRUE(sent("page view_cartnb"));
  cmd("LOCK_CART");
  TEST_ASSERT_TRUE(sent("page finalizationnb"));
  TEST_ASSERT_TRUE(sent("xbill.val=8000"));
  TEST_ASSERT_FALSE(sent("page yellowwarn"));
}

// Product name search -> Search Results -> tap a row -> Item scanned
static void test_search_results() {
  products["501"] = {"Corned Beef 150g", 3850};
  products["502"] = {"Sweet Corn Kernel", 4500};
  products["503"] = {"Corn Flakes", 8975};
  products["504"] = {"Popcorn Butter", 1550};
  products["505"] = {"Corn Chips", 2200};
  products["506"] = {"Cornstarch", 1800};
  cmd("BUDGET:1000");
  nx.clear();
  handleCommand("SEARCH_LIST:corn", false, 0);
  TEST_ASSERT_TRUE(sent("page searchman"));
  TEST_ASSERT_TRUE(sent("tq.txt=Results for: corn"));
  TEST_ASSERT_EQUAL(7, resultCount);                       // Corn + 6 above
  TEST_ASSERT_TRUE(strncasecmp(results[0].name, "corn", 4) == 0);  // starts-with first
  TEST_ASSERT_TRUE(sent("tpage.txt=Page 1 of 2"));
  TEST_ASSERT_TRUE(sent("vis crow4,1"));
  TEST_ASSERT_TRUE(sent("vis cprev,0"));                   // page 1: only Next
  nx.clear();
  cmd("RES_NEXT");
  TEST_ASSERT_TRUE(sent("vis cprev,1"));                   // after Next: Previous + Next
  TEST_ASSERT_TRUE(sent("tpage.txt=Page 2 of 2"));
  TEST_ASSERT_TRUE(sent("vis rname2,0"));                  // only 2 on page 2
  TEST_ASSERT_TRUE(sent("vis crow2,0"));
  cmd("RES_NEXT");                                          // last page: stays
  TEST_ASSERT_TRUE(sent("tpage.txt=Page 2 of 2"));
  std::string want = results[6].name;
  cmd("RES_PICK:1");                                        // 2nd row of page 2
  TEST_ASSERT_TRUE(sent("page scandetect3"));
  TEST_ASSERT_TRUE(sent("tname.txt=" + want));
  TEST_ASSERT_EQUAL(1, cart.lineCount());
  nx.clear();
  handleCommand("SEARCH_LIST:zzz", false, 0);
  TEST_ASSERT_TRUE(sent("tmsg.txt=No product with that name"));
  TEST_ASSERT_FALSE(sent("page searchman"));
  for (const char* c : {"501", "502", "503", "504", "505", "506"}) products.erase(c);
}

// Finish Up: 3 rows, tap a row -> Item details -> Save / Close -> back to Finish Up
static void test_edit_from_finish_up() {
  cmd("BUDGET:1000");
  scan("111"); cmd("ADD_CONFIRM");
  scan("222"); cmd("ADD_CONFIRM");
  scan("333"); cmd("ADD_CONFIRM");
  cmd("LOCK_CART");
  TEST_ASSERT_TRUE(sent("page finalization"));
  TEST_ASSERT_TRUE(sent("tname2.txt=Coffee"));             // 3 rows per page
  TEST_ASSERT_TRUE(sent("vis crow2,1"));
  TEST_ASSERT_TRUE(sent("ncount.val=3"));
  TEST_ASSERT_TRUE(sent("titems.txt=3"));
  TEST_ASSERT_TRUE(sent("tqty2.txt=Qty 1 \xC3\x97 P50.00"));
  TEST_ASSERT_TRUE(sent("tpage.txt=Page 1 of 1"));
  cmd("EDIT_ITEM:1");                                       // Cheese Ring
  TEST_ASSERT_TRUE(sent("page scandetect2"));
  TEST_ASSERT_TRUE(sent("vbase.val=92000"));                // 1000 - (100 - 20)
  TEST_ASSERT_TRUE(sent("xleft.val=90000"));
  nx.clear();
  handleCommand("UPDATE_QTY:", true, 2);                    // Save
  TEST_ASSERT_EQUAL(2, cart.line(1).qty);
  TEST_ASSERT_TRUE(sent("page finalization"));
  cmd("EDIT_ITEM:0");
  cmd("EDIT_CLOSE");                                        // Close: no change
  TEST_ASSERT_TRUE(sent("page finalization"));
  TEST_ASSERT_EQUAL(1, cart.line(0).qty);
}

// Over budget -> red page -> Edit Budget Amount -> item added with the new budget
static void test_red_edit_budget_adds_item() {
  cmd("BUDGET:50");
  scan("111");  // 30
  scan("333");  // +50 -> 80 > 50 -> blocked
  TEST_ASSERT_TRUE(sent("page redwarn"));
  TEST_ASSERT_TRUE(sent("xbud.val=5000"));
  TEST_ASSERT_TRUE(sent("xcur.val=3000"));
  TEST_ASSERT_TRUE(sent("xadd.val=5000"));
  TEST_ASSERT_TRUE(sent("xnew.val=8000"));
  TEST_ASSERT_TRUE(sent("xover.val=3000"));  // Over by
  TEST_ASSERT_EQUAL(3000, cart.totalC());
  cmd("ADJUST_BUDGET");
  TEST_ASSERT_TRUE(sent("page budget"));
  scan("222");  // ignored while deciding
  TEST_ASSERT_EQUAL(3000, cart.totalC());
  cmd("BUDGET:200");
  TEST_ASSERT_EQUAL(8000, cart.totalC());  // coffee added after the new budget
  TEST_ASSERT_TRUE(sent("g_bud=200"));
  TEST_ASSERT_TRUE(sent("page scandetect"));
  TEST_ASSERT_TRUE(sent("tname.txt=Coffee"));
}

// Never stuck: a scan while an item is blocked shows the red page again, and
// leaving the red page any other way drops the blocked item.
static void test_blocked_item_never_stuck() {
  cmd("BUDGET:50");
  scan("111");             // 30
  scan("333");             // +50 -> blocked
  TEST_ASSERT_EQUAL(PendingKind::AddNew, pending.kind);
  page = Page::Manual;     // the screen moved away by itself (HMI-only buttons)
  cmd("SEARCH_NAME:corn"); // search while blocked
  TEST_ASSERT_TRUE(sent("page redwarn"));
  TEST_ASSERT_TRUE(sent("xadd.val=5000"));
  TEST_ASSERT_EQUAL(3000, cart.totalC());
  scan("222");             // scan while blocked
  TEST_ASSERT_TRUE(sent("page redwarn"));
  cmd("VIEW_CART");        // left the red page another way
  TEST_ASSERT_EQUAL(PendingKind::None, pending.kind);
  TEST_ASSERT_EQUAL(3000, cart.totalC());  // blocked item NOT added
  scan("222");             // 20 -> 50 = exactly the budget -> allowed
  TEST_ASSERT_EQUAL(5000, cart.totalC());
}

static void test_red_cancel_and_go_to_cart() {
  cmd("BUDGET:50");
  scan("333");  // 50 = 100% -> allowed (yellow shown)
  cmd("CLOSE_WARN");
  scan("111");  // blocked
  TEST_ASSERT_TRUE(sent("page redwarn"));
  cmd("CANCEL_ITEM");                       // "Don't add this item"
  TEST_ASSERT_EQUAL(PendingKind::None, pending.kind);
  TEST_ASSERT_EQUAL(5000, cart.totalC());  // not added
  TEST_ASSERT_TRUE(sent("page waiting"));
  scan("111");  // blocked again
  cmd("CART_ADJUST");
  TEST_ASSERT_TRUE(sent("page viewcart1"));
  TEST_ASSERT_EQUAL(5000, cart.totalC());
}

static void test_budget_with_decimals_and_too_low() {
  cmd("BUDGET:150.50");
  TEST_ASSERT_EQUAL(15050, cart.budgetC());
  TEST_ASSERT_TRUE(sent("g_bud=150"));
  scan("333");
  cmd("CLOSE_WARN");
  cmd("BUDGET:10");  // lower than the cart total (P50) -> rejected
  TEST_ASSERT_EQUAL(15050, cart.budgetC());
  TEST_ASSERT_TRUE(sent("tinput.txt=50"));  // the minimum that works is suggested
}

static void test_cart_page_two_rows_and_paging() {
  cmd("BUDGET:0");  // "No, skip for now"
  scan("111");
  scan("222");
  scan("333");
  cmd("VIEW_CART");
  TEST_ASSERT_TRUE(sent("page view_cartnb"));
  TEST_ASSERT_TRUE(sent("tname0.txt=Corn"));
  TEST_ASSERT_TRUE(sent("tname1.txt=Cheese Ring"));
  TEST_ASSERT_TRUE(sent("tcount.txt=Total (3 items)"));
  TEST_ASSERT_TRUE(sent("tqty0.txt=Qty 1 \xC3\x97 P30.00"));
  TEST_ASSERT_TRUE(sent("xsub1.val=2000"));
  TEST_ASSERT_TRUE(sent("xtotal.val=10000"));
  TEST_ASSERT_TRUE(sent("tpage.txt=Page 1 of 2"));
  TEST_ASSERT_TRUE(sent("vis crow1,1"));
  TEST_ASSERT_TRUE(sent("vis tempty,0"));
  cmd("NEXT_PAGE");
  TEST_ASSERT_TRUE(sent("tname0.txt=Coffee"));
  TEST_ASSERT_TRUE(sent("vis tname1,0"));  // only one item on page 2
  TEST_ASSERT_TRUE(sent("vis crow1,0"));   // and its card picture hidden
  TEST_ASSERT_TRUE(sent("tpage.txt=Page 2 of 2"));
  cmd("EDIT_ITEM:0");  // Coffee
  TEST_ASSERT_TRUE(sent("page scandetect2"));
  TEST_ASSERT_EQUAL(2, currentLine);
  nx.clear();
  handleCommand("UPDATE_QTY:", true, 10);  // binary value 10
  TEST_ASSERT_EQUAL(10, cart.line(2).qty);
  TEST_ASSERT_TRUE(sent("page view_cartnb"));
  cmd("PREV_PAGE");
  cmd("DEL_ITEM:1");  // delete Cheese Ring
  TEST_ASSERT_EQUAL(2, cart.lineCount());
  TEST_ASSERT_EQUAL(3000 + 50000, cart.totalC());
}

static void test_empty_cart() {
  cmd("BUDGET:100");
  cmd("VIEW_CART");
  TEST_ASSERT_TRUE(sent("page viewcart"));   // empty cart has its own page
  TEST_ASSERT_FALSE(sent("page viewcart1"));
  TEST_ASSERT_TRUE(sent("tremain.txt=100.00"));
  scan("111");
  cmd("VIEW_CART");
  TEST_ASSERT_TRUE(sent("page viewcart1"));
  cmd("DEL_ITEM:0");                          // last item removed -> empty page
  TEST_ASSERT_TRUE(sent("page viewcart"));
}

static void test_remaining_on_item_pages() {
  cmd("BUDGET:100");
  scan("111");                                // P30 -> P70 left
  TEST_ASSERT_TRUE(sent("page scandetect"));
  TEST_ASSERT_TRUE(sent("tremain.txt=70.00"));
  TEST_ASSERT_TRUE(sent("jspent.val=30"));     // meter: 30% of the budget used
  TEST_ASSERT_TRUE(sent("jspent.pco=1024"));    // green
  cmd("QTY_ADD");                             // 2 x P30 -> P40 left
  TEST_ASSERT_TRUE(sent("tremain.txt=40.00"));
  TEST_ASSERT_TRUE(sent("jspent.val=60"));
  cmd("QTY_ADD");                             // 3 x P30 = 90%: the 85% warning page
  cmd("CLOSE_WARN");
  cmd("VIEW_CART");                           // the cart page meter is orange
  TEST_ASSERT_TRUE(sent("jspent.val=90"));
  TEST_ASSERT_TRUE(sent("jspent.pco=64512"));
  cmd("CONFIRM_EXIT");
  cmd("RESET_SESSION");
  cmd("BUDGET:0");                            // "skip" = no budget
  scan("111");
  TEST_ASSERT_TRUE(sent("tremain.txt="));     // empty, no "No budget" text
  cmd("VIEW_CART");
  TEST_ASSERT_TRUE(sent("tsetbud.txt="));     // cart: empty boxes, no "No budget" / "--"
  TEST_ASSERT_FALSE(sent("tsetbud.txt=No budget"));
}

static void test_receipt_qr() {
  products["444"] = {"Piattos Cheese Flavored Potato Crisps 85g", 3390};
  cmd("BUDGET:500");
  scan("111");
  scan("444");
  scan("444");
  char r[1024];
  // small cart: one page, every item in the "Item: / 1x PHP = PHP" layout
  size_t used = buildReceipt(r, sizeof(r));
  printf("RECEIPT (%u bytes): %s\n", (unsigned)used, r);
  TEST_ASSERT_EQUAL(1, qrPages);
  TEST_ASSERT_TRUE(used <= RECEIPT_QR_MAX);
  TEST_ASSERT_EQUAL(strlen(r), used);
  TEST_ASSERT_NOT_NULL(strstr(r, "CARTPUNCH SHOPPING SUMMARY\\rSession: cart"));
  TEST_ASSERT_NULL(strstr(r, "Page 1 of"));
  TEST_ASSERT_NOT_NULL(strstr(r, "\\r\\rItem: Corn\\r1x PHP 30.00 = PHP 30.00\\r\\r"));
  TEST_ASSERT_NOT_NULL(strstr(r, "Item: Piattos Cheese Flavored Potato Crisps\\r2x PHP 33.90 = PHP 67.80"));
  TEST_ASSERT_NOT_NULL(strstr(r, "TOTAL: PHP 97.80\\rBUDGET: PHP 500.00\\rREMAINING: PHP 402.20"));

  // big cart: several pages, every page fits, every item appears exactly once
  char code[8];
  for (int i = 0; i < 25; i++) {
    snprintf(code, sizeof(code), "9%02d", i);
    products[code] = {"Very Long Product Name Number " + std::to_string(i), 1000 + i};
    scan(code);
  }
  prepareReceiptPages();
  printf("PAGES: %d\n", qrPages);
  TEST_ASSERT_TRUE(qrPages >= 3);
  int items = 0;
  for (int p = 0; p < qrPages; p++) {
    used = renderReceiptPage(p, r, sizeof(r));
    if (p == 0) printf("PAGE 1 (%u bytes): %s\n", (unsigned)used, r);
    TEST_ASSERT_TRUE(used <= RECEIPT_QR_MAX);
    char want[24];
    snprintf(want, sizeof(want), "Page %d of %d", p + 1, qrPages);
    TEST_ASSERT_NOT_NULL(strstr(r, want));
    TEST_ASSERT_NOT_NULL(strstr(r, "TOTAL: PHP "));  // the total is on every page
    for (const char* q = r; (q = strstr(q, "Item: ")); q++) items++;
  }
  TEST_ASSERT_EQUAL(cart.lineCount(), items);

  // tiny QR (txt_maxl 192): still works, one item per page
  receiptQrMax = 180;
  prepareReceiptPages();
  TEST_ASSERT_EQUAL(cart.lineCount(), qrPages);
  for (int p = 0; p < qrPages; p++) TEST_ASSERT_TRUE(renderReceiptPage(p, r, sizeof(r)) <= 180);
  receiptQrMax = RECEIPT_QR_MAX;

  // Confirm & Exit shows page 1; Next / Prev move through the pages
  cmd("CONFIRM_EXIT");
  bool found = false;
  for (auto& x : nx) if (x.rfind("thankyou2.q0.txt=\"CARTPUNCH SHOPPING SUMMARY", 0) == 0) found = true;
  TEST_ASSERT_TRUE(found);
  char pg[40];
  snprintf(pg, sizeof(pg), "thankyou2.tqrpage.txt=\"Page 1 of %d\"", qrPages);
  TEST_ASSERT_TRUE(sent(pg));
  cmd("QR_NEXT");
  snprintf(pg, sizeof(pg), "thankyou2.tqrpage.txt=\"Page 2 of %d\"", qrPages);
  TEST_ASSERT_TRUE(sent(pg));
  TEST_ASSERT_TRUE(sent("vis cprev,1"));  // Previous appears after Next
  nx.clear();
  cmd("QR_PREV");
  TEST_ASSERT_TRUE(sent("vis cprev,0"));  // back on page 1: Previous hidden again
  nx.clear();
  cmd("QR_PREV");                        // already on page 1: stays (no wrap-around)
  snprintf(pg, sizeof(pg), "thankyou2.tqrpage.txt=\"Page 1 of %d\"", qrPages);
  TEST_ASSERT_TRUE(sent(pg));
  cmd("RESET_SESSION");
  TEST_ASSERT_TRUE(sent("thankyou2.q0.txt=\"\""));
  TEST_ASSERT_TRUE(sent("thankyou2.tqrpage.txt=\"\""));
  TEST_ASSERT_EQUAL(0, qrPages);
}

// Finish Up does nothing until an item is in the cart
static void test_finish_up_needs_an_item() {
  cmd("BUDGET:1000");
  nx.clear();
  cmd("LOCK_CART");
  TEST_ASSERT_FALSE(sent("page finalization"));
  TEST_ASSERT_TRUE(sent("tmsg.txt=Scan an item first before you Finish Up"));
  cmd("CONFIRM_EXIT");                     // even if Confirm & Exit is reached
  TEST_ASSERT_FALSE(sent("page thankyou"));
  scan("111"); cmd("ADD_CONFIRM");
  nx.clear();
  cmd("LOCK_CART");
  TEST_ASSERT_TRUE(sent("page finalization"));
  TEST_ASSERT_TRUE(sent("vis cprev,0"));   // page 1: no Previous
}

static void test_finish_reminder_and_reset() {
  int sdBefore = sdBackups;
  cmd("BUDGET:100");
  scan("111");
  cmd("VIEW_CART");
  cmd("LOCK_CART");
  TEST_ASSERT_TRUE(sent("page finalization"));
  TEST_ASSERT_TRUE(sent("xbill.val=3000"));
  TEST_ASSERT_TRUE(sent("tname0.txt=Corn"));
  TEST_ASSERT_TRUE(sent("tprice0.txt=30.00"));
  TEST_ASSERT_TRUE(sent("xsub0.val=3000"));
  TEST_ASSERT_TRUE(sent("tremain.txt=70.00"));
  TEST_ASSERT_TRUE(sent("ncount.val=1"));
  std::string id = sessionId;
  cmd("CONFIRM_EXIT");
  TEST_ASSERT_EQUAL(sdBefore + 1, sdBackups);  // finished session copied to the SD card
  TEST_ASSERT_TRUE(sent("page thankyou"));
  TEST_ASSERT_FALSE(sessionActive);
  TEST_ASSERT_TRUE(sent("g_bud=0"));
  TEST_ASSERT_EQUAL(1, queue.count(id));
  JsonDocument h;
  deserializeJson(h, queue[id]);
  TEST_ASSERT_EQUAL_STRING("completed", h["closedReason"]);
  cmd("RESET_SESSION");  // thankyou timer: nothing new created
  TEST_ASSERT_EQUAL(1, queue.size());
}

static void test_manual_search_goes_to_scandetect3() {
  cmd("BUDGET:1000");
  nx.clear();
  handleCommand("SEARCH_SKU:333", false, 0);
  TEST_ASSERT_TRUE(sent("page scandetect3"));
  TEST_ASSERT_TRUE(sent("tname.txt=Coffee"));
  nx.clear();
  handleCommand("QTY_ADD", false, 0);  // stays on scandetect3
  TEST_ASSERT_FALSE(sent("page scandetect"));
  TEST_ASSERT_EQUAL(2, cart.line(0).qty);
  nx.clear();
  handleCommand("SEARCH_SKU:999", false, 0);
  TEST_ASSERT_TRUE(sent("tmsg.txt=Item not found - try again"));
  nx.clear();
  handleCommand("SEARCH_NAME:corn", false, 0);
  TEST_ASSERT_TRUE(sent("page scandetect3"));
}

// "No, skip for now" removed: a budget of 0 (typed or sent) starts nothing
static void test_zero_budget_refused_when_no_budget_is_off() {
  allowNoBudget = false;
  cmd("BUDGET:0");
  TEST_ASSERT_FALSE(sessionActive);
  TEST_ASSERT_TRUE(sent("tinput.txt="));
  TEST_ASSERT_FALSE(sent("page waitingnb"));
  cmd("BUDGET:500");                    // a real budget still works
  TEST_ASSERT_TRUE(sessionActive);
  TEST_ASSERT_TRUE(sent("page waiting"));
  nx.clear();
  cmd("BUDGET:0");                      // changing the budget to 0 later is refused too
  TEST_ASSERT_EQUAL(50000, cart.budgetC());
}

static void test_skip_starts_session_scan_before_ignored() {
  scan("111");  // no session yet -> not added, start choices shown
  TEST_ASSERT_EQUAL(0, cart.lineCount());
  TEST_ASSERT_TRUE(sent("page getstart"));
  cmd("BUDGET:0");
  TEST_ASSERT_TRUE(sessionActive);
  scan("999");
  TEST_ASSERT_TRUE(sent("tmsg.txt=Item not found"));
}

// Every button answers with a page, even in odd situations.
static void test_never_stuck_buttons() {
  // shopping buttons with no session -> start choices
  cmd("VIEW_CART");
  TEST_ASSERT_TRUE(sent("page getstart"));
  cmd("SEARCH_NAME:corn");
  TEST_ASSERT_TRUE(sent("page getstart"));
  cmd("HOME");
  TEST_ASSERT_TRUE(sent("page getstart"));
  scan("Y[Y");         // wire noise with no session -> no page change
  TEST_ASSERT_FALSE(sent("page getstart"));
  // during a session
  cmd("BUDGET:100");
  scan("111");
  cmd("EDIT_ITEM:1");  // empty second row -> cart shown again
  TEST_ASSERT_TRUE(sent("page viewcart1"));
  currentLine = -1;    // the item on screen is gone (e.g. after a restart)
  cmd("QTY_ADD");
  TEST_ASSERT_TRUE(sent("page viewcart1"));
  cmd("HOME");         // always back to the scanning page
  TEST_ASSERT_TRUE(sent("page waiting"));
  TEST_ASSERT_EQUAL(1, cart.lineCount());  // nothing lost
}

// The page on screen gets the battery % and ONLINE/OFFLINE live.
static void test_status_pushed_to_current_page() {
  nx.clear();
  uiLoop();  // first loop: values are new -> pushed (fake battery = 80%)
  TEST_ASSERT_TRUE(sent("bat_pct=80"));
  TEST_ASSERT_TRUE(sent("tbat.txt=\"80%\""));
  TEST_ASSERT_TRUE(sent("jbat.val=80"));
}

static void test_restart_restores_session() {
  cmd("BUDGET:100");
  scan("111");
  scan("222");
  std::string id = sessionId;
  sessionActive = false;
  cart.clear();
  memset(sessionId, 0, sizeof(sessionId));
  TEST_ASSERT_TRUE(restoreSession());
  TEST_ASSERT_EQUAL_STRING(id.c_str(), sessionId);
  TEST_ASSERT_EQUAL(5000, cart.totalC());
}

static void test_inactivity_saves_then_resets() {
  cmd("BUDGET:100");
  scan("111");
  std::string id = sessionId;
  g_fakeMillis += INACTIVITY_WARNING_MS + 10;
  nx.clear();
  checkInactivity();
  TEST_ASSERT_TRUE(sessionActive);
  TEST_ASSERT_TRUE(sent("tmsg.txt=Still there? Tap the screen"));
  g_fakeMillis += INACTIVITY_TIMEOUT_MS;
  nx.clear();
  checkInactivity();
  TEST_ASSERT_FALSE(sessionActive);
  TEST_ASSERT_TRUE(sent("page slash"));
}

static void test_budget_back_button() {
  cmd("BUDGET_BACK");  // no session -> back to getstart
  TEST_ASSERT_TRUE(sent("page getstart"));
  cmd("BUDGET:50");
  cmd("BUDGET_BACK");  // during a session -> waiting
  TEST_ASSERT_TRUE(sent("page waiting"));
}

// Barcodes that differ only in form or by a database typo are still found
static void test_barcode_lookup_tolerant() {
  products["4840365601029"] = {"Big Munch BBQ", 1500};   // database typo: real code ends in 5
  products["729461168158"] = {"Cheese Ring UPC", 1200};    // stored as 12-digit UPC-A
  products["0710535410822"] = {"Alibaba 13", 1100};        // stored with a leading 0
  cmd("BUDGET:1000");
  scan("4840365601025");                                   // real EAN on the package
  TEST_ASSERT_TRUE(sent("tname.txt=Big Munch BBQ"));
  cmd("ADD_CONFIRM");
  scan("0729461168158");                                   // scanner sends EAN-13 form
  TEST_ASSERT_TRUE(sent("tname.txt=Cheese Ring UPC"));
  cmd("ADD_CONFIRM");
  scan("710535410822");                                    // scanner sends UPC-A form
  TEST_ASSERT_TRUE(sent("tname.txt=Alibaba 13"));
  cmd("ADD_CONFIRM");
  scan("4840365601022");                                   // invalid check digit: no guessing
  TEST_ASSERT_TRUE(sent("tmsg.txt=Item not found"));
  TEST_ASSERT_EQUAL(3, cart.lineCount());
  for (const char* c : {"4840365601029", "729461168158", "0710535410822"}) products.erase(c);
}

int main() {
  prefs.begin("t", false);
  UNITY_BEGIN();
  RUN_TEST(test_budget_flow_and_70_alert);
  RUN_TEST(test_cancel_scan);
  RUN_TEST(test_no_budget_pages);
  RUN_TEST(test_search_results);
  RUN_TEST(test_edit_from_finish_up);
  RUN_TEST(test_red_edit_budget_adds_item);
  RUN_TEST(test_red_cancel_and_go_to_cart);
  RUN_TEST(test_blocked_item_never_stuck);
  RUN_TEST(test_budget_with_decimals_and_too_low);
  RUN_TEST(test_cart_page_two_rows_and_paging);
  RUN_TEST(test_empty_cart);
  RUN_TEST(test_remaining_on_item_pages);
  RUN_TEST(test_receipt_qr);
  RUN_TEST(test_finish_up_needs_an_item);
  RUN_TEST(test_finish_reminder_and_reset);
  RUN_TEST(test_manual_search_goes_to_scandetect3);
  RUN_TEST(test_skip_starts_session_scan_before_ignored);
  RUN_TEST(test_zero_budget_refused_when_no_budget_is_off);
  RUN_TEST(test_never_stuck_buttons);
  RUN_TEST(test_status_pushed_to_current_page);
  RUN_TEST(test_restart_restores_session);
  RUN_TEST(test_inactivity_saves_then_resets);
  RUN_TEST(test_budget_back_button);
  RUN_TEST(test_barcode_lookup_tolerant);
  return UNITY_END();
}
