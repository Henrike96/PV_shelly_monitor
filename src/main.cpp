#include <Wire.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
// Hilfsfunktion: aktuelle Uhrzeit holen
#include <time.h>
#include "SH1106Wire.h" // oder #include "SSD1306Wire.h" für SSD1306
#include <Preferences.h> // für EEPROM speichern
Preferences prefs;

#define SDA_PIN 21
#define SCL_PIN 22

SH1106Wire display(0x3C, SDA_PIN, SCL_PIN); // Adresse meist 0x3C

// WLAN Einstellungen
#define SHELLWLAN

#define NEW_START_ENERGY_VALUE 0

#ifdef SHELLWLAN
const char* ssid = "ShellyPlus1PM-B48A0A218EFC";
const char* password = "HeMo9691.";
const char* id = "192.168.0.69";
#else
const char* ssid = "Vodafone-783D";
const char* password = "mMQLnDBqmbAJ8Ft3";
const char* id = "192.168.0.78";
#endif



const char* shellyURL = "/rpc/Switch.GetStatus?id=0";
char result[100];

float energy_0 = -1; // Startwert für Totalenergie
float energy_0_today = -1; // Startwert für Totalenergie
unsigned long min_0_ts = 0; // Start-Minuten-Timestamp
unsigned long min_0_ts_today = 0; // Start-Minuten-Timestamp heute
char start_time_str[20] = ""; // Startzeit als String

char start_time_str_today[20] = ""; // Startzeit als String

// Funktionsprototypen
void update_start_energy_today(float energy, unsigned long minute_ts);
void update_start_energy(float energy, unsigned long minute_ts);
void calculate_energy(float &energy, float total_energy, float energy_0);
void convertTimestampToTime(unsigned long timestamp, char *time_str);
void drawOnDisplay(float power, float energy_today, const char *start_time_str_today, float energy_total, const char *start_time_str);



