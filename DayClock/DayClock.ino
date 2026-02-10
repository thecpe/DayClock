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

#define SF_LAT   37.7749
#define SF_LON  -122.4194
#define VBATPIN A7

int srMin[2];
int ssMin[2];
int cachedDay = -1;
int lastMinute = -1;

int getBat() {
  float v = analogRead(VBATPIN) * 2 * 3.3 / 1024;
  int p = (v - 3.2) * 100;
  return (p > 100) ? 100 : (p < 0) ? 0 : p;
}

bool isDST(int year, int month, int day) {
  if (month < 3 || month > 11) return false;
  if (month > 3 && month < 11) return true;
  static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
  int y = year;
  if (month < 3) y--;
  int dow1 = (y + y/4 - y/100 + y/400 + t[month-1] + 1) % 7;
  if (month == 3) {
    int secondSun = (dow1 == 0) ? 8 : (7 - dow1) + 8;
    return day >= secondSun;
  }
  int firstSun = (dow1 == 0) ? 1 : (7 - dow1) + 1;
  return day < firstSun;
}

void calcSunTimes(int year, int month, int day, int tzOffset,
                  int &sr, int &ss) {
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
  float decl = -23.44 * cos((PI / 180.0) * (360.0 / 365.0) * (N + 10));
  float decRad = decl * PI / 180.0;
  float cosHA = -tan(latRad) * tan(decRad);
  if (cosHA > 1.0) cosHA = 1.0;
  if (cosHA < -1.0) cosHA = -1.0;
  float ha = acos(cosHA) * 180.0 / PI;
  float noon = 720.0 - 4.0 * SF_LON;
  float srL = noon - 4.0 * ha + tzOffset * 60.0;
  float ssL = noon + 4.0 * ha + tzOffset * 60.0;
  if (srL < 0) srL += 1440; if (srL >= 1440) srL -= 1440;
  if (ssL < 0) ssL += 1440; if (ssL >= 1440) ssL -= 1440;
  sr = (int)(srL + 0.5);
  ss = (int)(ssL + 0.5);
}

void recalcSolar(DateTime now) {
  cachedDay = now.day();
  for (int i = 0; i < 2; i++) {
    DateTime d = now + TimeSpan(i, 0, 0, 0);
    int tz = isDST(d.year(), d.month(), d.day()) ? -7 : -8;
    calcSunTimes(d.year(), d.month(), d.day(), tz, srMin[i], ssMin[i]);
  }
}

void drawDisplay(DateTime now) {
  display.clearBuffer();

  int h = now.hour();
  int m = now.minute();
  int nowMin = h * 60 + m;
  int todaySR = srMin[0];
  int todaySS = ssMin[0];
  int tmrwSR = srMin[1];

  // Main countdown - big
  int till;
  if (nowMin >= todaySR && nowMin < todaySS) {
    till = todaySS - nowMin;
  } else if (nowMin < todaySR) {
    till = todaySR - nowMin;
  } else {
    till = (1440 - nowMin) + tmrwSR;
  }

  display.setTextSize(3);
  display.setTextColor(EPD_BLACK);
  display.setCursor(4, 4);
  display.print('-');
  display.print(till / 60);
  display.print(':');
  if (till % 60 < 10) display.print('0');
  display.print(till % 60);

  // Label under main countdown
  display.setTextSize(1);
  display.setTextColor(EPD_BLACK);
  display.setCursor(4, 30);
  bool sunUp = (nowMin >= todaySR && nowMin < todaySS);
  if (sunUp) display.print(F("tilset"));
  else display.print(F("tilrise"));

  // Secondary elapsed
  display.setTextSize(2);
  display.setTextColor(EPD_DARK);
  display.setCursor(160, 4);
  int past;
  if (sunUp) {
    past = nowMin - todaySR;
  } else if (nowMin >= todaySS) {
    past = nowMin - todaySS;
  } else {
    past = (1440 - todaySS) + nowMin;
  }
  display.print('+');
  display.print(past / 60);
  display.print(':');
  if (past % 60 < 10) display.print('0');
  display.print(past % 60);

  // Label under secondary
  display.setTextSize(1);
  display.setCursor(160, 22);
  if (sunUp) display.print(F("pastrise"));
  else display.print(F("pastset"));

  // Small clock time
  display.setTextColor(EPD_DARK);
  display.setCursor(4, 42);
  display.print(h);
  display.print(':');
  if (m < 10) display.print('0');
  display.print(m);

  // Sine wave
  int waveY = 80;
  int x0 = 10, x1 = 285, w = x1 - x0;
  int spanMin = (1440 - todaySR) + tmrwSR;

  for (int x = x0; x <= x1; x++) {
    float ang = (float)(x - x0) / w * 6.2832;
    int py = waveY - (int)(sin(ang) * 15);
    display.drawPixel(x, py, EPD_DARK);
  }
  display.drawLine(x0, waveY, x1, waveY, EPD_LIGHT);

  // Current position dot only
  int nowOff = (nowMin >= todaySR) ? (nowMin - todaySR) : ((1440 - todaySR) + nowMin);
  if (nowOff > spanMin) nowOff = spanMin;
  int nowX = x0 + (long)nowOff * w / spanMin;
  float nowAng = (float)nowOff / spanMin * 6.2832;
  int nowY = waveY - (int)(sin(nowAng) * 15);
  display.fillCircle(nowX, nowY, 5, EPD_BLACK);

  // Bottom left: city + company
  display.setTextSize(1);
  display.setTextColor(EPD_DARK);
  display.setCursor(4, 118);
  display.print(F("Paragonday Systems"));
  display.setCursor(210, 118);
  display.print(F("San Francisco"));

  display.display();
}

void setup() {
  Serial.begin(9600);
  delay(1000);
  display.begin(THINKINK_GRAYSCALE4);
  Wire.begin();
  if (!rtc.begin()) {
    display.clearBuffer();
    display.setTextSize(2);
    display.setTextColor(EPD_BLACK);
    display.setCursor(10, 50);
    display.print(F("NO RTC"));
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

void loop() {
  delay(10000);
  DateTime now = rtc.now();
  int m = now.minute();
  if (m == lastMinute) return;
  lastMinute = m;
  if (now.day() != cachedDay) recalcSolar(now);
  drawDisplay(now);
}
