// ==========================================
// KODE TOKEN BLYNK
// ==========================================
#define BLYNK_TEMPLATE_ID           "TMPL62H6Zlzij"
#define BLYNK_TEMPLATE_NAME         "RISTOP SYSTEM"
#define BLYNK_AUTH_TOKEN            "aIUc1qPuLefWxX2Ft1yf2OL8MffS1Uqo"

#define BLYNK_PRINT Serial

// ==========================================
// KONEKSI WIFI & THINGSPEAK
// ==========================================
char ssid[] = "Saturnus";
char pass[] = "senyumdulu";

// --- KREDENSIAL THINGSPEAK (ISI BAGIAN INI) ---
unsigned long myChannelNumber = 3332019;        // GANTI DENGAN CHANNEL ID THINGSPEAK KAMU
const char * myWriteAPIKey = "VPPNKTM0UXWC2KBJ"; // GANTI DENGAN WRITE API KEY THINGSPEAK KAMU

#include <WiFi.h>
#include <WiFiClient.h>
#include <BlynkSimpleEsp32.h>
#include <ThingSpeak.h> // Library ThingSpeak
#include <Keypad.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include "Adafruit_SHT31.h"
#include <Fuzzy.h> // Library eFLL

WiFiClient client; // Objek client untuk ThingSpeak

// =======================
// KONFIGURASI PIN AKTUATOR & INDIKATOR
// =======================
const int pinKipas  = 18; // Output PWM Gate MOSFET
const int pinHeater = 19; // Output Digital Relay
const int pinLed    = 2;  // Indikator Heater LED Built-in

// =======================
// INISIALISASI I2C & KEYPAD
// =======================
LiquidCrystal_I2C lcd(0x27, 16, 2);
Adafruit_SHT31 sht31 = Adafruit_SHT31();

const byte ROWS = 4;
const byte COLS = 4;
char keys[ROWS][COLS] = {
  {'1','2','3','A'},
  {'4','5','6','B'},
  {'7','8','9','C'},
  {'*','0','#','D'}
};
byte rowPins[ROWS] = {13, 12, 14, 27};
byte colPins[COLS] = {26, 25, 33, 32};
Keypad keypad = Keypad(makeKeymap(keys), rowPins, colPins, ROWS, COLS);

// =======================
// VARIABEL SISTEM
// =======================
String inputBuffer = "";
float setSuhu = 0.0;
bool inputSelesai = false;
unsigned long waktuSebelumnya = 0;
int tsCounter = 0; // Penghitung untuk jeda 15 detik ThingSpeak

Fuzzy *fuzzy = new Fuzzy();

void setup() {
  Serial.begin(115200);

  // Setup Pin & Matikan Semua Aktuator
  pinMode(pinKipas, OUTPUT);
  pinMode(pinHeater, OUTPUT);
  pinMode(pinLed, OUTPUT);      
  digitalWrite(pinHeater, LOW); 
  digitalWrite(pinLed, LOW);    
  analogWrite(pinKipas, 0);     

  // Setup LCD & Sensor
  lcd.begin();                     
  lcd.backlight();
  if (!sht31.begin(0x44)) {
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("SHT31 ERROR!");
    Serial.println("SHT31 ERROR! Cek kabel I2C.");
    while (1) delay(1); 
  }

  // ==========================================
  // PROSES KONEKSI BLYNK, WIFI & THINGSPEAK
  // ==========================================
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Koneksi WiFi &");
  lcd.setCursor(0, 1);
  lcd.print("Blynk Server...");
  
  Serial.println("Menghubungkan ke WiFi dan Server Blynk...");
  
  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass);

  // Inisialisasi ThingSpeak setelah WiFi terkoneksi oleh Blynk
  ThingSpeak.begin(client); 

  Serial.println("Blynk & ThingSpeak Siap!");
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Sistem Online!");
  lcd.setCursor(0, 1);
  lcd.print("Alat Siap.");
  delay(2000);

  // Bangun Otak AI Fuzzy
  setupFuzzy();

  tampilkanMenuAwal();
}