void setup() {
    Serial.begin(115200);
    display.init();
    display.clear();
    display.setFont(ArialMT_Plain_16);

    strcpy(result, "http://");
    strcat(result, id);
    strcat(result, shellyURL);

    Serial.begin(115200);
    Serial.print("Shelly URL: ");
    Serial.println(result);


    display.drawString(0, 0, "Verbinde...");
    display.display();

    Serial.print("Verbinde WLAN...");
    Serial.println(ssid);

    WiFi.begin(ssid, password); 

    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
    }
    
    display.clear();
    display.drawString(0, 0, "Verbunden!");
    display.display();
    Serial.println("Verbunden!");


    #if NEW_START_ENERGY_VALUE

    WiFiClient client;
    HTTPClient http;
    http.begin(client, result);
    int httpCode = http.GET();
    if (httpCode == 200) {
        String payload = http.getString();
        StaticJsonDocument<512> doc;
        DeserializationError error = deserializeJson(doc, payload);
        if (!error) {
            float energy = doc["aenergy"]["total"];
            energy_0_today = energy; // Startwert für Tagesenergie setzen
            energy_0 = energy; // Startwert für komplette Energie setzen
            // Minuten-Timestamp holen
            unsigned long minute_ts = doc["aenergy"]["minute_ts"] | 0;
            min_0_ts = minute_ts;
            min_0_ts_today = minute_ts;

            // Minuten-Timestamp in Zeit umwandeln
            Serial.print("Start-Minuten-Timestamp: ");
            Serial.println(min_0_ts);
            convertTimestampToTime(min_0_ts, start_time_str);
            convertTimestampToTime(min_0_ts_today, start_time_str_today);
        } else {
            display.drawString(0, 0, "JSON Error");
            display.display();
            Serial.println("JSON Error: " + String(error.c_str()));
        }
    }
    else {
        display.drawString(0, 0, "HTTP Fehler: " + String(httpCode));
        display.display();
        Serial.println("HTTP Fehler: " + String(httpCode));
    }
    http.end();

    // EEPROM/NVS Bereich komplett löschen und neue Startwerte schreiben
    prefs.begin("shelly", false);
    prefs.clear();
    update_start_energy_today(energy_0_today, min_0_ts_today);
    update_start_energy(energy_0, min_0_ts);
    
    Serial.println("EEPROM gelöscht und Startwert ins NVS geschrieben: " + String(energy_0, 1) + " Wh");
    Serial.println("Start-Minute-Timestamp ins NVS geschrieben: " + String(min_0_ts));
    Serial.println("Startzeit ins NVS geschrieben: " + String(start_time_str));
    prefs.end();
    #else
    // Alle relevanten Werte aus NVS lesen
    prefs.begin("shelly", false);
    // Initialisiere alle Felder, falls sie fehlen
    if (!prefs.isKey("energy_0")) {
        prefs.putFloat("energy_0", -1);
    }
    if (!prefs.isKey("energy_0_today")) {
        prefs.putFloat("energy_0_today", -1);
    }
    if (!prefs.isKey("min_0_ts")) {
        prefs.putULong("min_0_ts", 0);
    }
    if (!prefs.isKey("min_0_ts_today")) {
        prefs.putULong("min_0_ts_today", 0);
    }
    energy_0 = prefs.getFloat("energy_0", -1);
    energy_0_today = prefs.getFloat("energy_0_today", -1);
    min_0_ts_today = prefs.getULong("min_0_ts_today", 0);
    min_0_ts = prefs.getULong("min_0_ts", 0);
    prefs.end();
    Serial.println("Startwert total NVS: " + String(energy_0, 1) + " Wh");
    Serial.println("Startwert heute NVS: " + String(energy_0_today, 1) + " Wh");
    Serial.println("Start-Minute-Timestamp total NVS: " + String(min_0_ts));
    Serial.println("EEPROM Start-Minute-Timestamp heute NVS: " + String(min_0_ts_today));
    // Prüfe, ob gespeicherter Tag heute ist
    time_t now;
    time(&now);
    struct tm *tm_now = localtime(&now);
    time_t ts_today = min_0_ts_today + 120 * 60;
    struct tm *tm_eeprom = localtime(&ts_today);
    bool same_day = false;
    if (tm_now && tm_eeprom) {
        same_day = (tm_now->tm_year == tm_eeprom->tm_year) && (tm_now->tm_yday == tm_eeprom->tm_yday);
    }
    if (same_day && min_0_ts_today >= 0) {
        energy_0_today = energy_0_today;
        min_0_ts_today = min_0_ts_today;
        Serial.println("NVS Tagesstartwert ist aktuell und wird übernommen.");
    } else {
        // Falls nicht, setze auf aktuellen Wert (wird im ersten Shelly-Request gesetzt)
        energy_0_today = -1;
        min_0_ts_today = min_0_ts_today;
        Serial.println("NVS Tagesstartwert ist veraltet oder fehlt, wird neu gesetzt.");
    }
    // Zeitstrings berechnen
    convertTimestampToTime(min_0_ts, start_time_str);
    convertTimestampToTime(min_0_ts_today, start_time_str_today);
    Serial.println("Startzeit aus NVS: " + String(start_time_str));
    Serial.println("Startzeit heute aus NVS: " + String(start_time_str_today));
    #endif
}

