#include <SPI.h>
#include <Preferences.h>
#include <FS.h>
#include <SD.h>
#include <WiFi.h>

// =====================================================
// ESP32 + ADS1262  -  2 TON LOAD CELL   (AUTO-ZERO VERSION, FIXED)
// GUIDED CAL + PERMANENT CALIBRATION + ZERO + SD LOGGING + DASHBOARD
// + ANY SAMPLING RATE + SERIAL NUMBER + TIME STAMP
// + SIGN CONVENTION:  COMPRESSION = POSITIVE (+)   TENSION = NEGATIVE (-)
//
// FIX in this version (values stuck at 0):
//   - zero tracking is OFF by default and can no longer absorb a real load
//     (smaller band, and limited to AZT_MAX_DRIFT_KG from the set zero)
//   - SERVER_IP leading space removed
//   - smaller zero deadband
//
// DO NOT change CODE_VER and DO NOT recalibrate unless you want to.
//
// Serial Monitor: 115200 baud, line ending = "Newline"
//
//  c          GUIDED calibration (do this ONCE, with COMPRESSIVE loads)
//  e          direction check: apply a COMPRESSION load, it must read +
//  t          tare (zero) - stand EMPTY, saved
//  z          zero check vs saved tare (changes nothing)
//  g          toggle automatic zero tracking
//  v          flip load direction (+/-) and clear points
//  a<kg>      add one calibration point (a20, a500 ...)
//  k<kg>      check a known load: shows error, saves nothing
//  s<factor>  set factor manually in counts/kg
//  l          list points + error report
//  d<n>       delete point n
//  x          delete ALL calibration
//  i          toggle interpolation (default OFF = straight-line fit)
//  p          print settings (also shows the measured output rate)
//  r          start / stop SD recording (new file each start)
//  w          print the last log file to Serial
//  f          list files on SD card
//  n          start / stop live streaming to dashboard
//  m          change USB serial output: readable / dashboard CSV / both
// =====================================================

// ================= SAMPLING RATE (EDIT THIS) =================
#define SAMPLE_RATE_SPS  100

// Input chop (1 = ON, better zero stability, halves the ADC speed;
//             0 = OFF, faster, slightly more offset drift)
#define CHOP_ENABLE      1

#define SERIAL_PRINT_MAX_HZ  50
#define STREAM_MAX_HZ        40
// ==============================================================

// ---- Automatic hardware settings derived from SAMPLE_RATE_SPS ----
#if CHOP_ENABLE
  #define CHOP_DIV      2
  #define MODE0_VALUE   0x10          // input chop ON
#else
  #define CHOP_DIV      1
  #define MODE0_VALUE   0x00          // input chop OFF
#endif

#define ADC_NEEDED (SAMPLE_RATE_SPS * CHOP_DIV)

#if   ADC_NEEDED <= 5
  #define ADC_SPS 5
  #define DR_CODE 0x1
#elif ADC_NEEDED <= 10
  #define ADC_SPS 10
  #define DR_CODE 0x2
#elif ADC_NEEDED <= 20
  #define ADC_SPS 20
  #define DR_CODE 0x4
#elif ADC_NEEDED <= 50
  #define ADC_SPS 50
  #define DR_CODE 0x5
#elif ADC_NEEDED <= 60
  #define ADC_SPS 60
  #define DR_CODE 0x6
#elif ADC_NEEDED <= 100
  #define ADC_SPS 100
  #define DR_CODE 0x7
#elif ADC_NEEDED <= 400
  #define ADC_SPS 400
  #define DR_CODE 0x8
#elif ADC_NEEDED <= 1200
  #define ADC_SPS 1200
  #define DR_CODE 0x9
#elif ADC_NEEDED <= 2400
  #define ADC_SPS 2400
  #define DR_CODE 0xA
#else
  #define ADC_SPS 4800
  #define DR_CODE 0xB
  #warning "SAMPLE_RATE_SPS is above what the ADC can deliver; real rate will be lower."
#endif

#define ADC_EFF_SPS  ((ADC_SPS / CHOP_DIV) < 1 ? 1 : (ADC_SPS / CHOP_DIV))

#define MODE2_VALUE ((0x5 << 4) | DR_CODE)   // gain 32 + chosen data rate
#define PGA_GAIN    32.0

#if ADC_SPS > 100
  #define ADS_SPI_HZ   1000000
  #define DRDY_POLL_US 10
#else
  #define ADS_SPI_HZ   100000
  #define DRDY_POLL_US 100
#endif

