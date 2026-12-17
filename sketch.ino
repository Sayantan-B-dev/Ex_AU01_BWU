const uint8_t SOIL_PIN = A0;
const uint8_t TANK_SWITCH_PIN = A1;
const uint8_t TANK_LEVEL_PIN = A2;
const uint8_t RELAY_PIN = 8;
const uint8_t BUZZER_PIN = 9;
const uint8_t GREEN_LED_PIN = 10;
const uint8_t RED_LED_PIN = 11;

const int SOIL_DRY_THRESHOLD = 350;

const bool RELAY_ACTIVE_LOW = true;
const bool RUN_SELF_TEST = true;

const unsigned long SWITCH_DEBOUNCE_MS = 30;
const unsigned long STATUS_PRINT_MS = 1000;
const unsigned long MAX_WATER_MS = 5000;
const unsigned long REWATER_DELAY_MS = 10000;

const uint8_t RELAY_ON_LEVEL = RELAY_ACTIVE_LOW ? LOW : HIGH;
const uint8_t RELAY_OFF_LEVEL = RELAY_ACTIVE_LOW ? HIGH : LOW;

const int MELODY_NOTES[] = {
  659, 622, 659, 622, 659, 494, 587, 523, 440, 0,
  262, 330, 440, 494, 0,
  330, 415, 494, 523, 0
};

const unsigned int MELODY_MS[] = {
  200, 200, 200, 200, 200, 200, 200, 200, 600, 300,
  200, 200, 200, 600, 300,
  200, 200, 200, 600, 300
};

const uint8_t MELODY_LEN = sizeof(MELODY_NOTES) / sizeof(MELODY_NOTES[0]);

enum Phase : uint8_t {
  PHASE_TANK_EMPTY,
  PHASE_SOIL_WET,
  PHASE_WATERING,
  PHASE_COOLDOWN
};

Phase phase = PHASE_SOIL_WET;

uint8_t melodyIndex = 0;
unsigned long melodyNoteStart = 0;

bool switchCandidate = false;
bool switchHasWater = false;
bool soilIsDry = false;
bool pumpRunning = false;
bool hasWatered = false;
bool alarmActive = false;

int soilRaw = 0;
int levelRaw = 0;
unsigned int waterCycles = 0;

unsigned long switchCandidateSince = 0;
unsigned long lastTick = 0;
unsigned long pumpStartedAt = 0;
unsigned long lastWateredAt = 0;

void printStamp() {
  Serial.print('[');
  Serial.print(millis() / 1000.0, 1);
  Serial.print(F("s] "));
}

void printSeconds(unsigned long ms) {
  Serial.print(ms / 1000.0, 1);
  Serial.print('s');
}

int readAnalogStable(uint8_t pin) {
  analogRead(pin);
  long total = 0;
  for (uint8_t i = 0; i < 4; i++) {
    total += analogRead(pin);
  }
  return (int)(total / 4);
}

void playCurrentNote() {
  if (MELODY_NOTES[melodyIndex] == 0) {
    noTone(BUZZER_PIN);
  } else {
    tone(BUZZER_PIN, MELODY_NOTES[melodyIndex]);
  }
}

void startMelody(unsigned long now) {
  melodyIndex = 0;
  melodyNoteStart = now;
  playCurrentNote();
}

void updateMelody(unsigned long now) {
  if (now - melodyNoteStart >= MELODY_MS[melodyIndex]) {
    melodyIndex = (melodyIndex + 1) % MELODY_LEN;
    melodyNoteStart = now;
    playCurrentNote();
  }
}

void relayWrite(bool on) {
  if (on == pumpRunning) {
    return;
  }
  const uint8_t level = on ? RELAY_ON_LEVEL : RELAY_OFF_LEVEL;
  digitalWrite(RELAY_PIN, level);
  pumpRunning = on;
  printStamp();
  Serial.print(F("RELAY: D8 set to "));
  Serial.print(level == HIGH ? F("HIGH") : F("LOW"));
  if (on) {
    Serial.println(F(" -> coil ON, you should hear a click and the pump should RUN"));
  } else {
    Serial.println(F(" -> coil OFF, you should hear a click and the pump should STOP"));
  }
}

void selfTest() {
  Serial.println(F("SELF-TEST: checking every output one by one"));

  Serial.println(F("  1/4 Green LED on D10 should light for 0.6s"));
  digitalWrite(GREEN_LED_PIN, HIGH);
  delay(600);
  digitalWrite(GREEN_LED_PIN, LOW);

  Serial.println(F("  2/4 Red LED on D11 should light for 0.6s"));
  digitalWrite(RED_LED_PIN, HIGH);
  delay(600);
  digitalWrite(RED_LED_PIN, LOW);

  Serial.println(F("  3/4 Buzzer on D9 should beep at 1000 Hz for 0.5s"));
  tone(BUZZER_PIN, 1000);
  delay(500);
  noTone(BUZZER_PIN);
  delay(200);

  Serial.println(F("  4/4 Relay on D8 should click ON for 0.6s then click OFF"));
  relayWrite(true);
  delay(600);
  relayWrite(false);

  Serial.println(F("SELF-TEST: finished"));
  Serial.println(F("  Missing LED / beep / click = that output's wiring or power is the problem"));
}

