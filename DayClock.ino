#include "Adafruit_ThinkInk.h"
#include <Wire.h>
#include <RTClib.h>
#include <math.h>

#define EPD_DC      10
#define EPD_CS      9
#define EPD_BUSY    -1
#define SRAM_CS     6
#define EPD_RESET   -1

ThinkInk_290_Grayscale4_T5 display(EPD_DC, EPD_RESET, EPD_CS, SRAM_CS, EPD_BUSY);
RTC_DS3231 rtc;

// San Francisco coordinates
#define SF_LAT   37.7749
#define SF_LON  -122.4194

#define VBATPIN A7

// Solar data: today + 4 forecast days
int sunriseMinutes[5];  // minutes from midnight
int sunsetMinutes[5];
int forecastMonth[5];
int forecastDay[5];
int cachedDay = -1;     // day-of-month when last recalculated
int lastMinute = -1;    // last displayed minute

// ---- Battery ----
int getBat() {
  float v = analogRead(VBATPIN) * 2 * 3.3 / 1024;
  int p = (v - 3.2) * 100;
  return (p > 100) ? 100 : (p < 0) ? 0 : p;
}

// ---- DST detection (US rules) ----
// DST runs from second Sunday of March 2:00 AM to first Sunday of November 2:00 AM
bool isDST(int year, int month, int day) {
  if (month < 3 || month > 11) return false;
  if (month > 3 && month < 11) return true;
  // Zeller-like: day of week for the 1st of the month
  // Using Tomohiko Sakamoto's algorithm
  static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
  int y = year;
  if (month < 3) y--;
  int dow1 = (y + y/4 - y/100 + y/400 + t[month-1] + 1) % 7; // 0=Sun
  if (month == 3) {
    // Second Sunday of March
    int secondSun = (dow1 == 0) ? 8 : (7 - dow1) + 8;
    return day >= secondSun;
  }
  // month == 11: first Sunday of November
  int firstSun = (dow1 == 0) ? 1 : (7 - dow1) + 1;
  return day < firstSun;
}

// ---- Solar calculation ----
// Returns sunrise/sunset as minutes from midnight in local time
void calcSunTimes(int year, int month, int day, int tzOffset,
                  int &srMin, int &ssMin) {
  // Day of year
  int N = 0;
  for (int m = 1; m < month; m++) {
    if (m == 2) N += 28;
    else if (m == 4 || m == 6 || m == 9 || m == 11) N += 30;
    else N += 31;
  }
  N += day;
  if (month > 2 && ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0))
    N += 1;

  float latRad = SF_LAT * PI / 180.0;
  float declination = -23.44 * cos((PI / 180.0) * (360.0 / 365.0) * (N + 10));
  float decRad = declination * PI / 180.0;

  float cosHA = -tan(latRad) * tan(decRad);
  if (cosHA > 1.0) cosHA = 1.0;
  if (cosHA < -1.0) cosHA = -1.0;

  float hourAngle = acos(cosHA) * 180.0 / PI;
  float solarNoon = 720.0 - 4.0 * SF_LON; // minutes from midnight UTC

  float srUTC = solarNoon - 4.0 * hourAngle;
  float ssUTC = solarNoon + 4.0 * hourAngle;

  float srLocal = srUTC + tzOffset * 60.0;
  float ssLocal = ssUTC + tzOffset * 60.0;

  if (srLocal < 0) srLocal += 1440;
  if (srLocal >= 1440) srLocal -= 1440;
  if (ssLocal < 0) ssLocal += 1440;
  if (ssLocal >= 1440) ssLocal -= 1440;

  srMin = (int)(srLocal + 0.5);
  ssMin = (int)(ssLocal + 0.5);
}

// ---- Recalculate solar data for today + 4 days ----
void recalcSolar(DateTime now) {
  cachedDay = now.day();
  for (int i = 0; i < 5; i++) {
    DateTime d = now + TimeSpan(i, 0, 0, 0);
    int tz = isDST(d.year(), d.month(), d.day()) ? -7 : -8;
    forecastMonth[i] = d.month();
    forecastDay[i] = d.day();
    calcSunTimes(d.year(), d.month(), d.day(), tz,
                 sunriseMinutes[i], sunsetMinutes[i]);
  }
}

// ---- Format helpers ----
// Format minutes-from-midnight as "7:06a" or "5:41p"
void fmtSunTime(char *buf, int mins) {
  int h = mins / 60;
  int m = mins % 60;
  char ap = 'a';
  if (h >= 12) { ap = 'p'; if (h > 12) h -= 12; }
  if (h == 0) h = 12;
  sprintf(buf, "%d:%02d%c", h, m, ap);
}