#define OUTPUT_PERIOD_US  (1000000UL / SAMPLE_RATE_SPS)

#define SERIAL_PRINT_EVERY  (((SAMPLE_RATE_SPS / SERIAL_PRINT_MAX_HZ) < 1) ? 1 : (SAMPLE_RATE_SPS / SERIAL_PRINT_MAX_HZ))
#define STREAM_EVERY        (((SAMPLE_RATE_SPS / STREAM_MAX_HZ) < 1) ? 1 : (SAMPLE_RATE_SPS / STREAM_MAX_HZ))

// ================= DASHBOARD OUTPUT (EDIT THESE) =================
#define STREAM_WIFI      1
#define WIFI_SSID        "YOUR_WIFI_SSID"
#define WIFI_PASS        "YOUR_WIFI_PASSWORD"
#define SERVER_IP        "YOUR_DASHBOARD_SERVER_IP"   // laptop's WiFi IPv4 (NO spaces). NOT localhost.
#define SERVER_PORT      3001
#define TCP_TIMEOUT_MS   300
#define RETRY_AFTER_FAIL_MS 3000UL
#define WIFI_RECHECK_MS  5000UL

#define STREAM_SERIAL    0
#define SERIAL_MODE_DEFAULT 0
#define HEADER_REPEAT_MS 30000UL

#define NET_AUTOSTART    1
// ==============================================================

// ---------------- ZERO BEHAVIOUR (EDIT IF NEEDED) ----------------
#define AUTOZERO_AT_BOOT_KG   5.0
#define ZERO_WARN_KG          2.0

// Runtime zero tracking. OFF by default (send g to turn it on).
#define AZT_ENABLE_DEFAULT    0
#define AZT_BAND_KG           0.2                       // only track when |reading| < this
#define AZT_MAX_DRIFT_KG      2.0                       // never move zero more than this from the set zero
#define AZT_HOLD_SAMPLES      (10 * SAMPLE_RATE_SPS)    // ~10 s inside the band
#define AZT_RATE              (0.2 / SAMPLE_RATE_SPS)
#define TARE_SAVE_INTERVAL_MS 600000UL

// Readings smaller than this are shown as exactly 0
#define ZERO_DEADBAND_KG      0.02
// ------------------------------------------------------------------

// ---------------- ADS1262 pins (default SPI bus) ----------------
#define ADS_CS     32
#define ADS_DRDY   26
#define ADS_RESET  33
#define ADS_START  25
#define SPI_SCK    18
#define SPI_MISO   19
#define SPI_MOSI   23

// ---------------- SD card pins (separate HSPI bus) ----------------
#define SD_CS      14
#define SD_SCK     2
#define SD_MISO    15
#define SD_MOSI    4

#define SD_AUTOSTART       1
#define SD_FLUSH_MS        5000UL
#define CAL_BACKUP_FILE    "/cal.txt"

#define CMD_START1  0x08
#define CMD_STOP1   0x0A
#define CMD_RDATA1  0x12
#define CMD_SFOCAL1 0x19
#define CMD_RREG    0x20
#define CMD_WREG    0x40

#define REG_ID        0x00
#define REG_INTERFACE 0x02
#define REG_MODE0     0x03
#define REG_MODE2     0x05
#define REG_INPMUX    0x06

// ---------------- SET THESE TO YOUR HARDWARE ----------------
#define RATED_CAPACITY_KG  2000.0
#define SENSITIVITY_MV_V   2.0
#define EXCITATION_V       5.0
#define ADC_VREF           2.5
#define COMPRESSION_SIGN_DEFAULT (1)
#define DIR_VER            2
// ------------------------------------------------------------

#define GRAVITY            9.80665
#define MAX_POINTS         20
#define CODE_VER           4       // KEEP AT 4. Changing it wipes saved calibration.

#define FILTER_RAW         ((SAMPLE_RATE_SPS * 8) / 10)
#define FILTER_SAMPLES     (FILTER_RAW < 1 ? 1 : (FILTER_RAW > 64 ? 64 : FILTER_RAW))

#define SETTLE_SAMPLES     (3 * ADC_EFF_SPS)    // 3 s
#define AVERAGE_SAMPLES    (10 * ADC_EFF_SPS)   // 10 s
#define BOOT_DISCARD       (1 * ADC_EFF_SPS)    // 1 s
#define BOOT_SAMPLES       (5 * ADC_EFF_SPS)    // 5 s
#define ZCHK_DISCARD       (1 * ADC_EFF_SPS)    // 1 s
#define ZCHK_SAMPLES       (3 * ADC_EFF_SPS)    // 3 s
#define DISPLAY_RES_KG     0.01

