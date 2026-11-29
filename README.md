# Osiloskop Mini — ESP32 + OLED SSD1306

Sinyalmu berdenyut tapi bentuknya tidak pernah terlihat? Alat kecil ini
menggambar bentuk gelombangmu sendiri di layar OLED mungil — lengkap
dengan angka tegangan puncak-ke-puncak (Vpp) dan frekuensinya. Cocok
untuk mengintip sinyal PWM, keluaran sensor, atau gelombang audio
tanpa membeli osiloskop benaran.

Video penjelasan (60 detik):
https://www.youtube.com/shorts/YA5NyVx3DwA

## Komponen

| Bagian | Keterangan |
|---|---|
| ESP32 DevKit | Otak alat, ADC 12-bit |
| OLED SSD1306 128x64 I2C (0x3C) | Layar gelombang |
| Probe / jack input | Masuknya sinyal yang diukur |
| Resistor 10k (R1, seri) | Pembagi tegangan, sisi atas |
| Resistor 10k (R2, ke GND) | Pembagi tegangan, sisi bawah |
| Dioda Zener 3V3 | Proteksi ADC dari tegangan lebih |
| Adaptor USB 5V 2A | Catu ESP32 via VIN |

## Wiring

| Dari | Ke |
|---|---|
| Probe SINYAL | R1 10k → simpul ADC → ESP32 GPIO34 |
| Simpul ADC | R2 10k → GND |
| Simpul ADC | Zener 3V3 (katoda) → GND (anoda) |
| Probe GND | GND |
| OLED SDA | ESP32 GPIO21 |
| OLED SCL | ESP32 GPIO22 |
| OLED VCC | ESP32 3V3 |
| OLED GND | GND |
| Adaptor 5V | ESP32 VIN 5V |
| Adaptor GND | GND |

Skema lengkap: [schematic.png](schematic.png)

## Cara kerja

Sinyal masuk lewat probe, lalu dibagi dua oleh pembagi tegangan R1 10k
+ R2 10k — jadi alat ini aman mengukur sinyal 0–6,6 V, padahal ADC
ESP32 hanya tahan 0–3,3 V. Dioda Zener 3V3 di simpul ADC menjepit
tegangan lebih, supaya ADC tidak rusak bila probe tersentuh tegangan
berlebih.

Di dalam sketch, ESP32 membaca 128 sampel dengan ADC 12-bit (jeda
200 µs antar sampel, sekitar 5 kHz), lalu mencari titik trigger:
sampel pertama yang naik melewati setengah skala (2048). Gambar
gelombang dimulai dari titik itu, jadi gelombangnya diam di layar,
tidak lari-lari. Layar OLED menggambar ulang tiap 20 ms, dan baris
bawah menampilkan Vpp dan frekuensi sinyal.

Frekuensi dihitung dari jumlah persilangan naik dalam jendela ukur
25,6 ms (128 sampel × 200 µs). Vpp dihitung dari selisih sampel
tertinggi dan terendah, dikali 3,3 V / 4095, lalu dikali faktor
pembagi 2.

## Konfigurasi

Semua angka penting ada di bagian atas sketch sebagai konstanta
bernama — tidak ada magic number di tengah kode:

- `PIN_ADC_SINYAL = 34` — pin ADC (ADC1 channel 6, hanya input)
- `JARAK_SAMPEL_US = 200` — jeda antar sampel (laju ~5 kHz)
- `JUMLAH_SAMPEL = 128` — satu layar penuh (128 piksel)
- `AMBANG_TRIGGER_ADC = 2048` — setengah skala ADC
- `ALAMAT_OLED = 0x3C` — alamat I2C OLED SSD1306

Mau mengukur sinyal lebih cepat? Kecilkan `JARAK_SAMPEL_US` (batas
bawah sekitar 50 µs untuk ADC ESP32). Mau rentang ukur lebih lebar?
Naikkan R1 terhadap R2 — tapi hitung ulang `FAKTOR_PEMBAGI_TEGANGAN`
dan `TEGANGAN_MASUK_MAKS_V`, dan jangan lewati batas Zener 3V3.

## Hasil compile terverifikasi

- Board: ESP32 DevKit (`esp32:esp32:esp32`), core 4.0.0
- Sketch: 336.349 byte (25%) dari program storage 1.310.720 byte
- RAM: 25.144 byte (7%) dari 327.680 byte
- Library: Adafruit SSD1306 2.5.17, Adafruit GFX 2.0.0, Adafruit BusIO
  (lihat folder `libraries/`)

## Batas alat ini

Ini osiloskop mini untuk sinyal pelan (audio, PWM, sensor) — bukan
pengganti osiloskop benaran. Laju sampling sekitar 5 kHz, jadi sinyal
di atas kira-kira 1 kHz mulai terlihat berubah bentuk. Dan jangan
pernah mengukur tegangan di atas 6,6 V, atau tegangan AC PLN langsung
— alat ini hanya untuk sinyal DC kecil dari rangkaianmu sendiri.