// ---- Draw display ----
void drawDisplay(DateTime now) {
  display.clearBuffer();

  int h = now.hour();
  int m = now.minute();
  int todaySR = sunriseMinutes[0];
  int todaySS = sunsetMinutes[0];
  int dayLen = todaySS - todaySR;
  int dayH = dayLen / 60;
  int dayM = dayLen % 60;
  int nowMin = h * 60 + m;

  // ---- Zone A: Time, date, battery (y=0..27) ----
  display.setTextSize(3);
  display.setTextColor(EPD_BLACK);
  display.setCursor(4, 4);
  char timeBuf[6];
  sprintf(timeBuf, "%d:%02d", h, m);
  display.print(timeBuf);

  display.setTextSize(1);
  display.setTextColor(EPD_DARK);
  // Day of week
  const char *days[] = {"SUN","MON","TUE","WED","THU","FRI","SAT"};
  const char *months[] = {"JAN","FEB","MAR","APR","MAY","JUN",
                          "JUL","AUG","SEP","OCT","NOV","DEC"};
  char dateBuf[16];
  sprintf(dateBuf, "%s %s %d", days[now.dayOfTheWeek()],
          months[now.month()-1], now.day());
  display.setCursor(130, 8);
  display.print(dateBuf);

  // Battery
  int bat = getBat();
  char batBuf[6];
  sprintf(batBuf, "%d%%", bat);
  display.setCursor(260, 8);
  display.print(batBuf);

  // Divider
  display.drawLine(0, 28, 296, 28, EPD_LIGHT);

  // ---- Zone B: Today's sun info (y=28..39) ----
  display.setTextSize(1);
  display.setTextColor(EPD_BLACK);
  char srBuf[8], ssBuf[8];
  fmtSunTime(srBuf, todaySR);
  fmtSunTime(ssBuf, todaySS);

  char sunLine[40];
  sprintf(sunLine, "^ %s  v %s  day %dh%02dm", srBuf, ssBuf, dayH, dayM);
  display.setCursor(4, 31);
  display.print(sunLine);

  // Divider
  display.drawLine(0, 40, 296, 40, EPD_LIGHT);

  // ---- Zone C: Sine wave (y=40..81) ----
  int waveY = 60;
  int x0 = 10, x1 = 285, w = x1 - x0;

  // Draw sine wave
  for (int x = x0; x < x1; x++) {
    float frac = (float)(x - x0) / w;
    int py = waveY - sin(frac * 6.2832) * 12;
    display.drawPixel(x, py, EPD_DARK);
  }
  // Horizon line
  display.drawLine(x0, waveY, x1, waveY, EPD_LIGHT);

  // Sunrise dot (open)
  int srX = x0 + (long)todaySR * w / 1440;
  display.drawCircle(srX, waveY, 3, EPD_DARK);

  // Sunset dot (filled dark)
  int ssX = x0 + (long)todaySS * w / 1440;
  display.fillCircle(ssX, waveY, 3, EPD_DARK);

  // Current time dot (filled black, on the wave)
  int nowX = x0 + (long)nowMin * w / 1440;
  int nowY = waveY - sin((float)nowMin / 1440.0 * 6.2832) * 12;
  display.fillCircle(nowX, nowY, 4, EPD_BLACK);

  // Axis labels
  display.setTextSize(1);
  display.setTextColor(EPD_DARK);
  display.setCursor(x0, waveY + 14);
  display.print("0h");
  display.setCursor((x0 + x1) / 2 - 6, waveY + 14);
  display.print("12h");
  display.setCursor(x1 - 18, waveY + 14);
  display.print("24h");

  // Divider
  display.drawLine(0, 82, 296, 82, EPD_LIGHT);

  // ---- Zone D: 4-day forecast (y=82..127) ----
  display.setTextSize(1);
  display.setTextColor(EPD_BLACK);
  for (int i = 1; i <= 4; i++) {
    int y = 84 + (i - 1) * 11;
    int dl = sunsetMinutes[i] - sunriseMinutes[i];
    int dlH = dl / 60;
    int dlM = dl % 60;
    char sr[8], ss[8];
    fmtSunTime(sr, sunriseMinutes[i]);
    fmtSunTime(ss, sunsetMinutes[i]);
    char line[42];
    sprintf(line, "%s %2d  ^%-6s v%-6s %dh%02dm",
            months[forecastMonth[i]-1], forecastDay[i],
            sr, ss, dlH, dlM);
    display.setCursor(4, y);
    display.print(line);
  }

  display.display();
}

// ---- Setup ----
void setup() {
  Serial.begin(9600);
  display.begin(THINKINK_GRAYSCALE4);

  // Splash
  display.clearBuffer();
  display.setTextSize(2);
  display.setTextColor(EPD_BLACK);
  display.setCursor(10, 50);
  display.print("DAYCLOCK");
  display.display();

  // Init RTC
  if (!rtc.begin()) {
    display.clearBuffer();
    display.setTextSize(2);
    display.setTextColor(EPD_BLACK);
    display.setCursor(10, 50);
    display.print("RTC NOT FOUND");
    display.display();
    while (1) delay(1000);
  }
  if (rtc.lostPower()) {
    rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
  }

  DateTime now = rtc.now();
  recalcSolar(now);
  drawDisplay(now);
}

// ---- Loop ----
void loop() {
  delay(10000); // check every 10 seconds
  DateTime now = rtc.now();

  int m = now.minute();
  if (m == lastMinute) return;
  lastMinute = m;

  // Recalculate solar data on day change
  if (now.day() != cachedDay) {
    recalcSolar(now);
  }

  drawDisplay(now);
}