SPISettings adsSettings(ADS_SPI_HZ, MSBFIRST, SPI_MODE1);
SPIClass    sdSPI(HSPI);
Preferences prefs;

struct Point { float kg; int32_t net; };

Point  pts[MAX_POINTS];
int    nPts         = 0;
bool   useInterp    = false;
double slope        = 0;
double defaultSlope = 0;
double manualSlope  = 0;
long   tareOffset   = 0;
long   tareAnchor   = 0;      // the zero set by the user / boot; tracking cannot stray far from it
bool   tareValid    = false;
int    compSign     = COMPRESSION_SIGN_DEFAULT;

// zero tracking state
bool          aztOn         = AZT_ENABLE_DEFAULT;
int           aztCount      = 0;
double        aztAcc        = 0;
bool          tareDirty     = false;
unsigned long lastTareSave  = 0;

double tabKg[MAX_POINTS + 1];
double tabNet[MAX_POINTS + 1];
int    tabN = 0;

long filterBuf[FILTER_SAMPLES];
int  filterIndex = 0, filterCount = 0;

// ---------------- SD logging state ----------------
bool          sdOK        = false;
bool          logging     = false;
File          logFile;
String        logName     = "";
String        lastLogName = "";
unsigned long logStartMs  = 0;
unsigned long lastFlushMs = 0;
unsigned long logRows     = 0;

// ---------------- Serial number + time + resampling ----------------
unsigned long sampleNo     = 0;
unsigned long timeZeroUs   = 0;
unsigned long nextOutUs    = 0;
double        accSum       = 0;
int           accCount     = 0;
unsigned long rateCount    = 0;
unsigned long rateStartMs  = 0;
unsigned long measuredSps  = 0;

// ---------------- Network state ----------------
bool          netEnabled   = false;
unsigned long lastSendMs   = 0;
unsigned long lastWifiChk  = 0;
unsigned long retryAtMs    = 0;
unsigned long sentOK       = 0;
unsigned long sentFail     = 0;
unsigned long lastHeaderMs = 0;
int           serialMode   = SERIAL_MODE_DEFAULT;
WiFiClient    tcp;

// ---------------- ADS1262 low level ----------------
void sendCommand(uint8_t c)
{
  SPI.beginTransaction(adsSettings);
  digitalWrite(ADS_CS, LOW);
  SPI.transfer(c);
  digitalWrite(ADS_CS, HIGH);
  SPI.endTransaction();
  delayMicroseconds(20);
}

uint8_t readRegister(uint8_t a)
{
  SPI.beginTransaction(adsSettings);
  digitalWrite(ADS_CS, LOW);
  SPI.transfer(CMD_RREG | (a & 0x1F));
  SPI.transfer(0x00);
  uint8_t v = SPI.transfer(0x00);
  digitalWrite(ADS_CS, HIGH);
  SPI.endTransaction();
  return v;
}

void writeRegister(uint8_t a, uint8_t v)
{
  SPI.beginTransaction(adsSettings);
  digitalWrite(ADS_CS, LOW);
  SPI.transfer(CMD_WREG | (a & 0x1F));
  SPI.transfer(0x00);
  SPI.transfer(v);
  digitalWrite(ADS_CS, HIGH);
  SPI.endTransaction();
  delayMicroseconds(20);
}

int32_t readADC1()
{
  SPI.beginTransaction(adsSettings);
  digitalWrite(ADS_CS, LOW);
  SPI.transfer(CMD_RDATA1);
  delayMicroseconds(10);
  uint32_t raw = 0;
  for (int i = 0; i < 4; i++) raw = (raw << 8) | SPI.transfer(0x00);
  digitalWrite(ADS_CS, HIGH);
  SPI.endTransaction();
  return (int32_t)raw;
}

bool waitForDRDY(unsigned long timeoutMs)
{
  unsigned long t0 = millis();
  while (digitalRead(ADS_DRDY) != LOW)
  {
    if (millis() - t0 >= timeoutMs) return false;
    delayMicroseconds(DRDY_POLL_US);
  }
  return true;
}

