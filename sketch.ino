#include <Arduino_RouterBridge.h>
#include <Arduino_LED_Matrix.h>
#include <string.h>

// =====================================================
// HARDWARE
// =====================================================

Arduino_LED_Matrix matrix;

const uint8_t PIN_UP   = 10;
const uint8_t PIN_DOWN = 12;

// PWM output — drives the haptic motor driver IC
const uint8_t PWM_PIN   = 5;
const uint8_t PWM_IDLE  = 0;     // quiet
const uint8_t PWM_PULSE = 255;   // 100% duty

const unsigned long PULSE_MS = 80;

// Button settings
const unsigned long DEBOUNCE_MS   = 40;
const unsigned long LONG_PRESS_MS = 800;

// Selection-confirmation blink
const unsigned long BLINK_ON_MS  = 150;
const unsigned long BLINK_OFF_MS = 150;
const int           BLINK_COUNT  = 3;

// =====================================================
// LED MATRIX MODES
// =====================================================

enum {
  M_OFF = 0,
  M_BLINK,
  M_UP,
  M_DOWN,
  M_LEFT,
  M_RIGHT,
  M_CENTER
};

volatile int mode = M_OFF;
volatile unsigned long lastModeTime = 0;

int  shownMode       = -1;
bool shownBlink      = false;
bool trackingStarted = false;

int currentIcon = -1;

volatile unsigned long pulseUntil = 0;
volatile bool pulsing = false;

const int PCOLS = 13;
const int PROWS = 8;
const int LW = 8;
const int LH = 13;
const int ROTATION = 2;

// matrix.draw() expects 0..7 (3-bit grayscale). Both icons AND arrows
// use this value now — do not switch to 255 unless you also switch the
// renderer to matrix.loadPixels(), which expects different packing.
const uint8_t LED_LEVEL = 7;

uint8_t logicalBuf[LW * LH];
uint8_t frame[PCOLS * PROWS];

// =====================================================
// ICONS
// =====================================================

const int NUM_ICONS = 13;

const char* const NAMES[NUM_ICONS] = {
  "black tape", "glue gun", "hammer", "meter", "multimeter",
  "paint brush", "scissors", "screwdriver", "solder iron", "stapler",
  "white tape", "wire cutter", "wire stripper",
};

const char* const ICONS[NUM_ICONS][LH] = {

  { "##..#.#.", "#.#.#.#.", "##..##..", "#.#.#.#.", "##..#.#.",
    "........", "..###...", ".#####..", "###.###.", "##...##.",
    "###.###.", ".#####..", "..###..." },

  { "...#....", "..#.#...", ".#####..", ".#...#..", ".#.###..",
    ".#...#..", ".#.###.#", ".#...##.", ".#####..", "..#.....",
    ".#######", ".#.....#", ".#######" },

  { "........", "........", "..######", ".#######", "########",
    "##.####.", "#...##..", "....##..", "....##..", "....##..",
    "....##..", "....##..", "........" },

  { "########", "#####..#", "#......#", "###....#", "#......#",
    "#####..#", "#......#", "###....#", "#......#", "#####..#",
    "#......#", "###....#", "########" },

  { "########", "#.####.#", "#.####.#", "#......#", "#..##..#",
    "#.#.##.#", "#.#..#.#", "#..##..#", "#......#", "#.#..#.#",
    "#......#", "#.#.#..#", "########" },

  { "########", "########", "#.#.##.#", "#......#", "#......#",
    ".#....#.", "..#..#..", "..#..#..", "..#..#..", "..#..#..",
    "..#..#..", "..#..#..", "...##..." },

  { "#......#", ".#....#.", ".#....#.", "..#..#..", "...##...",
    "...##...", "..#..#..", ".#....#.", ".##..##.", "#..##..#",
    "#..##..#", "#..##..#", ".##..##." },

  { "..#####.", "..#.#.#.", "..#.#.#.", "...###..", "....#...",
    "........", "...###..", "..#...#.", ".#..#..#", ".#.###.#",
    ".#..#..#", "..#...#.", "...###.." },

  { ".####...", ".####...", ".####...", ".####...", "######..",
    "..##..#.", "..##.#..", "..##..#.", "..##.#..", "...#..#.",
    "...#....", "..###...", "########" },

  { "#...###.", "#.#.####", "#.#.####", "#.#.####", "#.#.####",
    "#.#.###.", "#..####.", "#..####.", "#..###..", "######..",
    "######..", "##.##...", "#####..." },

  { "#.#.#.#.", "#.#.#.#.", "#.#.###.", "###.#.#.", "#.#.#.#.",
    "........", "..###...", ".#####..", "###.###.", "##...##.",
    "###.###.", ".#####..", "..###..." },

  { "..####..", ".#....#.", ".#....#.", "..#..#..", "...##...",
    "...##...", "..#..#..", ".#....#.", ".#....#.", "#......#",
    "#......#", "#......#", "##....##" },

  { ".##..##.", ".#....#.", "########", "..#..#..", "...##...",
    "...##...", "..#..#..", ".#....#.", ".#....#.", "#......#",
    "#......#", "#......#", "##....##" },
};

