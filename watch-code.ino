#include <Adafruit_GFX.h>
#include <Adafruit_GC9A01A.h>
#include <SPI.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include "time.h"
#include <math.h>

#define TFT_CS   7
#define TFT_DC   10
#define TFT_RST  6
#define TFT_MOSI 2
#define TFT_SCLK 4
#define BUTTON_PIN 8

SPIClass mySPI(FSPI);
Adafruit_GC9A01A tft(&mySPI, TFT_DC, TFT_CS, TFT_RST);

GFXcanvas16 canvas(240, 240);

#define CX 120
#define CY 120

uint16_t colorSilver;
uint16_t colorGrey;
uint16_t colorBg;
uint16_t colorAccent; // dijital saatin ikinci rengi

// ---- WiFi bilgilerini buraya yaz ----
const char* ssid = "(WRITE YOUR OWN WIFI)";
const char* password = "(WRITE YOUR OWN WIFI PASSWORD)";

// ---- Türkiye saat dilimi ayarları ----
const long  gmtOffset_sec = 3 * 3600;
const int   daylightOffset_sec = 0;

int saat = 15;
int dakika = 54;
int saniye = 0;

// ---- Tarih ----
int gun = 15;
int ay = 8;
int yil = 2026;

unsigned long oncekiMillis = 0;
const unsigned long saniyeAraligi = 1000;

// ---- Buton ve renk durumu ----
bool digitalKirmizi = false; // false: gümüş, true: kırmızı
bool lastButtonState = HIGH;
unsigned long lastDebounceTime = 0;
const unsigned long debounceDelay = 50;

void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(BUTTON_PIN, INPUT_PULLUP);

  mySPI.begin(TFT_SCLK, -1, TFT_MOSI, TFT_CS);
  tft.begin(40000000);
  tft.setRotation(1);

  colorSilver = tft.color565(200, 200, 210);
  colorGrey   = tft.color565(70, 70, 75);
  colorBg     = tft.color565(10, 10, 15);
  colorAccent = tft.color565(255, 60, 60); // kırmızımsı ton

  wifiIleSaatiAyarla();

  oncekiMillis = millis();
  saatiCizVeGoster();
}

void loop() {
  // ---- Buton kontrolü (her turda) ----
  bool reading = digitalRead(BUTTON_PIN);

  if (reading != lastButtonState) {
    lastDebounceTime = millis();
  }

  if ((millis() - lastDebounceTime) > debounceDelay) {
    if (reading == LOW && lastButtonState == HIGH) {
      digitalKirmizi = !digitalKirmizi;
      Serial.println("Buton basildi, renk degisti.");
      saatiCizVeGoster(); // renk değişikliğini hemen ekrana yansıt
    }
  }
  lastButtonState = reading;

  // ---- Saniye sayacı ----
  unsigned long simdikiMillis = millis();
  if (simdikiMillis - oncekiMillis >= saniyeAraligi) {
    oncekiMillis += saniyeAraligi;

    saniye++;
    if (saniye >= 60) {
      saniye = 0;
      dakika++;
      if (dakika >= 60) {
        dakika = 0;
        saat++;
        if (saat >= 24) {
          saat = 0;
          tarihiIlerlet(); // gece yarısı geçince tarihi bir gün ilerlet
        }
      }
    }

    saatiCizVeGoster();
  }
}