bool readStats(int samples, double &mean, double &sd, double &drift)
{
  double m = 0, s = 0, sum1 = 0, sum2 = 0;
  int h = samples / 2;
  for (int i = 1; i <= samples; i++)
  {
    if (!waitForDRDY(1000)) { Serial.println("ERROR: DRDY timeout."); return false; }
    double x = readADC1();
    double d = x - m;
    m += d / i;
    s += d * (x - m);
    if (i <= h) sum1 += x; else sum2 += x;
  }
  mean  = m;
  sd    = (samples > 1) ? sqrt(s / (samples - 1)) : 0;
  drift = (h > 0) ? (sum2 / (samples - h) - sum1 / h) : 0;
  return true;
}

bool discardSamples(int n)
{
  for (int i = 0; i < n; i++)
  {
    if (!waitForDRDY(1000)) { Serial.println("ERROR: DRDY timeout."); return false; }
    readADC1();
  }
  return true;
}

// ---------------- Filter ----------------
void filterReset() { filterIndex = 0; filterCount = 0; }

long filterUpdate(long v)
{
  filterBuf[filterIndex] = v;
  filterIndex = (filterIndex + 1) % FILTER_SAMPLES;
  if (filterCount < FILTER_SAMPLES) filterCount++;
  int64_t sum = 0;
  for (int i = 0; i < filterCount; i++) sum += filterBuf[i];
  return (long)(sum / filterCount);
}

// =====================================================
// Dashboard streaming  (CSV line:  Time_s,Force_N,Weight_g)
// =====================================================
const char CSV_HEADER[] = "Time_s,Force_N,Weight_g";

bool connectWiFi(unsigned long timeoutMs)
{
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  Serial.print("WiFi: connecting to "); Serial.print(WIFI_SSID);
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < timeoutMs)
  {
    delay(300);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED)
  {
    Serial.print("WiFi: connected. ESP32 IP = "); Serial.println(WiFi.localIP());
    Serial.print("Streaming target = tcp://");
    Serial.print(SERVER_IP); Serial.print(":"); Serial.println(SERVER_PORT);
    return true;
  }
  Serial.println("WiFi: NOT connected (will keep retrying in background).");
  return false;
}

void wifiMaintain()
{
  if (!STREAM_WIFI) return;
  if (millis() - lastWifiChk < WIFI_RECHECK_MS) return;
  lastWifiChk = millis();
  if (WiFi.status() != WL_CONNECTED)
  {
    Serial.println("WiFi: lost connection, reconnecting...");
    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_PASS);
  }
}

bool tcpEnsure()
{
  if (tcp.connected()) return true;
  if (WiFi.status() != WL_CONNECTED) return false;
  if (millis() < retryAtMs) return false;

  tcp.stop();
  if (tcp.connect(SERVER_IP, SERVER_PORT, TCP_TIMEOUT_MS))
  {
    tcp.setNoDelay(true);
    tcp.println(CSV_HEADER);
    Serial.println("NET: connected to dashboard TCP ingest.");
    return true;
  }
  sentFail++;
  retryAtMs = millis() + RETRY_AFTER_FAIL_MS;
  Serial.println("NET: dashboard not reachable (is 'npm start' running? IP / firewall port 3001?). Retrying...");
  return false;
}

void streamSample(double newton, double kg)
{
  if (!netEnabled) return;

  char line[48];
  int len = snprintf(line, sizeof(line), "%.3f,%.2f,%.1f\n",
                     millis() / 1000.0, newton, kg * 1000.0);   // Time_s, Force_N, Weight_g
  if (len <= 0) return;

#if STREAM_SERIAL
  if (serialMode != 0)
  {
    if (millis() - lastHeaderMs >= HEADER_REPEAT_MS)
    {
      Serial.println(CSV_HEADER);
      lastHeaderMs = millis();
    }
    Serial.write((const uint8_t*)line, len);
  }
#endif

#if STREAM_WIFI
  if (tcpEnsure())
  {
    size_t w = tcp.write((const uint8_t*)line, len);
    if (w != (size_t)len)
    {
      sentFail++;
      tcp.stop();
      retryAtMs = millis() + RETRY_AFTER_FAIL_MS;
    }
    else sentOK++;
  }
#endif
}

// =====================================================
// SD card logging
// =====================================================
bool initSD()
{
  sdSPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
  if (!SD.begin(SD_CS, sdSPI, 4000000))
  {
    Serial.println("SD: card not found / init failed. Logging disabled.");
    sdOK = false;
    return false;
  }
  uint8_t type = SD.cardType();
  if (type == CARD_NONE)
  {
    Serial.println("SD: no card attached. Logging disabled.");
    sdOK = false;
    return false;
  }
  Serial.print("SD: card OK, size = ");
  Serial.print((uint32_t)(SD.cardSize() / (1024ULL * 1024ULL)));
  Serial.println(" MB");
  sdOK = true;
  return true;
}