// =====================================================
// TRACKING ARROWS — PHYSICAL 13x8 MATRIX
// =====================================================

const char* ARROW_UP[PROWS] = {
  ".....###.....",
  "....#####....",
  "...#######...",
  "......#......",
  "......#......",
  "......#......",
  "......#......",
  "......#......"
};

const char* ARROW_DOWN[PROWS] = {
  "......#......",
  "......#......",
  "......#......",
  "......#......",
  "......#......",
  "...#######...",
  "....#####....",
  ".....###....."
};

const char* ARROW_LEFT[PROWS] = {
  "....#........",
  "...##........",
  "..###........",
  "#############",
  "..###........",
  "...##........",
  "....#........",
  "............."
};

const char* ARROW_RIGHT[PROWS] = {
  "........#....",
  "........##...",
  "........###..",
  "#############",
  "........###..",
  "........##...",
  "........#....",
  "............."
};

const char* ARROW_CENTER[PROWS] = {
  ".............",
  ".............",
  "....#####....",
  "....#####....",
  "....#####....",
  "....#####....",
  ".............",
  "............."
};

// =====================================================
// ICON LOOKUP
// =====================================================

struct LabelMap {
  const char* code;
  int         icon;
};

const LabelMap LABEL_MAP[] = {
  { "BLKT", 0  },
  { "GLUE", 1  },
  { "HAMR", 2  },
  { "MTER", 3  },
  { "MULT", 4  },
  { "PNTB", 5  },
  { "SCIS", 6  },
  { "SCRW", 7  },
  { "SOLD", 8  },
  { "STPL", 9  },
  { "WHTT", 10 },
  { "WCUT", 11 },
  { "WSTR", 12 },
};

int labelToIcon(const String& code) {
  for (unsigned i = 0; i < sizeof(LABEL_MAP) / sizeof(LABEL_MAP[0]); i++) {
    if (code.equalsIgnoreCase(LABEL_MAP[i].code)) {
      return LABEL_MAP[i].icon;
    }
  }
  return -1;
}

// =====================================================
// HAPTIC FEEDBACK
// =====================================================

void hapticPulse() {
  analogWrite(PWM_PIN, PWM_PULSE);
  pulseUntil = millis() + PULSE_MS;
  pulsing = true;
}

void updateHaptic() {
  if (pulsing && (long)(millis() - pulseUntil) >= 0) {
    analogWrite(PWM_PIN, PWM_IDLE);
    pulsing = false;
  }
}

// =====================================================
// LOGICAL CANVAS HELPERS
// =====================================================

void buildFrameFromLogical() {
  memset(frame, 0, sizeof(frame));

  for (int y = 0; y < LH; y++) {
    for (int x = 0; x < LW; x++) {
      uint8_t v = logicalBuf[y * LW + x];
      if (v == 0) continue;

      int pr, pc;
      if (ROTATION == 2) {
        pc = (PCOLS - 1) - y;
        pr = x;
      } else {
        pc = y;
        pr = (PROWS - 1) - x;
      }

      frame[pr * PCOLS + pc] = v;
    }
  }
}

// =====================================================
// ICON DRAWING
// =====================================================

void drawIcon(int index) {
  if (index < 0 || index >= NUM_ICONS) return;

  currentIcon = index;

  memset(logicalBuf, 0, sizeof(logicalBuf));
  for (int y = 0; y < LH; y++) {
    const char* row = ICONS[index][y];
    if (strlen(row) != LW) continue;
    for (int x = 0; x < LW; x++) {
      if (row[x] == '#') logicalBuf[y * LW + x] = LED_LEVEL;
    }
  }

  buildFrameFromLogical();
  matrix.draw(frame);

  Serial.print("ICON ");
  Serial.print(index + 1);
  Serial.print("/");
  Serial.print(NUM_ICONS);
  Serial.print(": ");
  Serial.println(NAMES[index]);
}

// =====================================================
// SELECTION CONFIRMATION ANIMATION
// =====================================================

void blinkSelectedIcon() {
  if (currentIcon < 0 || currentIcon >= NUM_ICONS) return;

  Serial.print("BLINK: ");
  Serial.println(NAMES[currentIcon]);

  for (int i = 0; i < BLINK_COUNT; i++) {
    drawIcon(currentIcon);
    delay(BLINK_ON_MS);

    matrix.clear();   // <-- was memset + matrix.loadPixels
    delay(BLINK_OFF_MS);
  }
}

// =====================================================
// PHYSICAL MATRIX PATTERN LOADER
// =====================================================

