#include <M5StickCPlus2.h>

// Кнопка A (большая): старт (отсчёт 3 сек) / стоп
// Кнопка B (сбоку): в режиме ожидания меняет чувствительность, во время счёта сбрасывает

enum State { IDLE, COUNTDOWN, COUNTING };
State state = IDLE;

int reps = 0;
int sens = 1;                                   // 0 = LOW, 1 = MID, 2 = HIGH
const float THR[3] = {0.35f, 0.20f, 0.12f};    // порог скорости, м/с
const char* NAMES[3] = {"LOW", "MID", "HIGH"};

uint32_t countdownStart = 0, lastRepMs = 0, lastMicros = 0;
float gx = 0, gy = 0, gz = 1;                   // оценка гравитации
float vel = 0;                                  // вертикальная скорость (с утечкой)
int firstDir = 0;                               // +1 вверх, -1 вниз
int phase = 0;                                  // 0 ждём, 1 первое движение, 2 обратное

int lastShown = -1;
State lastState = (State)-1;

void drawIdle() {
  auto &d = StickCP2.Display;
  d.fillScreen(BLACK);
  d.setTextColor(WHITE);
  d.setTextSize(2);
  d.setCursor(8, 10);
  d.print("Rep counter");
  d.setTextSize(3);
  d.setCursor(8, 50);
  d.printf("Reps: %d", reps);
  d.setTextSize(2);
  d.setCursor(8, 100);
  d.printf("A:start B:%s", NAMES[sens]);
}

void drawBig(const char* txt, uint16_t color) {
  auto &d = StickCP2.Display;
  d.fillScreen(BLACK);
  d.setTextColor(color);
  d.setTextSize(9);
  int w = d.textWidth(txt);
  d.setCursor((d.width() - w) / 2, 35);
  d.print(txt);
}

void startCounting() {
  reps = 0; vel = 0; phase = 0; firstDir = 0;
  StickCP2.Imu.update();
  StickCP2.Imu.getAccel(&gx, &gy, &gz);
  lastMicros = micros();
  state = COUNTING;
  lastShown = -1;
}

void setup() {
  auto cfg = M5.config();
  StickCP2.begin(cfg);
  StickCP2.Display.setRotation(1);
  StickCP2.Speaker.setVolume(120);
  drawIdle();
}

void processImu() {
  float ax, ay, az;
  if (!StickCP2.Imu.update()) return;
  StickCP2.Imu.getAccel(&ax, &ay, &az);

  uint32_t now = micros();
  float dt = (now - lastMicros) / 1e6f;
  lastMicros = now;
  if (dt <= 0 || dt > 0.2f) return;

  // медленный фильтр = направление гравитации (устройство может висеть под углом)
  gx += 0.01f * (ax - gx);
  gy += 0.01f * (ay - gy);
  gz += 0.01f * (az - gz);
  float gl = sqrtf(gx * gx + gy * gy + gz * gz);
  if (gl < 0.1f) return;
  float hx = gx / gl, hy = gy / gl, hz = gz / gl;

  // ускорение вдоль вертикали (плюс = вверх), м/с^2
  float av = ((ax - gx) * hx + (ay - gy) * hy + (az - gz) * hz) * 9.81f;

  vel = vel * (1.0f - dt) + av * dt;          // интеграл с утечкой, чтобы не уплывал

  float T = THR[sens];
  int dir = (vel > T) ? 1 : (vel < -T) ? -1 : 0;

  if (phase == 0 && dir != 0) { firstDir = dir; phase = 1; }
  else if (phase == 1 && dir == -firstDir) { phase = 2; }
  else if (phase == 2 && fabsf(vel) < T * 0.3f) {
    if (millis() - lastRepMs > 400) {         // защита от дребезга
      reps++;
      lastRepMs = millis();
      StickCP2.Speaker.tone(2000, 60);
    }
    phase = 0;
  }
}

void loop() {
  StickCP2.update();

  if (state == IDLE) {
    if (StickCP2.BtnA.wasPressed()) {
      countdownStart = millis();
      lastShown = -1;
      state = COUNTDOWN;
    }
    if (StickCP2.BtnB.wasPressed()) {
      sens = (sens + 1) % 3;
      lastState = (State)-1;
    }
  } else if (state == COUNTDOWN) {
    int left = 3 - (int)((millis() - countdownStart) / 1000);
    if (left != lastShown) {
      lastShown = left;
      if (left > 0) {
        char b[4]; snprintf(b, sizeof(b), "%d", left);
        drawBig(b, YELLOW);
        StickCP2.Speaker.tone(1000, 80);
      }
    }
    if (left <= 0) {
      StickCP2.Speaker.tone(2500, 300);
      startCounting();
    }
  } else if (state == COUNTING) {
    processImu();
    if (reps != lastShown) {
      lastShown = reps;
      char b[8]; snprintf(b, sizeof(b), "%d", reps);
      drawBig(b, GREEN);
    }
    if (StickCP2.BtnA.wasPressed()) { state = IDLE; lastState = (State)-1; }
    if (StickCP2.BtnB.wasPressed()) { reps = 0; phase = 0; vel = 0; lastShown = -1; }
  }

  if (state == IDLE && lastState != IDLE) { drawIdle(); }
  lastState = state;
  delay(8);
}