bool startLogging()
{
  if (!sdOK && !initSD()) return false;
  if (logging) return true;

  uint32_t n = prefs.getUInt("logno", 0);
  char name[24];
  do
  {
    n++;
    snprintf(name, sizeof(name), "/log_%04u.csv", (unsigned)n);
  } while (SD.exists(name) && n < 9999);
  prefs.putUInt("logno", n);

  logFile = SD.open(name, FILE_WRITE);
  if (!logFile)
  {
    Serial.println("SD: cannot create file. Logging disabled.");
    sdOK = false;
    return false;
  }

  logFile.println("serial_no,time_s,raw,net_counts,weight_kg,force_N");
  logFile.flush();

  logName     = String(name);
  lastLogName = logName;
  logStartMs  = millis();
  timeZeroUs  = micros();
  sampleNo    = 0;
  nextOutUs   = micros() + OUTPUT_PERIOD_US;
  accSum      = 0;
  accCount    = 0;
  lastFlushMs = millis();
  logRows     = 0;
  logging     = true;

  Serial.print("SD: recording to "); Serial.println(logName);
  return true;
}

void stopLogging()
{
  if (!logging) return;
  logFile.flush();
  logFile.close();
  logging = false;
  Serial.print("SD: recording stopped. File = "); Serial.print(logName);
  Serial.print("  rows = "); Serial.println(logRows);
}

void logSample(unsigned long no, unsigned long tUs, long raw, long net, double kg, double newton)
{
  if (!logging) return;

  char buf[112];
  int len = snprintf(buf, sizeof(buf), "%lu,%.4f,%ld,%ld,%.2f,%.2f\n",
                     no, (tUs - timeZeroUs) / 1000000.0, raw, net, kg, newton);
  size_t w = logFile.write((const uint8_t*)buf, len);
  if (w != (size_t)len)
  {
    Serial.println("SD: WRITE ERROR (card removed or full). Recording stopped.");
    logFile.close();
    logging = false;
    sdOK = false;
    return;
  }
  logRows++;

  if (millis() - lastFlushMs >= SD_FLUSH_MS)
  {
    logFile.flush();
    lastFlushMs = millis();
  }
}

void dumpLastLog()
{
  if (!sdOK) { Serial.println("SD: not available."); return; }
  if (lastLogName.length() == 0) { Serial.println("SD: no log file recorded yet."); return; }

  bool wasLogging = logging;
  if (wasLogging) stopLogging();

  File f = SD.open(lastLogName.c_str(), FILE_READ);
  if (!f) { Serial.println("SD: cannot open file."); return; }

  Serial.print("----- "); Serial.print(lastLogName); Serial.println(" -----");
  while (f.available()) Serial.write(f.read());
  f.close();
  Serial.println("----- end of file -----");

  if (wasLogging) Serial.println("Send r to start a new recording.");
}

void listFiles()
{
  if (!sdOK) { Serial.println("SD: not available."); return; }
  File root = SD.open("/");
  if (!root) { Serial.println("SD: cannot open root."); return; }
  Serial.println("Files on SD card:");
  File f = root.openNextFile();
  while (f)
  {
    if (!f.isDirectory())
    {
      Serial.print("  "); Serial.print(f.name());
      Serial.print("   "); Serial.print((unsigned long)f.size()); Serial.println(" bytes");
    }
    f = root.openNextFile();
  }
  root.close();
}

// ---------------- Calibration math ----------------
void computeDefaultSlope()
{
  double fsFraction = (SENSITIVITY_MV_V / 1000.0) * EXCITATION_V * PGA_GAIN / ADC_VREF;
  defaultSlope = (fsFraction * 2147483648.0) / RATED_CAPACITY_KG;
}

double impliedMvV(double countsPerKg)
{
  double countsFS = countsPerKg * RATED_CAPACITY_KG;
  double volts    = countsFS / 2147483648.0 * ADC_VREF / PGA_GAIN;
  return volts / EXCITATION_V * 1000.0;
}

void printSanity(double countsPerKg)
{
  double mv = impliedMvV(countsPerKg);
  Serial.print("Implied full-scale output = "); Serial.print(mv, 3);
  Serial.print(" mV/V   (cell rating = "); Serial.print(SENSITIVITY_MV_V, 2); Serial.println(" mV/V)");
  if (mv < SENSITIVITY_MV_V * 0.7 || mv > SENSITIVITY_MV_V * 1.3)
  {
    Serial.println("WARNING: differs >30% from the rating. Check: weight value typed,");
    Serial.println("  EXCITATION_V (measure it), cell capacity/mV/V, wiring, load path.");
  }
}