// ---- Ay içindeki gün sayısını hesaplar (artık yıl dahil) ----
int ayGunSayisi(int ayDeger, int yilDeger) {
  int gunler[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (ayDeger == 2) {
    bool artikYil = (yilDeger % 4 == 0 && yilDeger % 100 != 0) || (yilDeger % 400 == 0);
    return artikYil ? 29 : 28;
  }
  return gunler[ayDeger - 1];
}

// ---- Tarihi bir gün ilerletir (ay/yıl geçişlerini hesaba katar) ----
void tarihiIlerlet() {
  gun++;
  if (gun > ayGunSayisi(ay, yil)) {
    gun = 1;
    ay++;
    if (ay > 12) {
      ay = 1;
      yil++;
    }
  }
}

// ---- WiFi'a bağlanıp önce NTP, olmazsa HTTP ile saat ve tarih çeker ----
void wifiIleSaatiAyarla() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  Serial.print("WiFi'a baglaniliyor");

  unsigned long baslangic = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - baslangic < 15000) {
    delay(300);
    Serial.print(".");
  }

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("\nWiFi baglanamadi (durum kodu: " + String(WiFi.status()) + "), varsayilan saatle devam ediliyor.");
    return;
  }

  Serial.println("\nWiFi baglandi. IP adresi: " + WiFi.localIP().toString());
  Serial.println("NTP ile saat/tarih deneniyor...");

  configTime(gmtOffset_sec, daylightOffset_sec, "tr.pool.ntp.org", "time.google.com", "pool.ntp.org");

  struct tm zamanBilgisi;
  bool alindi = false;

  for (int deneme = 0; deneme < 5 && !alindi; deneme++) {
    if (getLocalTime(&zamanBilgisi, 5000)) {
      alindi = true;
    } else {
      Serial.println("NTP denemesi " + String(deneme + 1) + " basarisiz.");
      delay(1000);
    }
  }

  if (alindi) {
    saat = zamanBilgisi.tm_hour;
    dakika = zamanBilgisi.tm_min;
    saniye = zamanBilgisi.tm_sec;
    gun = zamanBilgisi.tm_mday;
    ay = zamanBilgisi.tm_mon + 1;   // tm_mon 0-11 arası döner, +1 gerekiyor
    yil = zamanBilgisi.tm_year + 1900; // tm_year 1900'den itibaren fark verir

    Serial.println("NTP ile alindi: " + String(gun) + "/" + String(ay) + "/" + String(yil) +
                    " " + String(saat) + ":" + String(dakika) + ":" + String(saniye));
  } else {
    Serial.println("NTP basarisiz, HTTP ile deneniyor...");
    if (httpIleSaatiAl()) {
      Serial.println("HTTP ile alindi: " + String(gun) + "/" + String(ay) + "/" + String(yil) +
                      " " + String(saat) + ":" + String(dakika) + ":" + String(saniye));
    } else {
      Serial.println("HTTP de basarisiz, varsayilan tarih/saat kullanilacak.");
    }
  }

  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
}

bool httpIleSaatiAl() {
  HTTPClient http;
  http.begin("(FIND YOUR HTTP THAT WHERE YOU LIVE");
  int httpCode = http.GET();

  bool basarili = false;

  if (httpCode == 200) {
    String payload = http.getString();
    int index = payload.indexOf("\"datetime\":\"");
    if (index != -1) {
      String zamanStr = payload.substring(index + 12, index + 12 + 19);
      // Format: 2026-08-15T18:23:45
      yil    = zamanStr.substring(0, 4).toInt();
      ay     = zamanStr.substring(5, 7).toInt();
      gun    = zamanStr.substring(8, 10).toInt();
      saat   = zamanStr.substring(11, 13).toInt();
      dakika = zamanStr.substring(14, 16).toInt();
      saniye = zamanStr.substring(17, 19).toInt();
      basarili = true;
    }
  } else {
    Serial.println("HTTP hata kodu: " + String(httpCode));
  }

  http.end();
  return basarili;
}

void saatiCizVeGoster() {
  canvas.fillScreen(colorBg);

  kadraniCiz();

  float saatAci   = (saat % 12 + dakika / 60.0) * 30;
  float dakikaAci = (dakika + saniye / 60.0) * 6;
  float saniyeAci = saniye * 6;

  ibreCiz(saatAci, 50, 6, colorSilver);
  ibreCiz(dakikaAci, 75, 4, colorSilver);
  ibreCiz(saniyeAci, 90, 2, GC9A01A_RED);
  canvas.fillCircle(CX, CY, 5, GC9A01A_RED);

  dijitalSaatiCiz();
  tarihiCiz();

  tft.drawRGBBitmap(0, 0, canvas.getBuffer(), 240, 240);
}

