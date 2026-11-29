/*
  Osiloskop Mini dengan ESP32 + OLED SSD1306
  ==========================================
  Cara kerja:
  Sinyal analog masuk lewat probe ke pin ADC ESP32 (GPIO34). Tegangan
  masukan dibagi dua oleh pembagi tegangan R1 10k + R2 10k, jadi alat
  ini aman mengukur sinyal 0-6,6 V (ADC ESP32 hanya tahan 0-3,3 V).
  Dioda Zener 3V3 di simpul ADC menjepit tegangan lebih supaya ADC
  tidak rusak bila probe tersentuh tegangan berlebih.

  ESP32 membaca 128 sampel dengan ADC 12-bit, mencari titik trigger
  (sinyal naik melewati setengah skala) supaya gelombang tidak
  lari-lari di layar, lalu menggambar bentuk gelombangnya di OLED
  SSD1306 128x64, lengkap dengan tegangan puncak-ke-puncak (Vpp)
  dan frekuensi sinyal.

  Wiring (lihat schematic.png):
    Probe sinyal -> R1 10k -> GPIO34 (simpul ADC)
    Simpul ADC   -> R2 10k -> GND, dan Zener 3V3 -> GND
    OLED SDA     -> GPIO21, OLED SCL -> GPIO22
    OLED VCC     -> 3V3,    OLED GND -> GND
    ESP32 VIN    -> USB 5V

  Video penjelasan (60 detik): link menyusul setelah upload
  Repo: https://github.com/oerban70-cloud/osiloskop-mini-esp32-oled
*/

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// ---------- Konfigurasi pin ----------
const uint8_t PIN_ADC_SINYAL = 34;  // ADC1 channel 6, hanya input
const uint8_t PIN_SDA_OLED   = 21;  // SDA bus I2C -> OLED SDA
const uint8_t PIN_SCL_OLED   = 22;  // SCL bus I2C -> OLED SCL

// ---------- Konfigurasi OLED ----------
const uint8_t ALAMAT_OLED    = 0x3C;  // alamat I2C OLED SSD1306
const uint8_t LEBAR_OLED     = 128;   // piksel
const uint8_t TINGGI_OLED    = 64;    // piksel
const int8_t  PIN_RESET_OLED = -1;    // OLED tanpa pin reset terpisah

// ---------- Konfigurasi ADC dan pembagi tegangan ----------
const uint8_t  RESOLUSI_ADC_BIT          = 12;    // ADC 12-bit: 0-4095
const uint16_t NILAI_ADC_MAKS            = 4095;  // nilai ADC tertinggi
const float    TEGANGAN_ADC_MAKS_V       = 3.3;   // ADC penuh pada 3,3 V
const float    FAKTOR_PEMBAGI_TEGANGAN   = 2.0;   // R1 10k + R2 10k = bagi 2
const float    TEGANGAN_MASUK_MAKS_V     = 6.6;   // 3,3 V x 2 (jangan dilewati)
const uint16_t AMBANG_TRIGGER_ADC        = 2048;  // setengah skala ADC

// ---------- Konfigurasi sampling ----------
const uint8_t  JUMLAH_SAMPEL      = 128;  // satu layar penuh (128 piksel)
const uint16_t JARAK_SAMPEL_US    = 200;  // jeda antar sampel (~5 kHz)
const uint32_t PERIODE_GAMBAR_MS  = 20;   // gambar ulang tiap 20 ms
const uint32_t PERIODE_SERIAL_MS  = 500;  // kirim Vpp + frekuensi tiap 500 ms
const uint32_t BAUD_SERIAL        = 115200;

// ---------- Tata letak layar OLED (piksel) ----------
const uint8_t TINGGI_AREA_GELOMBANG_PX = 48;  // baris 0-47: gelombang
const uint8_t BARIS_INFO_Y            = 54;  // baris 54: teks Vpp + frekuensi
const uint8_t JARAK_GRID_VERTIKAL_PX  = 16;  // garis grid tiap 16 piksel
const uint8_t TEKS_UKURAN_KECIL       = 1;   // font 6x8

// ---------- State ----------
uint16_t sampelAdc[JUMLAH_SAMPEL];
uint8_t  indeksTrigger = 0;
float    teganganPuncakKePuncakV = 0.0;
float    frekuensiHz = 0.0;
uint32_t waktuGambarTerakhirMs = 0;
uint32_t waktuSerialTerakhirMs = 0;

Adafruit_SSD1306 oled(LEBAR_OLED, TINGGI_OLED, &Wire, PIN_RESET_OLED);

// Baca 128 sampel dari ADC dengan jeda tetap antar sampel.
// Jeda dijaga dengan micros() supaya laju sampling stabil.
void bacaSampel() {
  for (uint8_t i = 0; i < JUMLAH_SAMPEL; i++) {
    const uint32_t awalUs = micros();
    sampelAdc[i] = analogRead(PIN_ADC_SINYAL);
    while (micros() - awalUs < JARAK_SAMPEL_US) {
      // tunggu sampai jeda sampel tercapai
    }
  }
}

// Cari indeks trigger pertama: sampel naik melewati ambang.
// Bila tidak ada persilangan naik, kembalikan 0 (gambar dari awal).
uint8_t cariIndeksTrigger() {
  for (uint8_t i = 1; i < JUMLAH_SAMPEL; i++) {
    if (sampelAdc[i - 1] < AMBANG_TRIGGER_ADC &&
        sampelAdc[i] >= AMBANG_TRIGGER_ADC) {
      return i;
    }
  }
  return 0;
}