void loop() {
    static unsigned long lastUpdate = 0;
    if (millis() - lastUpdate > 5000) { // alle 5 Sekunden
        lastUpdate = millis();
        display.clear();
        display.setFont(ArialMT_Plain_10);

        WiFiClient client;
        HTTPClient http;
        http.begin(client, result);
        int httpCode = http.GET();
        if (httpCode == 200) {
            String payload = http.getString();
            StaticJsonDocument<512> doc;
            DeserializationError error = deserializeJson(doc, payload);
            if (!error) {
                float power = doc["apower"];
                float total_energy = doc["aenergy"]["total"];

                // Minuten-Timestamp holen
                unsigned long minute_ts = doc["aenergy"]["minute_ts"] | 0;
                
                // Um Mitternacht (bzw. bei neuem Tag) Startwert speichern
                if (minute_ts / 1440 != min_0_ts_today / 1440) { // 1440 Minuten pro Tag
                    
                    update_start_energy_today(total_energy, minute_ts);

                    energy_0_today = total_energy;
                    min_0_ts_today = minute_ts;
                   
                    Serial.println("Neuer Startwert für heute: " + String(energy_0_today, 1) + " Wh");
                    Serial.println("Neuer Start-Minuten-Timestamp für heute: " + String(min_0_ts_today));
                }
                // Energie seit Startwert berechnen
                float energy_today = 0;
                calculate_energy(energy_today, total_energy, energy_0_today);
                
                // Energie total berechnen
                float energy_total = 0;
                calculate_energy(energy_total, total_energy, energy_0);

                // Minuten-Timestamp in Zeit umwandeln
                convertTimestampToTime(min_0_ts, start_time_str);
                convertTimestampToTime(min_0_ts_today, start_time_str_today);

                drawOnDisplay(power, energy_today, start_time_str_today, energy_total, start_time_str);
               
                Serial.println("Leistung: " + String(power, 1) + " W");
                Serial.println("Energie heute: " + String(energy_today, 1) + " Wh");
                Serial.println("Seit: " + String(start_time_str_today));
                Serial.println("Energie total: " + String(energy_total, 1) + " Wh");
                Serial.println("Seit: " + String(start_time_str));
            } else {
                display.drawString(0, 0, "JSON Error");
                display.display();
            }
        } else {
            display.drawString(0, 0, "HTTP Fehler: " + String(httpCode));
            display.display();
        }
        http.end();
    }
}


void update_start_energy_today(float energy, unsigned long minute_ts)
{
    prefs.begin("shelly", false);
    prefs.putFloat("energy_0_today", energy);
    prefs.putULong("min_0_ts_today", minute_ts);
    prefs.end();
}

void update_start_energy(float energy, unsigned long minute_ts)
{
    prefs.begin("shelly", false);
    prefs.putFloat("energy_0", energy);
    prefs.putULong("min_0_ts", minute_ts);
    prefs.end();
}

void calculate_energy(float &energy, float total_energy, float energy_0)
{
    if (energy_0 >= 0) {
        energy = total_energy - energy_0_today;
    } else {
        energy = 0; // Falls kein Startwert gesetzt, Energie auf 0 setzen
    }
}

void convertTimestampToTime(unsigned long timestamp, char *time_str)
{
    time_t ts = timestamp + 120 * 60;
    struct tm *tm_info = localtime(&ts);
    if (tm_info) {
        strftime(time_str, 20, "%Y-%m-%d %H:%M", tm_info); // 20 ist die Größe des Buffers
    } else {
        strcpy(time_str, "unbekannt");
    }
    Serial.print("Timestamp: ");
    Serial.println(timestamp);
    Serial.print("Zeit: ");
    Serial.println(time_str);
}

void drawOnDisplay(float power, float energy_today, const char *start_time_str_today, float energy_total, const char *start_time_str)
{
    display.clear();
    display.setFont(ArialMT_Plain_10);
    display.drawString(40, 0, "PV Kandel");
    display.drawString(45, 10, String(power, 1) + " W");
    display.drawString(0, 20, "Heute:");
    display.drawString(45, 20, String(energy_today, 1) + " Wh");
    display.drawString(0, 30, "Seit:");
    display.drawString(30, 30, String(start_time_str_today));
    display.drawString(0, 40, "Total:");
    display.drawString(45, 40, String(energy_total, 1) + " Wh");
    display.drawString(0, 50, "Seit:");
    display.drawString(30, 50, String(start_time_str));
    display.display();
}