void sortPoints()
{
  for (int i = 1; i < nPts; i++)
  {
    Point k = pts[i];
    int j = i - 1;
    while (j >= 0 && pts[j].kg > k.kg) { pts[j + 1] = pts[j]; j--; }
    pts[j + 1] = k;
  }
}

void recompute()
{
  double sxy = 0, sxx = 0;
  for (int i = 0; i < nPts; i++)
  {
    sxy += (double)pts[i].kg * pts[i].net;
    sxx += (double)pts[i].kg * pts[i].kg;
  }
  slope = (sxx > 0) ? sxy / sxx : 0;

  tabN = 0;
  tabKg[tabN] = 0; tabNet[tabN] = 0; tabN++;
  for (int i = 0; i < nPts; i++)
  {
    tabKg[tabN]  = pts[i].kg;
    tabNet[tabN] = pts[i].net;
    tabN++;
  }
}

double activeSlope()
{
  if (nPts > 0 && slope != 0) return slope;
  if (manualSlope > 0)        return manualSlope;
  return defaultSlope;
}

const char* slopeSource()
{
  if (nPts > 0 && slope != 0) return "calibrated (points)";
  if (manualSlope > 0)        return "manual (s command)";
  return "default theoretical - NOT CALIBRATED";
}

double countsToKg(long net)
{
  double s = activeSlope();
  if (s == 0) return 0;

  if (nPts == 0 || !useInterp || tabN < 2)
    return (double)net / s;

  int seg = 0;
  while (seg < tabN - 2 && net > tabNet[seg + 1]) seg++;
  double dn = tabNet[seg + 1] - tabNet[seg];
  if (dn == 0) return (double)net / s;
  return tabKg[seg] + (net - tabNet[seg]) * (tabKg[seg + 1] - tabKg[seg]) / dn;
}

// =====================================================
// Permanent storage: flash (Preferences) + SD backup
// =====================================================
void calBackupSave()
{
  if (!sdOK) return;
  SD.remove(CAL_BACKUP_FILE);
  File f = SD.open(CAL_BACKUP_FILE, FILE_WRITE);
  if (!f) return;
  f.println("AEROCAL1");
  f.print("dirV=");    f.println(DIR_VER);
  f.print("sign=");    f.println(compSign);
  f.print("mslope=");  f.println(manualSlope, 4);
  f.print("tare=");    f.println(tareOffset);
  f.print("tareOK=");  f.println(tareValid ? 1 : 0);
  f.print("interp=");  f.println(useInterp ? 1 : 0);
  for (int i = 0; i < nPts; i++)
  {
    f.print("pt="); f.print(pts[i].kg, 4); f.print(","); f.println(pts[i].net);
  }
  f.close();
}

void saveTare()
{
  prefs.putLong("tare", tareOffset);
  prefs.putBool("tareOK", tareValid);
  tareDirty    = false;
  lastTareSave = millis();
  calBackupSave();
}

void savePoints()
{
  prefs.putUInt("n", nPts);
  if (nPts > 0) prefs.putBytes("pts", pts, sizeof(Point) * nPts);
  prefs.putBool("interpV3", useInterp);
  prefs.putInt("sign", compSign);
  prefs.putDouble("mslope", manualSlope);
  prefs.putInt("dirV", DIR_VER);
  prefs.putInt("ver", CODE_VER);
  calBackupSave();
}

void loadPoints()
{
  int ver = prefs.getInt("ver", 0);

  if (ver != CODE_VER)
  {
    Serial.println("No valid saved calibration in flash (first run / flash erased).");
    nPts = 0; manualSlope = 0; useInterp = false;
    compSign   = COMPRESSION_SIGN_DEFAULT;
    tareOffset = 0; tareValid = false;
    savePoints();
    saveTare();
  }
  else
  {
    nPts = prefs.getUInt("n", 0);
    if (nPts > MAX_POINTS) nPts = 0;
    if (nPts > 0) prefs.getBytes("pts", pts, sizeof(Point) * nPts);
    useInterp   = prefs.getBool("interpV3", false);
    manualSlope = prefs.getDouble("mslope", 0);
    compSign    = prefs.getInt("sign", COMPRESSION_SIGN_DEFAULT);
    if (compSign != 1 && compSign != -1) compSign = COMPRESSION_SIGN_DEFAULT;
    tareOffset  = prefs.getLong("tare", 0);
    tareValid   = prefs.getBool("tareOK", false);

    if (prefs.getInt("dirV", 1) != DIR_VER)
    {
      compSign = -compSign;
      prefs.putInt("sign", compSign);
      prefs.putInt("dirV", DIR_VER);
      Serial.println("DIRECTION: polarity reversed ONCE (compression = +, tension = -). Calibration factor kept.");
    }
  }
  tareAnchor = tareOffset;
  recompute();
}