void printStatus(unsigned long now) {
  const bool liveSwitchClosed = (digitalRead(TANK_SWITCH_PIN) == LOW);

  Serial.println();
  Serial.print(F("=============== STATUS at "));
  printSeconds(now);
  Serial.println(F(" ==============="));

  Serial.print(F("A0 soil sensor   : raw="));
  Serial.print(soilRaw);
  Serial.print(F("  dry-threshold="));
  Serial.print(SOIL_DRY_THRESHOLD);
  Serial.print(F("  -> soil is "));
  Serial.println(soilIsDry ? F("DRY") : F("WET"));
  if (soilRaw >= 1020) {
    Serial.println(F("                   (raw near 1023: sensor in air, disconnected, or signal wire loose)"));
  } else if (soilRaw <= 3) {
    Serial.println(F("                   (raw near 0: signal shorted to GND or sensor not powered)"));
  }

  Serial.print(F("A1 tank switch   : live pin="));
  Serial.print(liveSwitchClosed ? F("LOW (closed)") : F("HIGH (open)"));
  Serial.print(F("  debounced -> tank "));
  Serial.println(switchHasWater ? F("HAS WATER") : F("EMPTY"));

  Serial.print(F("A2 level sensor  : raw="));
  Serial.println(levelRaw);
  Serial.println(F("                   (shown for information only, not used for decisions)"));

  Serial.print(F("D8 relay         : pin="));
  Serial.print(digitalRead(RELAY_PIN) == HIGH ? F("HIGH") : F("LOW"));
  Serial.print(F("  -> pump "));
  Serial.println(pumpRunning ? F("RUNNING") : F("OFF"));

  Serial.print(F("D9 buzzer        : "));
  Serial.println(alarmActive ? F("alarm melody playing") : F("silent"));

  Serial.print(F("D10 green LED    : "));
  Serial.println(digitalRead(GREEN_LED_PIN) == HIGH ? F("ON") : F("OFF"));
  Serial.print(F("D11 red LED      : "));
  Serial.println(digitalRead(RED_LED_PIN) == HIGH ? F("ON") : F("OFF"));

  Serial.print(F("Watering cycles  : "));
  Serial.println(waterCycles);

  Serial.print(F("WHAT IS HAPPENING: "));
  switch (phase) {
    case PHASE_TANK_EMPTY:
      Serial.println(F("Tank is empty. Pump is locked out, red LED on, alarm playing."));
      Serial.println(F("                   Close the A1 switch (connect A1 to GND) to simulate water."));
      break;
    case PHASE_SOIL_WET:
      Serial.println(F("Tank has water and soil is wet. Nothing to do, pump stays off."));
      break;
    case PHASE_WATERING:
      Serial.print(F("Watering now. Pump has run "));
      printSeconds(now - pumpStartedAt);
      Serial.print(F(" of "));
      printSeconds(MAX_WATER_MS);
      Serial.println(F("."));
      break;
    case PHASE_COOLDOWN:
      Serial.print(F("Soil is still dry but pump is resting. Next watering in "));
      if (now - lastWateredAt < REWATER_DELAY_MS) {
        printSeconds(REWATER_DELAY_MS - (now - lastWateredAt));
      } else {
        Serial.print(F("0.0s"));
      }
      Serial.println(F("."));
      break;
  }
  Serial.println(F("======================================================"));
}

void setup() {
  digitalWrite(RELAY_PIN, RELAY_OFF_LEVEL);
  pinMode(RELAY_PIN, OUTPUT);

  pinMode(BUZZER_PIN, OUTPUT);
  noTone(BUZZER_PIN);

  pinMode(GREEN_LED_PIN, OUTPUT);
  pinMode(RED_LED_PIN, OUTPUT);
  digitalWrite(GREEN_LED_PIN, LOW);
  digitalWrite(RED_LED_PIN, LOW);

  pinMode(TANK_SWITCH_PIN, INPUT_PULLUP);

  Serial.begin(9600);
  delay(500);

  Serial.println();
  Serial.println(F("######################################################"));
  Serial.println(F("#       AUTOMATIC WATERING CONTROLLER - BOOTING      #"));
  Serial.println(F("######################################################"));
  Serial.println(F("If you can read this, the upload and serial link work."));
  Serial.println();
  Serial.println(F("PIN MAP"));
  Serial.println(F("  A0  soil sensor signal"));
  Serial.println(F("  A1  tank switch (closed to GND = water available)"));
  Serial.println(F("  A2  level sensor signal (info only)"));
  Serial.println(F("  D8  relay IN"));
  Serial.println(F("  D9  buzzer"));
  Serial.println(F("  D10 green LED   D11 red LED"));
  Serial.println();
  Serial.println(F("SETTINGS"));
  Serial.print(F("  Soil is DRY when raw >= "));
  Serial.println(SOIL_DRY_THRESHOLD);
  Serial.print(F("  Relay type: "));
  Serial.println(RELAY_ACTIVE_LOW ? F("active-low (LOW = pump on)") : F("active-high (HIGH = pump on)"));
  Serial.print(F("  Max pump run per cycle: "));
  printSeconds(MAX_WATER_MS);
  Serial.println();
  Serial.print(F("  Wait before re-watering: "));
  printSeconds(REWATER_DELAY_MS);
  Serial.println();
  Serial.println();

  if (RUN_SELF_TEST) {
    selfTest();
    Serial.println();
  }

  switchCandidate = (digitalRead(TANK_SWITCH_PIN) == LOW);
  switchHasWater = switchCandidate;
  switchCandidateSince = millis();

  soilRaw = readAnalogStable(SOIL_PIN);
  soilIsDry = (soilRaw >= SOIL_DRY_THRESHOLD);
  levelRaw = readAnalogStable(TANK_LEVEL_PIN);

  Serial.println(F("INITIAL READINGS"));
  Serial.print(F("  Tank switch: "));
  Serial.println(switchHasWater ? F("closed -> tank HAS WATER") : F("open -> tank EMPTY (pump locked out, alarm will sound)"));
  Serial.print(F("  Soil raw: "));
  Serial.print(soilRaw);
  Serial.println(soilIsDry ? F(" -> DRY") : F(" -> WET"));
  Serial.println();
  Serial.println(F("SETUP COMPLETE - entering main loop"));

  lastTick = millis() - STATUS_PRINT_MS;
}