// Hitung tegangan puncak-ke-puncak (volt, di sisi masukan probe).
// Rumus: (maks - min) / 4095 x 3,3 V x faktor pembagi (2x).
float hitungTeganganPuncakKePuncakV() {
  uint16_t nilaiMin = NILAI_ADC_MAKS;
  uint16_t nilaiMaks = 0;
  for (uint8_t i = 0; i < JUMLAH_SAMPEL; i++) {
    if (sampelAdc[i] < nilaiMin) {
      nilaiMin = sampelAdc[i];
    }
    if (sampelAdc[i] > nilaiMaks) {
      nilaiMaks = sampelAdc[i];
    }
  }
  const float selisihVoltAdc =
      (nilaiMaks - nilaiMin) * TEGANGAN_ADC_MAKS_V / NILAI_ADC_MAKS;
  return selisihVoltAdc * FAKTOR_PEMBAGI_TEGANGAN;
}

// Hitung frekuensi (Hz) dari jumlah persilangan naik ambang tengah.
// Jendela ukur = 128 sampel x 200 us = 25,6 ms.
float hitungFrekuensiHz() {
  uint8_t jumlahPersilanganNaik = 0;
  for (uint8_t i = 1; i < JUMLAH_SAMPEL; i++) {
    if (sampelAdc[i - 1] < AMBANG_TRIGGER_ADC &&
        sampelAdc[i] >= AMBANG_TRIGGER_ADC) {
      jumlahPersilanganNaik++;
    }
  }
  const float jendelaUkurDetik =
      JUMLAH_SAMPEL * JARAK_SAMPEL_US / 1000000.0;
  return jumlahPersilanganNaik / jendelaUkurDetik;
}

// Gambar garis grid tipis di area gelombang: garis tengah horizontal
// dan garis vertikal tiap 16 piksel.
void gambarGrid() {
  const uint8_t garisTengahY = TINGGI_AREA_GELOMBANG_PX / 2;
  oled.drawLine(0, garisTengahY, LEBAR_OLED - 1, garisTengahY, SSD1306_WHITE);
  for (uint8_t x = JARAK_GRID_VERTIKAL_PX; x < LEBAR_OLED;
       x += JARAK_GRID_VERTIKAL_PX) {
    oled.drawLine(x, 0, x, TINGGI_AREA_GELOMBANG_PX - 1, SSD1306_WHITE);
  }
}

// Gambar gelombang dari buffer sampel, dimulai dari titik trigger
// (buffer dibaca melingkar) supaya gambar diam di layar.
void gambarGelombang() {
  oled.clearDisplay();
  gambarGrid();
  for (uint8_t i = 0; i < JUMLAH_SAMPEL - 1; i++) {
    const uint8_t indeksSekarang =
        (indeksTrigger + i) % JUMLAH_SAMPEL;
    const uint8_t indeksBerikut =
        (indeksTrigger + i + 1) % JUMLAH_SAMPEL;
    const uint8_t ySekarang = TINGGI_AREA_GELOMBANG_PX - 1 -
        (sampelAdc[indeksSekarang] * (TINGGI_AREA_GELOMBANG_PX - 1) /
         NILAI_ADC_MAKS);
    const uint8_t yBerikut = TINGGI_AREA_GELOMBANG_PX - 1 -
        (sampelAdc[indeksBerikut] * (TINGGI_AREA_GELOMBANG_PX - 1) /
         NILAI_ADC_MAKS);
    oled.drawLine(i, ySekarang, i + 1, yBerikut, SSD1306_WHITE);
  }
  oled.setTextSize(TEKS_UKURAN_KECIL);
  oled.setTextColor(SSD1306_WHITE);
  oled.setCursor(0, BARIS_INFO_Y);
  oled.print("Vpp ");
  oled.print(teganganPuncakKePuncakV, 2);
  oled.print("V ");
  oled.print((int)frekuensiHz);
  oled.print("Hz");
  oled.display();
}

void setup() {
  Serial.begin(BAUD_SERIAL);
  analogReadResolution(RESOLUSI_ADC_BIT);
  analogSetAttenuation(ADC_11db);  // rentang ADC penuh 0-3,3 V
  pinMode(PIN_ADC_SINYAL, INPUT);
  Wire.begin(PIN_SDA_OLED, PIN_SCL_OLED);
  if (!oled.begin(SSD1306_SWITCHCAPVCC, ALAMAT_OLED)) {
    Serial.println("OLED tidak ditemukan di alamat 0x3C!");
    while (true) {
      delay(1000);
    }
  }
  oled.clearDisplay();
  oled.setTextSize(TEKS_UKURAN_KECIL);
  oled.setTextColor(SSD1306_WHITE);
  oled.setCursor(0, 0);
  oled.println("Osiloskop Mini");
  oled.println("ESP32 + OLED");
  oled.display();
  delay(1000);
  Serial.println("Osiloskop mini siap. Ukur sinyal 0-6,6 V.");
}

void loop() {
  bacaSampel();
  indeksTrigger = cariIndeksTrigger();
  teganganPuncakKePuncakV = hitungTeganganPuncakKePuncakV();
  frekuensiHz = hitungFrekuensiHz();

  const uint32_t sekarangMs = millis();
  if (sekarangMs - waktuGambarTerakhirMs >= PERIODE_GAMBAR_MS) {
    waktuGambarTerakhirMs = sekarangMs;
    gambarGelombang();
  }
  if (sekarangMs - waktuSerialTerakhirMs >= PERIODE_SERIAL_MS) {
    waktuSerialTerakhirMs = sekarangMs;
    Serial.print("Vpp: ");
    Serial.print(teganganPuncakKePuncakV, 2);
    Serial.print(" V, f: ");
    Serial.print((int)frekuensiHz);
    Serial.println(" Hz");
  }
}
