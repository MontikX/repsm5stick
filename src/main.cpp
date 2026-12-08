#include <M5StickCPlus2.h>
#include <Preferences.h>

// ---------- Управление ----------
// ГЛАВНЫЙ ЭКРАН:  A = старт (отсчёт 3 сек) | B = чувствительность LOW/MID/HIGH | удержать A = настройки
// НАСТРОЙКИ:      A = следующая ячейка | B = значение + | удержать B = значение - | удержать A = сохранить и выйти
// СЧЁТ:           A = стоп | B = сбросить счёт

constexpr uint16_t C(uint8_t r, uint8_t g, uint8_t b) { return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }
const uint16_t BG = C(12, 14, 26), PANEL = C(32, 36, 60), GRAYC = C(120, 125, 150), WHITEC = C(255, 255, 255);
const uint16_t GREENC = C(40, 220, 110), YELC = C(250, 210, 40), ORANGEC = C(255, 140, 40);
const uint16_t REDC = C(250, 60, 60), CYANC = C(60, 200, 255);

enum Screen { SCR_IDLE, SCR_MENU, SCR_COUNTDOWN, SCR_COUNTING };
Screen screen = SCR_IDLE;
M5Canvas cv;   // родитель не задаём здесь: StickCP2 ещё не создан при старте

// План подходов: цель повторов для каждого подхода. 0 = конец плана. Если первая ячейка 0, то свободный режим.
const int NSLOTS = 10;
const uint8_t VALUES[] = {0, 5, 6, 8, 10, 12, 15, 16, 20, 25, 30};
const int NVALUES = sizeof(VALUES);
uint8_t plan[NSLOTS] = {8, 8, 8, 0, 0, 0, 0, 0, 0, 0};
int setIdx = 0, cursor = 0;

int sens = 1;                                   // 0 = LOW, 1 = MID, 2 = HIGH
const float THR[3] = {0.35f, 0.20f, 0.12f};
const char* NAMES[3] = {"LOW", "MID", "HIGH"};
const uint16_t SENSCOL[3] = {C(90, 160, 255), C(60, 220, 120), C(255, 120, 60)};

int reps = 0, lastShown = -999;
bool dirty = true;
uint32_t countdownStart = 0, lastRepMs = 0, lastMicros = 0;
float gx = 0, gy = 0, gz = 1, vel = 0;
int firstDir = 0, phase = 0;

int beepsLeft = 0;
uint32_t nextBeep = 0;

Preferences prefs;

int planLen() { int n = 0; while (n < NSLOTS && plan[n] > 0) n++; return n; }
int curTarget() { int n = planLen(); return n == 0 ? 0 : plan[setIdx % n]; }

void loadSettings() {
  prefs.begin("reps", true);
  uint8_t tmp[NSLOTS];
  if (prefs.getBytes("plan", tmp, NSLOTS) == NSLOTS) {
    bool ok = true;
    for (int i = 0; i < NSLOTS; i++) if (tmp[i] > 30) ok = false;
    if (ok) memcpy(plan, tmp, NSLOTS);
  }
  sens = prefs.getUChar("sens", 1) % 3;
  prefs.end();
}
void saveSettings() {
  prefs.begin("reps", false);
  prefs.putBytes("plan", plan, NSLOTS);
  prefs.putUChar("sens", sens);
  prefs.end();
}

uint16_t valColor(int v) { return v <= 8 ? GREENC : v <= 12 ? YELC : v <= 16 ? ORANGEC : REDC; }

void centerText(const char* s, int x, int y, int size, uint16_t col) {
  cv.setTextSize(size); cv.setTextColor(col);
  cv.setTextDatum(middle_center); cv.drawString(s, x, y);
  cv.setTextDatum(top_left);
}