void loop() {
  const unsigned long now = millis();

  const bool rawSwitchHasWater = (digitalRead(TANK_SWITCH_PIN) == LOW);

  if (rawSwitchHasWater != switchCandidate) {
    switchCandidate = rawSwitchHasWater;
    switchCandidateSince = now;
    printStamp();
    Serial.print(F("SWITCH: A1 pin changed to "));
    Serial.print(rawSwitchHasWater ? F("LOW") : F("HIGH"));
    Serial.println(F(", waiting for it to settle"));
  }

  if (now - switchCandidateSince >= SWITCH_DEBOUNCE_MS && switchHasWater != switchCandidate) {
    switchHasWater = switchCandidate;
    printStamp();
    Serial.print(F("SWITCH: change confirmed -> tank now "));
    Serial.println(switchHasWater ? F("HAS WATER") : F("EMPTY"));
  }

  bool printNow = false;

  if (now - lastTick >= STATUS_PRINT_MS) {
    lastTick = now;
    printNow = true;

    const bool wasDry = soilIsDry;
    soilRaw = readAnalogStable(SOIL_PIN);
    levelRaw = readAnalogStable(TANK_LEVEL_PIN);
    soilIsDry = (soilRaw >= SOIL_DRY_THRESHOLD);

    if (soilIsDry != wasDry) {
      printStamp();
      Serial.print(F("SOIL: reading "));
      Serial.print(soilRaw);
      Serial.println(soilIsDry ? F(" -> soil turned DRY") : F(" -> soil turned WET"));
    }
  }

  if (!switchHasWater) {
    if (pumpRunning) {
      printStamp();
      Serial.print(F("SAFETY: tank empty while pumping, stopping pump after "));
      printSeconds(now - pumpStartedAt);
      Serial.println();
    }
    relayWrite(false);
    hasWatered = false;

    digitalWrite(GREEN_LED_PIN, LOW);
    digitalWrite(RED_LED_PIN, HIGH);

    if (!alarmActive) {
      alarmActive = true;
      startMelody(now);
      printStamp();
      Serial.println(F("ALARM: tank empty, red LED on, melody started, pump locked out"));
    }

    updateMelody(now);
    phase = PHASE_TANK_EMPTY;
  } else {
    if (alarmActive) {
      noTone(BUZZER_PIN);
      alarmActive = false;
      printStamp();
      Serial.println(F("ALARM: tank has water again, melody stopped"));
    }

    digitalWrite(RED_LED_PIN, LOW);
    digitalWrite(GREEN_LED_PIN, HIGH);

    if (!soilIsDry) {
      if (pumpRunning) {
        printStamp();
        Serial.println(F("WATERING: soil is wet now, stopping pump early"));
      }
      relayWrite(false);
      hasWatered = false;
      phase = PHASE_SOIL_WET;
    } else if (pumpRunning) {
      phase = PHASE_WATERING;
      if (now - pumpStartedAt >= MAX_WATER_MS) {
        printStamp();
        Serial.print(F("WATERING: reached max run time of "));
        printSeconds(MAX_WATER_MS);
        Serial.println(F(", stopping pump"));
        relayWrite(false);
        lastWateredAt = now;
        hasWatered = true;
        phase = PHASE_COOLDOWN;
      }
    } else if (!hasWatered || now - lastWateredAt >= REWATER_DELAY_MS) {
      waterCycles++;
      printStamp();
      Serial.print(F("WATERING: soil dry and tank has water, starting cycle #"));
      Serial.println(waterCycles);
      relayWrite(true);
      pumpStartedAt = now;
      phase = PHASE_WATERING;
    } else {
      phase = PHASE_COOLDOWN;
    }
  }

  if (printNow) {
    printStatus(now);
  }
}