void kadraniCiz() {
  canvas.drawCircle(CX, CY, 118, colorSilver);
  canvas.drawCircle(CX, CY, 117, colorSilver);

  for (int i = 0; i < 60; i++) {
    float aci = i * 6;
    float rad = (aci - 90) * PI / 180.0;
    bool buyukCizgi = (i % 5 == 0);

    int disR = 114;
    int icR = buyukCizgi ? 98 : 106;

    int x0 = CX + cos(rad) * disR;
    int y0 = CY + sin(rad) * disR;
    int x1 = CX + cos(rad) * icR;
    int y1 = CY + sin(rad) * icR;

    canvas.drawLine(x0, y0, x1, y1, buyukCizgi ? colorSilver : colorGrey);
  }

  const char* rakamlar[12] = {"12","1","2","3","4","5","6","7","8","9","10","11"};
  canvas.setTextColor(colorSilver);
  canvas.setTextSize(2);

  int numRadius = 82;
  for (int i = 0; i < 12; i++) {
    float aci = i * 30;
    float rad = (aci - 90) * PI / 180.0;
    int x = CX + cos(rad) * numRadius;
    int y = CY + sin(rad) * numRadius;

    int16_t bx, by;
    uint16_t bw, bh;
    canvas.getTextBounds(rakamlar[i], 0, 0, &bx, &by, &bw, &bh);
    canvas.setCursor(x - bw / 2, y - bh / 2);
    canvas.print(rakamlar[i]);
  }
}

void dijitalSaatiCiz() {
  char buffer[9];
  sprintf(buffer, "%02d:%02d:%02d", saat, dakika, saniye);

  canvas.setTextColor(digitalKirmizi ? colorAccent : colorSilver);
  canvas.setTextSize(1);

  int16_t bx, by;
  uint16_t bw, bh;
  canvas.getTextBounds(buffer, 0, 0, &bx, &by, &bw, &bh);

  int xPos = CX - bw / 2;
  int yPos = CY + 45;

  canvas.setCursor(xPos, yPos);
  canvas.print(buffer);
}

// ---- Tarihi ekranın üst tarafına, 15/08/2026 formatında çizer ----
void tarihiCiz() {
  char buffer[11];
  sprintf(buffer, "%02d/%02d/%04d", gun, ay, yil);

  canvas.setTextColor(colorSilver);
  canvas.setTextSize(1);

  int16_t bx, by;
  uint16_t bw, bh;
  canvas.getTextBounds(buffer, 0, 0, &bx, &by, &bw, &bh);

  int xPos = CX - bw / 2;
  int yPos = CY - 50; // üst tarafa, kadranın içinde kalacak şekilde

  canvas.setCursor(xPos, yPos);
  canvas.print(buffer);
}

void ibreCiz(float aciDeg, int uzunluk, int kalinlik, uint16_t renk) {
  float rad = (aciDeg - 90) * PI / 180.0;
  int x1 = CX + cos(rad) * uzunluk;
  int y1 = CY + sin(rad) * uzunluk;
  kalinCizgi(CX, CY, x1, y1, kalinlik, renk);
}

void kalinCizgi(int x0, int y0, int x1, int y1, int kalinlik, uint16_t renk) {
  float dx = x1 - x0;
  float dy = y1 - y0;
  float uzunluk = sqrt(dx * dx + dy * dy);
  if (uzunluk == 0) return;

  float px = -dy / uzunluk;
  float py = dx / uzunluk;
  int yaris = kalinlik / 2;

  for (int i = -yaris; i <= yaris; i++) {
    int ox = round(px * i);
    int oy = round(py * i);
    canvas.drawLine(x0 + ox, y0 + oy, x1 + ox, y1 + oy, renk);
  }
}