void loop() {
  // Wajib ada agar Blynk tidak terputus
  Blynk.run(); 

  // Membaca input Keypad
  char key = keypad.getKey();

  // FITUR RESET (TOMBOL *)
  if (key == 'B') {
    inputSelesai = false;
    inputBuffer = "";
    analogWrite(pinKipas, 0);     
    digitalWrite(pinHeater, LOW);
    digitalWrite(pinLed, LOW);    
    tampilkanMenuAwal();
    
    Blynk.virtualWrite(V4, 0); 
    Blynk.virtualWrite(V2, 0); 
    Blynk.virtualWrite(V3, 0); 
  }

  // FASE 1: MENUNGGU INPUT KEYPAD
  if (!inputSelesai) {
    if (key) {
      if (key >= '0' && key <= '9') {
        inputBuffer += key;
        lcd.setCursor(6, 1);
        lcd.print(inputBuffer);
      } 
      else if (key == 'A') {
        if (inputBuffer.length() > 0) {
          float nilaiCek = inputBuffer.toFloat();
          if (nilaiCek >= 25.0 && nilaiCek <= 30.0) {
            setSuhu = nilaiCek;
            inputSelesai = true;
            
            lcd.clear();
            lcd.setCursor(0, 0);
            lcd.print("Target Disimpan!");
            
            Blynk.virtualWrite(V4, setSuhu);
            
            delay(1500);
            lcd.clear();
            tsCounter = 0; // Reset counter ThingSpeak saat mulai
          } else {
            lcd.clear();
            lcd.setCursor(0, 0);
            lcd.print("Gagal! Rentang:");
            lcd.setCursor(0, 1);
            lcd.print("25-30 Celcius");
            delay(2500);
            inputBuffer = "";
            tampilkanMenuAwal();
          }
        }
      }
    }
  } 
  
  // FASE 2: KENDALI OTOMATIS & PENGIRIMAN DATA IOT
  else {
    unsigned long waktuSekarang = millis();
    
    // Update setiap 1 detik
    if (waktuSekarang - waktuSebelumnya >= 1000) {
      waktuSebelumnya = waktuSekarang;
      
      float suhu = sht31.readTemperature();
      float rh = sht31.readHumidity();

      if (!isnan(suhu) && !isnan(rh)) {
        
        // --- KOREKSI KALIBRASI SENSOR SHT31 ---
        rh = rh - 20.0; 
        
        float errorSuhu = suhu - setSuhu;
        fuzzy->setInput(1, errorSuhu); 
        fuzzy->setInput(2, rh);        
        fuzzy->fuzzify();
        float outKipas  = fuzzy->defuzzify(1); 
        float outHeater = fuzzy->defuzzify(2); 

        analogWrite(pinKipas, (int)outKipas); 
        int statusHtr = 0;

        if (outHeater >= 50.0) {
          digitalWrite(pinHeater, HIGH); 
          digitalWrite(pinLed, HIGH);
          statusHtr = 1;    
        } else {
          digitalWrite(pinHeater, LOW);  
          digitalWrite(pinLed, LOW); 
          statusHtr = 0;    
        }

        // --- UPDATE TAMPILAN LCD ---
        lcd.setCursor(0, 0);
        lcd.print("S:"); lcd.print(suhu, 1); lcd.print("C ");
        lcd.setCursor(8, 0);
        lcd.print("RH:"); lcd.print(rh, 0); lcd.print("%  "); 

        lcd.setCursor(0, 1);
        lcd.print("T:"); lcd.print(setSuhu, 0); lcd.print("C  ");
        lcd.setCursor(8, 1);
        lcd.print("PWM:"); lcd.print((int)outKipas); lcd.print("   "); 

        // --- PENGIRIMAN DATA KE SERVER BLYNK (Tiap Detik) ---
        Blynk.virtualWrite(V0, suhu);
        Blynk.virtualWrite(V1, rh);
        Blynk.virtualWrite(V2, (int)outKipas);
        Blynk.virtualWrite(V3, statusHtr);

        // --- PENGIRIMAN DATA KE THINGSPEAK (Tiap 15 Detik) ---
        tsCounter++; // Tambah 1 setiap detik
        if (tsCounter >= 15) {
          tsCounter = 0; // Reset counter
          
          // Mengisi data ke Field ThingSpeak
          ThingSpeak.setField(1, suhu);
          ThingSpeak.setField(2, rh);
          ThingSpeak.setField(3, setSuhu);
          ThingSpeak.setField(4, (int)outKipas);
          
          // Kirim ke ThingSpeak
          int x = ThingSpeak.writeFields(myChannelNumber, myWriteAPIKey);
          if(x == 200){
            Serial.println("ThingSpeak Berhasil Diupdate!");
          } else {
            Serial.println("ThingSpeak Gagal. Error: " + String(x));
          }
        }
      }
    }
  }
}

void tampilkanMenuAwal() {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Masukkan Target:");
  lcd.setCursor(0, 1);
  lcd.print("Suhu: ");
}