void loadPhysicalPattern(const char* rows[]) {
  memset(frame, 0, sizeof(frame));

  for (int y = 0; y < PROWS; y++) {
    const char* row = rows[y];
    if (strlen(row) != PCOLS) continue;

    for (int x = 0; x < PCOLS; x++) {
      if (row[x] == '#') {
        frame[y * PCOLS + x] = LED_LEVEL;   // <-- was 255
      }
    }
  }

  // IMPORTANT: draw() interprets each byte as an 8-bit grayscale value
  // (0..7 effective for 3-bit mode). loadPixels() interprets the array
  // as packed bit data, which is why the arrows came out garbled.
  matrix.draw(frame);
}

// =====================================================
// PUBLIC BRIDGE CALLBACKS
// =====================================================

void showLabel(String label) {
  if (trackingStarted) return;
  int icon = labelToIcon(label);
  if (icon >= 0) drawIcon(icon);
}

void setMode(int m) {
  if (!trackingStarted) return;

  if (m < M_OFF || m > M_CENTER) {
    Serial.print("INVALID MODE: ");
    Serial.println(m);
    return;
  }

  mode = m;
  lastModeTime = millis();

  Serial.print("RECEIVED MODE: ");
  Serial.println(m);

  if (m != M_OFF) {
    hapticPulse();
  }
}

void startTracking(int value) {
  analogWrite(PWM_PIN, PWM_IDLE);
  pulsing = false;

  blinkSelectedIcon();

  trackingStarted = true;
  mode = M_OFF;
  lastModeTime = millis();
  shownMode = -1;

  matrix.clear();   // <-- was memset + matrix.loadPixels

  Serial.println("TRACKING MODE ON");
}

// =====================================================
// TRACKING RENDER
// =====================================================

void renderMatrix() {
  unsigned long now = millis();
  int currentMode = mode;

  if (currentMode != M_OFF && now - lastModeTime > 1500) {
    mode = M_OFF;
    currentMode = M_OFF;
  }

  bool blink = false;
  if (currentMode == M_BLINK) {
    blink = ((now / 250) % 2) == 0;
  }

  if (currentMode == shownMode && blink == shownBlink) return;

  shownMode  = currentMode;
  shownBlink = blink;

  if (currentMode == M_UP) {
    loadPhysicalPattern(ARROW_UP);
  } else if (currentMode == M_DOWN) {
    loadPhysicalPattern(ARROW_DOWN);
  } else if (currentMode == M_LEFT) {
    loadPhysicalPattern(ARROW_LEFT);
  } else if (currentMode == M_RIGHT) {
    loadPhysicalPattern(ARROW_RIGHT);
  } else if (currentMode == M_CENTER) {
    loadPhysicalPattern(ARROW_CENTER);
  } else if (currentMode == M_BLINK && blink) {
    loadPhysicalPattern(ARROW_CENTER);
  } else {
    matrix.clear();   // <-- was memset + matrix.loadPixels
  }
}

// =====================================================
// BUTTON HANDLING
// =====================================================

struct ButtonState {
  uint8_t pin;
  int direction;
  bool rawState;
  bool stableState;
  bool longPressSent;
  unsigned long lastDebounce;
  unsigned long pressStart;
};

ButtonState buttons[2] = {
  {PIN_UP,   -1, false, false, false, 0, 0},
  {PIN_DOWN,  1, false, false, false, 0, 0}
};

void handleButton(uint8_t index) {
  ButtonState &b = buttons[index];

  bool reading = digitalRead(b.pin);
  unsigned long now = millis();

  if (reading != b.rawState) {
    b.rawState = reading;
    b.lastDebounce = now;
  }

  if (now - b.lastDebounce > DEBOUNCE_MS) {
    if (reading != b.stableState) {
      b.stableState = reading;

      if (b.stableState) {
        b.pressStart = now;
        b.longPressSent = false;
      } else {
        if (!b.longPressSent) {
          Bridge.notify("button", b.direction);
        }
      }
    }
  }

  if (b.stableState && !b.longPressSent) {
    if (now - b.pressStart >= LONG_PRESS_MS) {
      b.longPressSent = true;
      Bridge.notify("button", 2);
    }
  }
}

// =====================================================
// SETUP / LOOP
// =====================================================

void setup() {
  Serial.begin(115200);

  pinMode(PWM_PIN, OUTPUT);
  analogWrite(PWM_PIN, PWM_IDLE);

  pinMode(PIN_UP,   INPUT_PULLDOWN);
  pinMode(PIN_DOWN, INPUT_PULLDOWN);

  matrix.begin();
  matrix.setGrayscaleBits(3);

  matrix.clear();   // <-- was memset + matrix.loadPixels

  Bridge.begin();
  Bridge.provide("show_label",     showLabel);
  Bridge.provide("led_mode",       setMode);
  Bridge.provide("start_tracking", startTracking);

  showLabel("BLKT");

  delay(1500);
  Bridge.notify("button", 0);
}

void loop() {
  handleButton(0);
  handleButton(1);

  if (trackingStarted) {
    renderMatrix();
  }

  updateHaptic();
}                                                                                                             