void drawIdle() {
  cv.fillScreen(BG);
  cv.fillRect(0, 0, 240, 26, PANEL);
  cv.setTextSize(2); cv.setTextColor(CYANC); cv.setCursor(8, 5); cv.print("REP COUNTER");
  cv.fillRoundRect(168, 3, 68, 20, 6, SENSCOL[sens]);
  centerText(NAMES[sens], 202, 13, 2, BG);

  int n = planLen();
  char b[16];
  if (n == 0) {
    centerText("FREE", 120, 62, 6, GREENC);
  } else {
    snprintf(b, sizeof(b), "SET %d / %d", (setIdx % n) + 1, n);
    cv.setTextSize(2); cv.setTextColor(GRAYC); cv.setCursor(8, 36); cv.print(b);
    snprintf(b, sizeof(b), "%d", curTarget());
    cv.setTextSize(6); cv.setTextColor(valColor(curTarget())); cv.setCursor(8, 58); cv.print(b);
    cv.setTextSize(2); cv.setTextColor(GRAYC); cv.setCursor(8 + cv.textWidth(b) * 1 + 10, 86); cv.print("reps");
  }
  cv.setTextSize(2); cv.setTextColor(WHITEC); cv.setCursor(8, 108); cv.print("A:start  B:sens");
  cv.setTextSize(1); cv.setTextColor(GRAYC); cv.setCursor(8, 126); cv.print("hold A = settings");
  cv.pushSprite(&M5.Display, 0, 0);
}

void drawMenu() {
  cv.fillScreen(BG);
  cv.fillRect(0, 0, 240, 26, PANEL);
  cv.setTextSize(2); cv.setTextColor(YELC); cv.setCursor(8, 5); cv.print("SETS PLAN");
  cv.setTextSize(1); cv.setTextColor(GRAYC); cv.setCursor(150, 10); cv.print("-- = end / free");
  int n = planLen();
  for (int i = 0; i < NSLOTS; i++) {
    int x = 9 + (i % 5) * 46, y = 32 + (i / 5) * 40, w = 40, h = 34;
    bool active = i < n;
    cv.fillRoundRect(x, y, w, h, 6, active ? valColor(plan[i]) : PANEL);
    char b[4];
    if (plan[i] == 0) snprintf(b, sizeof(b), "--"); else snprintf(b, sizeof(b), "%d", plan[i]);
    centerText(b, x + w / 2, y + h / 2 + 1, plan[i] >= 10 ? 2 : 3, active ? BG : GRAYC);
    if (i == cursor) {
      cv.drawRoundRect(x - 2, y - 2, w + 4, h + 4, 7, WHITEC);
      cv.drawRoundRect(x - 3, y - 3, w + 6, h + 6, 8, WHITEC);
    }
  }
  cv.setTextSize(2); cv.setTextColor(WHITEC); cv.setCursor(8, 111); cv.print("A:next  B:value");
  cv.setTextSize(1); cv.setTextColor(GRAYC); cv.setCursor(8, 127); cv.print("hold B: value-   hold A: save");
  cv.pushSprite(&M5.Display, 0, 0);
}

void drawCountdown(int left) {
  cv.fillScreen(BG);
  centerText("GET READY", 120, 14, 2, GRAYC);
  char b[4]; snprintf(b, sizeof(b), "%d", left);
  centerText(b, 120, 74, 10, YELC);
  cv.pushSprite(&M5.Display, 0, 0);
}

void drawCounting() {
  int t = curTarget(), n = planLen();
  uint16_t col = GREENC;
  if (t > 0) {
    if (reps >= t) col = CYANC;
    else { float p = (float)reps / t; col = p < 0.5f ? GREENC : p < 0.8f ? YELC : REDC; }
  }
  cv.fillScreen(BG);
  char b[24];
  cv.setTextSize(2); cv.setTextColor(GRAYC);
  if (t > 0) { snprintf(b, sizeof(b), "SET %d/%d", (setIdx % n) + 1, n); cv.setCursor(8, 4); cv.print(b);
               snprintf(b, sizeof(b), "GOAL %d", t); cv.setCursor(240 - 8 - cv.textWidth(b), 4); cv.print(b); }
  else { cv.setCursor(8, 4); cv.print("FREE"); }
  snprintf(b, sizeof(b), "%d", reps);
  centerText(b, 120, 66, 9, col);
  if (t > 0) {
    cv.drawRoundRect(8, 112, 224, 16, 5, GRAYC);
    int wFill = (int)(220.0f * min(reps, t) / t);
    if (wFill > 0) cv.fillRoundRect(10, 114, wFill, 12, 4, col);
  }
  cv.pushSprite(&M5.Display, 0, 0);
}

void queueBeeps(int n) { beepsLeft = n; nextBeep = 0; }

void startCounting() {
  reps = 0; vel = 0; phase = 0; firstDir = 0;
  StickCP2.Imu.update();
  StickCP2.Imu.getAccel(&gx, &gy, &gz);
  lastMicros = micros();
  screen = SCR_COUNTING;
  lastShown = -999;
}