// ==========================================
// KONFIGURASI PARAMETER FUZZY MAMDANI (eFLL)
// ==========================================
void setupFuzzy() {
  FuzzyInput *error_suhu = new FuzzyInput(1);
  FuzzySet *dingin = new FuzzySet(-20, -20, -1, 0);
  error_suhu->addFuzzySet(dingin);
  FuzzySet *normalS = new FuzzySet(-1, 0, 0, 1); 
  error_suhu->addFuzzySet(normalS);
  FuzzySet *panas = new FuzzySet(0, 1, 20, 20);
  error_suhu->addFuzzySet(panas);
  fuzzy->addFuzzyInput(error_suhu);

  FuzzyInput *kelembapan = new FuzzyInput(2);
  FuzzySet *kering = new FuzzySet(0, 0, 45, 55);
  kelembapan->addFuzzySet(kering);
  FuzzySet *normalH = new FuzzySet(45, 55, 55, 65); 
  kelembapan->addFuzzySet(normalH);
  FuzzySet *lembap = new FuzzySet(55, 65, 100, 100);
  kelembapan->addFuzzySet(lembap);
  fuzzy->addFuzzyInput(kelembapan);

  FuzzyOutput *pwm_kipas = new FuzzyOutput(1);
  FuzzySet *mati = new FuzzySet(0, 0, 30, 60);
  pwm_kipas->addFuzzySet(mati);
  FuzzySet *sedang = new FuzzySet(40, 127, 127, 200); 
  pwm_kipas->addFuzzySet(sedang);
  FuzzySet *cepat = new FuzzySet(150, 220, 255, 255);
  pwm_kipas->addFuzzySet(cepat);
  fuzzy->addFuzzyOutput(pwm_kipas);

  FuzzyOutput *status_heater = new FuzzyOutput(2);
  FuzzySet *off = new FuzzySet(0, 0, 40, 50);
  status_heater->addFuzzySet(off);
  FuzzySet *on = new FuzzySet(50, 60, 100, 100);
  status_heater->addFuzzySet(on);
  fuzzy->addFuzzyOutput(status_heater);

  FuzzyRuleAntecedent *if1 = new FuzzyRuleAntecedent(); if1->joinWithAND(dingin, kering);
  FuzzyRuleConsequent *then1 = new FuzzyRuleConsequent(); then1->addOutput(sedang); then1->addOutput(on);
  FuzzyRule *r1 = new FuzzyRule(1, if1, then1); fuzzy->addFuzzyRule(r1);

  FuzzyRuleAntecedent *if2 = new FuzzyRuleAntecedent(); if2->joinWithAND(dingin, normalH);
  FuzzyRuleConsequent *then2 = new FuzzyRuleConsequent(); then2->addOutput(sedang); then2->addOutput(on);
  FuzzyRule *r2 = new FuzzyRule(2, if2, then2); fuzzy->addFuzzyRule(r2);

  FuzzyRuleAntecedent *if3 = new FuzzyRuleAntecedent(); if3->joinWithAND(dingin, lembap);
  FuzzyRuleConsequent *then3 = new FuzzyRuleConsequent(); then3->addOutput(cepat); then3->addOutput(on);
  FuzzyRule *r3 = new FuzzyRule(3, if3, then3); fuzzy->addFuzzyRule(r3);

  FuzzyRuleAntecedent *if4 = new FuzzyRuleAntecedent(); if4->joinWithAND(normalS, kering);
  FuzzyRuleConsequent *then4 = new FuzzyRuleConsequent(); then4->addOutput(mati); then4->addOutput(off);
  FuzzyRule *r4 = new FuzzyRule(4, if4, then4); fuzzy->addFuzzyRule(r4);

  FuzzyRuleAntecedent *if5 = new FuzzyRuleAntecedent(); if5->joinWithAND(normalS, normalH);
  FuzzyRuleConsequent *then5 = new FuzzyRuleConsequent(); then5->addOutput(mati); then5->addOutput(off);
  FuzzyRule *r5 = new FuzzyRule(5, if5, then5); fuzzy->addFuzzyRule(r5);

  FuzzyRuleAntecedent *if6 = new FuzzyRuleAntecedent(); if6->joinWithAND(normalS, lembap);
  FuzzyRuleConsequent *then6 = new FuzzyRuleConsequent(); then6->addOutput(sedang); then6->addOutput(off);
  FuzzyRule *r6 = new FuzzyRule(6, if6, then6); fuzzy->addFuzzyRule(r6);

  FuzzyRuleAntecedent *if7 = new FuzzyRuleAntecedent(); if7->joinWithAND(panas, kering);
  FuzzyRuleConsequent *then7 = new FuzzyRuleConsequent(); then7->addOutput(cepat); then7->addOutput(off);
  FuzzyRule *r7 = new FuzzyRule(7, if7, then7); fuzzy->addFuzzyRule(r7);

  FuzzyRuleAntecedent *if8 = new FuzzyRuleAntecedent(); if8->joinWithAND(panas, normalH);
  FuzzyRuleConsequent *then8 = new FuzzyRuleConsequent(); then8->addOutput(cepat); then8->addOutput(off);
  FuzzyRule *r8 = new FuzzyRule(8, if8, then8); fuzzy->addFuzzyRule(r8);

  FuzzyRuleAntecedent *if9 = new FuzzyRuleAntecedent(); if9->joinWithAND(panas, lembap);
  FuzzyRuleConsequent *then9 = new FuzzyRuleConsequent(); then9->addOutput(cepat); then9->addOutput(off);
  FuzzyRule *r9 = new FuzzyRule(9, if9, then9); fuzzy->addFuzzyRule(r9);
}