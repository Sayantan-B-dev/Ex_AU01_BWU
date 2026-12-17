const byte SOIL_PIN = A0, TANK_PIN = A1, RELAY_PIN = 8, BUZZER_PIN = 9, GREEN_PIN = 10, RED_PIN = 11;
const int DRY_LEVEL = 300;   // above this = dry
const int HYST = 20;         // pump stops below 280, starts above 300

bool dry = false;
unsigned long lastRead = 0;
int soil = 0;

void setup() {
  digitalWrite(RELAY_PIN, HIGH);          // relay off (active LOW) before pin becomes output
  pinMode(RELAY_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(GREEN_PIN, OUTPUT);
  pinMode(RED_PIN, OUTPUT);
  pinMode(TANK_PIN, INPUT_PULLUP);        // switch to GND = tank has water
  Serial.begin(9600);
  Serial.println("BOOT");
}

void loop() {
  unsigned long now = millis();
  bool tank = (digitalRead(TANK_PIN) == LOW);
  bool tick = false;

  if (now - lastRead >= 1000) {           // read soil once a second
    lastRead = now;
    tick = true;
    long sum = 0;
    for (byte i = 0; i < 5; i++) { sum += analogRead(SOIL_PIN); delay(4); }
    soil = sum / 5;
    if (soil > DRY_LEVEL) dry = true;
    else if (soil < DRY_LEVEL - HYST) dry = false;
  }

  bool pump = dry && tank;
  digitalWrite(RELAY_PIN, pump ? LOW : HIGH);
  digitalWrite(RED_PIN, dry);
  digitalWrite(GREEN_PIN, !dry);

  if (!tank && (now / 300) % 2 == 0) tone(BUZZER_PIN, 1000);   // beep while tank is empty
  else noTone(BUZZER_PIN);

  if (tick) {
    Serial.print("Soil: "); Serial.print(soil);
    Serial.print(dry ? " | DRY" : " | WET");
    Serial.print(tank ? " | Tank: OK" : " | Tank: EMPTY");
    Serial.print(" | RED: "); Serial.print(dry ? "ON" : "OFF");
    Serial.print(" | GREEN: "); Serial.print(dry ? "OFF" : "ON");
    Serial.print(" | MOTOR: "); Serial.println(pump ? "ON" : "OFF");
  }
}