void processImu() {
  float ax, ay, az;
  if (!StickCP2.Imu.update()) return;
  StickCP2.Imu.getAccel(&ax, &ay, &az);

  uint32_t now = micros();
  float dt = (now - lastMicros) / 1e6f;
  lastMicros = now;
  if (dt <= 0 || dt > 0.2f) return;

  gx += 0.01f * (ax - gx); gy += 0.01f * (ay - gy); gz += 0.01f * (az - gz);
  float gl = sqrtf(gx * gx + gy * gy + gz * gz);
  if (gl < 0.1f) return;
  float av = ((ax - gx) * gx + (ay - gy) * gy + (az - gz) * gz) / gl * 9.81f;

  vel = vel * (1.0f - dt) + av * dt;

  float T = THR[sens];
  int dir = (vel > T) ? 1 : (vel < -T) ? -1 : 0;

  if (phase == 0 && dir != 0) { firstDir = dir; phase = 1; }
  else if (phase == 1 && dir == -firstDir) { phase = 2; }
  else if (phase == 2 && fabsf(vel) < T * 0.3f) {
    if (millis() - lastRepMs > 400) {
      reps++;
      lastRepMs = millis();
      int t = curTarget();
      if (t > 0 && reps == t) queueBeeps(4);
      else StickCP2.Speaker.tone(2000, 60);
    }
    phase = 0;
  }
}

void setup() {
  auto cfg = M5.config();
  StickCP2.begin(cfg);
  StickCP2.Display.setRotation(1);
  StickCP2.Speaker.setVolume(120);
  StickCP2.BtnA.setHoldThresh(700);
  StickCP2.BtnB.setHoldThresh(700);
  cv.setColorDepth(16);
  if (!cv.createSprite(240, 135)) {   // не хватило памяти: пробуем 8 бит
    cv.setColorDepth(8);
    cv.createSprite(240, 135);
  }
  loadSettings();
}

void loop() {
  StickCP2.update();
  auto &A = StickCP2.BtnA;
  auto &B = StickCP2.BtnB;

  if (beepsLeft > 0 && millis() >= nextBeep) {
    StickCP2.Speaker.tone(2800, 140);
    beepsLeft--; nextBeep = millis() + 260;
  }

  switch (screen) {
    case SCR_IDLE:
      if (A.wasClicked()) { countdownStart = millis(); lastShown = -999; screen = SCR_COUNTDOWN; }
      else if (A.wasHold()) { cursor = 0; screen = SCR_MENU; dirty = true; }
      if (B.wasClicked()) { sens = (sens + 1) % 3; saveSettings(); dirty = true; }
      if (dirty) { drawIdle(); dirty = false; }
      break;

    case SCR_MENU: {
      if (A.wasClicked()) { cursor = (cursor + 1) % NSLOTS; dirty = true; }
      if (A.wasHold()) { saveSettings(); setIdx = 0; screen = SCR_IDLE; dirty = true; break; }
      int vi = 0;
      for (int i = 0; i < NVALUES; i++) if (VALUES[i] == plan[cursor]) vi = i;
      if (B.wasClicked()) { plan[cursor] = VALUES[(vi + 1) % NVALUES]; dirty = true; }
      if (B.wasHold())    { plan[cursor] = VALUES[(vi + NVALUES - 1) % NVALUES]; dirty = true; }
      if (dirty) { drawMenu(); dirty = false; }
      break;
    }

    case SCR_COUNTDOWN: {
      int left = 3 - (int)((millis() - countdownStart) / 1000);
      if (left != lastShown) {
        lastShown = left;
        if (left > 0) { drawCountdown(left); StickCP2.Speaker.tone(1000, 80); }
      }
      if (left <= 0) { StickCP2.Speaker.tone(2500, 300); startCounting(); }
      break;
    }

    case SCR_COUNTING:
      processImu();
      if (reps != lastShown) { lastShown = reps; drawCounting(); }
      if (A.wasClicked()) {
        int t = curTarget(), n = planLen();
        if (t > 0 && reps >= t) setIdx = (setIdx + 1) % n;   // подход выполнен, следующий
        screen = SCR_IDLE; dirty = true;
      }
      if (B.wasClicked()) { reps = 0; phase = 0; vel = 0; lastShown = -999; }
      break;
  }
  delay(8);
}
