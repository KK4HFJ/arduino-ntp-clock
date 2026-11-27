// NtpClock - Ethernet NTP clock on a 16x2 I2C LCD, 12/24 h switch, automatic US daylight saving time
// Steve Spence (KK4HFJ) - https://kk4hfj.com/
// 2026 cleanup of the Instructable "Arduino Internet Time Client".
// NTP request code originated at openreefs.com; see README.md for the review notes.
//
//   Ethernet shield (W5100/W5500): D4, D10-D13
//   I2C LCD backpack: SDA A4, SCL A5
//   12/24 h switch: D5 to GND (open = 24 h, closed = 12 h, as in the original)
//   DST switch: D6 to GND (only used when AUTO_DST is 0: open = DST, closed = standard)

#include <SPI.h>
#include <Ethernet.h>
#include <EthernetUdp.h>
#include <TimeLib.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// ---- user settings ----------------------------------------------------
byte mac[] = { 0x90, 0xA2, 0xDA, 0x00, 0x23, 0x36 };
const char NTP_HOST[] = "pool.ntp.org";
const long STD_OFFSET = -5L * 3600;   // standard-time offset from UTC (US Eastern = -5 h)
#define AUTO_DST 1                    // 1 = US rule (2nd Sun Mar - 1st Sun Nov), 0 = use the D6 switch
const uint32_t SYNC_EVERY_S = 3600;
LiquidCrystal_I2C lcd(0x3F, 16, 2);   // 0x27 or 0x3F - run an I2C scanner if unsure
// -------------------------------------------------------------------------

const uint8_t FORMAT_PIN = 5, DST_PIN = 6;
const int NTP_PACKET_SIZE = 48;
byte packet[NTP_PACKET_SIZE];
EthernetUDP Udp;

// US rule since 2007: DST from 02:00 local standard time on the 2nd Sunday of March
// to 02:00 local daylight time (06:00 UTC for Eastern) on the 1st Sunday of November.
time_t nthSunday(int yr, int mon, int n) {
  tmElements_t tm = {0, 0, 0, 0, 1, (uint8_t)mon, (uint8_t)CalendarYrToTm(yr)};
  time_t first = makeTime(tm);
  int dow = weekday(first);                  // 1 = Sunday
  return first + ((8 - dow) % 7 + 7 * (n - 1)) * SECS_PER_DAY;
}

bool isUsDst(time_t utc) {
  int yr = year(utc);
  time_t start = nthSunday(yr, 3, 2) + 2 * SECS_PER_HOUR - STD_OFFSET;              // 02:00 std, in UTC
  time_t end = nthSunday(yr, 11, 1) + 2 * SECS_PER_HOUR - (STD_OFFSET + SECS_PER_HOUR); // 02:00 DST, in UTC
  return utc >= start && utc < end;
}

long localOffset(time_t utc) {
#if AUTO_DST
  return STD_OFFSET + (isUsDst(utc) ? SECS_PER_HOUR : 0);
#else
  return STD_OFFSET + (digitalRead(DST_PIN) == HIGH ? SECS_PER_HOUR : 0);
#endif
}

// Returns UTC, or 0 on failure. Called by the Time library via setSyncProvider().
// The clock runs on UTC; the local offset (and DST) is applied at display time,
// so the DST change happens on the second, not at the next hourly sync.
time_t getNtpTime() {
  while (Udp.parsePacket() > 0) Udp.flush();   // drop any stale reply
  memset(packet, 0, NTP_PACKET_SIZE);
  packet[0] = 0b11100011;   // LI unsync, version 4, client mode
  packet[2] = 6;            // poll interval
  packet[3] = 0xEC;         // precision
  packet[12] = 49; packet[13] = 0x4E; packet[14] = 49; packet[15] = 52;
  if (!Udp.beginPacket(NTP_HOST, 123)) return 0;   // DNS lookup each time: pool servers rotate
  Udp.write(packet, NTP_PACKET_SIZE);
  Udp.endPacket();

  uint32_t start = millis();
  while (millis() - start < 1500) {
    if (Udp.parsePacket() >= NTP_PACKET_SIZE) {
      Udp.read(packet, NTP_PACKET_SIZE);
      uint32_t secs1900 = (uint32_t)packet[40] << 24 | (uint32_t)packet[41] << 16 |
                          (uint32_t)packet[42] << 8 | packet[43];
      time_t utc = secs1900 - 2208988800UL;
      Serial.println(F("NTP sync ok"));
      return utc;
    }
  }
  Serial.println(F("NTP no reply"));
  return 0;
}

void print2(int v) { if (v < 10) lcd.print('0'); lcd.print(v); }

void showClock(time_t utc) {
  time_t t = utc + localOffset(utc);
  bool h24 = digitalRead(FORMAT_PIN) == HIGH;   // pull-up: open switch = 24 h
  lcd.setCursor(0, 0);
  print2(h24 ? hour(t) : hourFormat12(t));      // hourFormat12(): 12, 1..11 - never 00 or 010
  lcd.print(':'); print2(minute(t));
  lcd.print(':'); print2(second(t));
  lcd.print(h24 ? F(" 24") : (isPM(t) ? F(" PM") : F(" AM")));
  lcd.print(timeStatus() == timeSet ? ' ' : '*');   // * = last sync failed, running on the Arduino crystal

  lcd.setCursor(0, 1);
  print2(month(t)); lcd.print('/');
  print2(day(t)); lcd.print('/');
  lcd.print(year(t));
}

void setup() {
  Serial.begin(9600);
  pinMode(FORMAT_PIN, INPUT_PULLUP);
  pinMode(DST_PIN, INPUT_PULLUP);
  lcd.init();
  lcd.backlight();
  lcd.print(F("Getting address"));

  while (Ethernet.begin(mac, 10000, 4000) == 0) {   // keep retrying instead of hanging forever
    lcd.setCursor(0, 1); lcd.print(F("DHCP retry...  "));
    delay(5000);
  }
  Serial.print(F("IP ")); Serial.println(Ethernet.localIP());
  Udp.begin(8888);
  lcd.clear();
  setSyncInterval(10);            // retry every 10 s until the first good sync
  setSyncProvider(getNtpTime);
}

void loop() {
  static time_t shown = 0;
  static bool synced = false;
  Ethernet.maintain();
  time_t t = now();                // also runs the sync when it is due
  if (timeStatus() == timeNotSet) {
    lcd.setCursor(0, 0); lcd.print(F("Waiting for NTP"));
    return;
  }
  if (!synced) { synced = true; setSyncInterval(SYNC_EVERY_S); lcd.clear(); }
  if (t != shown) { shown = t; showClock(t); }
}