bool calRestoreFromSD()
{
  if (!sdOK || !SD.exists(CAL_BACKUP_FILE)) return false;
  File f = SD.open(CAL_BACKUP_FILE, FILE_READ);
  if (!f) return false;

  Point  tmp[MAX_POINTS];
  int    cnt = 0, sg = compSign, dv = 1;
  double ms = 0;
  long   tr = 0;
  bool   tv = false, ip = false, header = false;

  while (f.available())
  {
    String l = f.readStringUntil('\n');
    l.trim();
    if      (l == "AEROCAL1")          header = true;
    else if (l.startsWith("dirV="))    dv = l.substring(5).toInt();
    else if (l.startsWith("sign="))    sg = l.substring(5).toInt();
    else if (l.startsWith("mslope="))  ms = l.substring(7).toDouble();
    else if (l.startsWith("tare="))    tr = l.substring(5).toInt();
    else if (l.startsWith("tareOK="))  tv = (l.substring(7).toInt() == 1);
    else if (l.startsWith("interp="))  ip = (l.substring(7).toInt() == 1);
    else if (l.startsWith("pt="))
    {
      int c = l.indexOf(',');
      if (c > 3 && cnt < MAX_POINTS)
      {
        tmp[cnt].kg  = l.substring(3, c).toFloat();
        tmp[cnt].net = (int32_t)l.substring(c + 1).toInt();
        if (tmp[cnt].kg > 0) cnt++;
      }
    }
  }
  f.close();

  if (!header || (cnt == 0 && ms <= 0)) return false;
  if (sg != 1 && sg != -1) return false;

  if (dv != DIR_VER) sg = -sg;

  nPts = cnt;
  for (int i = 0; i < cnt; i++) pts[i] = tmp[i];
  manualSlope = ms;
  compSign    = sg;
  useInterp   = ip;
  tareOffset  = tr;
  tareAnchor  = tr;
  tareValid   = tv;
  sortPoints();
  recompute();
  savePoints();
  saveTare();
  Serial.print("CAL: restored from SD card backup ("); Serial.print(cnt); Serial.println(" points).");
  return true;
}

// ---------------- Report ----------------
void printReport()
{
  Serial.println();
  Serial.println("---------------- CALIBRATION REPORT ----------------");
  Serial.print("Factor in use = "); Serial.print(activeSlope(), 2);
  Serial.print(" counts/kg  ["); Serial.print(slopeSource()); Serial.println("]");

  if (nPts == 0)
  {
    Serial.println("No points. Send c for guided calibration.");
    Serial.println("----------------------------------------------------");
    return;
  }

  Serial.print("Points: "); Serial.print(nPts);
  Serial.print("   Mode: "); Serial.println(useInterp ? "interpolation" : "straight-line fit");
  Serial.println(" #   Applied(kg)   Net(counts)   counts/kg   Shown(kg)   Err(kg)");

  for (int i = 0; i < nPts; i++)
  {
    double shown = countsToKg(pts[i].net);
    Serial.print(i + 1);                              Serial.print("    ");
    Serial.print(pts[i].kg, 2);                      Serial.print("        ");
    Serial.print(pts[i].net);                        Serial.print("       ");
    Serial.print((double)pts[i].net / pts[i].kg, 2); Serial.print("      ");
    Serial.print(shown, 2);                          Serial.print("      ");
    Serial.println(shown - pts[i].kg, 2);
  }
  printSanity(activeSlope());
  Serial.println("(counts/kg should be nearly equal on every row)");
  Serial.println("----------------------------------------------------");
  Serial.println();
}

// ---------------- Tare (saved) ----------------
void doTare()
{
  Serial.println();
  Serial.println("Taring... stand/cell must be EMPTY, keep still.");

  double m, sd, dr;
  if (!discardSamples(SETTLE_SAMPLES)) return;
  if (!readStats(AVERAGE_SAMPLES, m, sd, dr)) return;

  tareOffset = (long)m;
  tareAnchor = tareOffset;
  tareValid  = true;
  saveTare();
  filterReset();
  aztCount = 0;
  aztAcc   = 0;

  Serial.print("Tare offset = "); Serial.print(tareOffset);
  Serial.print("   noise = "); Serial.print(sd, 1);
  Serial.print("   drift = "); Serial.print(dr, 1);
  Serial.println(" counts");
  if (fabs(dr) > 2 * sd + 20)
    Serial.println("WARNING: reading was still drifting. Wait, then tare again (t).");
  Serial.println("Tare done and SAVED.\n");
}

double zeroCheck()
{
  double m, sd, dr;
  if (!discardSamples(ZCHK_DISCARD)) return 0;
  if (!readStats(ZCHK_SAMPLES, m, sd, dr)) return 0;

  double s = activeSlope();
  double shiftKg = (s != 0) ? compSign * (m - (double)tareOffset) / s : 0;

  Serial.print("Zero shift vs saved tare = "); Serial.print(shiftKg, 2);
  Serial.print(" kg   noise = "); Serial.print(sd, 1); Serial.println(" counts");
  if (fabs(shiftKg) > ZERO_WARN_KG)
    Serial.println("WARNING: zero has moved. With the stand EMPTY, send t to re-zero.");
  else
    Serial.println("Zero OK.");
  return shiftKg;
}

void directionCheck()
{
  Serial.println();
  Serial.println("DIRECTION CHECK: apply a COMPRESSION load (push the cell), keep still (~4 s)...");

  double m, sd, dr;
  if (!discardSamples(ZCHK_DISCARD)) return;
  if (!readStats(ZCHK_SAMPLES, m, sd, dr)) return;

  double net = compSign * (m - (double)tareOffset);
  double kg  = countsToKg((long)net);
  double thr = 6.0 * sd;
  if (thr < 500.0) thr = 500.0;

  Serial.print("Reads "); Serial.print(kg, 2);
  Serial.print(" kg   (net counts = "); Serial.print(net, 0); Serial.println(")");

  if (fabs(net) < thr)
    Serial.println("No clear load detected. Apply a bigger COMPRESSION load and try again.");
  else if (net > 0)
    Serial.println("OK: COMPRESSION reads POSITIVE (+). Tension will read NEGATIVE (-).");
  else
  {
    Serial.println("WRONG DIRECTION: this load reads NEGATIVE.");
    Serial.println("  If you applied COMPRESSION: send v, then c to recalibrate.");
    Serial.println("  If you applied TENSION (pull): the direction is already correct.");
  }
  Serial.println();
}

void bootZero()
{
  if (!tareValid)
  {
    Serial.println("No saved zero -> taring now (stand must be EMPTY).");
    doTare();
    return;
  }

  double m, sd, dr;
  if (!discardSamples(BOOT_DISCARD)) return;
  if (!readStats(BOOT_SAMPLES, m, sd, dr)) return;

  double s = activeSlope();
  double shiftKg = (s != 0) ? compSign * (m - (double)tareOffset) / s : 0;

  if (fabs(shiftKg) <= AUTOZERO_AT_BOOT_KG)
  {
    tareOffset = (long)m;
    tareAnchor = tareOffset;
    saveTare();
    filterReset();
    Serial.print("Zero re-captured at boot (drift since last time = ");
    Serial.print(shiftKg, 3); Serial.println(" kg). Reading is now 0.");
  }
  else
  {
    Serial.print("WARNING: cell reads "); Serial.print(shiftKg, 2);
    Serial.println(" kg away from the saved zero.");
    Serial.println("  Assuming something is on the stand -> SAVED zero kept.");
    Serial.println("  If the stand is actually EMPTY, send t to re-zero.");
  }
}

// Runtime zero tracking: follows slow drift while the reading sits near zero.
// It can never move the zero further than AZT_MAX_DRIFT_KG from the zero that
// was set by the user (t) or at boot, so it cannot swallow a real load.
void zeroTrack(long filtered, double kgRaw)
{
  if (aztOn)
  {
    if (fabs(kgRaw) < AZT_BAND_KG)
    {
      if (aztCount < AZT_HOLD_SAMPLES) aztCount++;
      else
      {
        aztAcc += (double)(filtered - tareOffset) * AZT_RATE;
        if (fabs(aztAcc) >= 1.0)
        {
          long delta = (long)aztAcc;
          aztAcc -= delta;
          double maxCounts = AZT_MAX_DRIFT_KG * activeSlope();
          if (fabs((double)(tareOffset + delta - tareAnchor)) <= maxCounts)
          {
            tareOffset += delta;
            tareDirty   = true;
          }