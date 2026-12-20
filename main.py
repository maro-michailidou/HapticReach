
import time
from threading import Timer

from arduino.app_utils import App, Bridge
from arduino.app_bricks.video_objectdetection import VideoObjectDetection


# ---------------- DETECTION SETTINGS ----------------

CONF_MIN = 0.40
CONF_ARROW = 0.55
CONF_ARROW_EXIT = 0.45

SMOOTHING = 0.4
MIN_HITS = 5

FRAME_W = 640
FRAME_H = 480

MIRROR = False
CENTER_ZONE = 0.25


# ---------------- OBJECT LABELS ----------------

LABELS = [
    "black tape",
    "glue gun",
    "hammer",
    "meter",
    "multimeter",
    "paint brush",
    "scissors",
    "screwdriver",
    "solder iron",
    "stapler",
    "white tape",
    "wire cutter",
    "wire stripper",
]

# Four-character labels for the 13-column LED matrix.
DISPLAY_LABELS = {
    "black tape": "BLKT",
    "glue gun": "GLUE",
    "hammer": "HAMR",
    "meter": "MTER",
    "multimeter": "MULT",
    "paint brush": "PNTB",
    "scissors": "SCIS",
    "screwdriver": "SCRW",
    "solder iron": "SOLD",
    "stapler": "STPL",
    "white tape": "WHTT",
    "wire cutter": "WCUT",
    "wire stripper": "WSTR",
}

selected = 0

# Tracking stays disabled until a long press.
tracking_enabled = False


# ---------------- TRACKING MODES ----------------

MODE_OFF = 0
MODE_BLINK = 1
MODE_UP = 2
MODE_DOWN = 3
MODE_LEFT = 4
MODE_RIGHT = 5
MODE_CENTER = 6


# ---------------- TRACKING STATE ----------------

last_sent = 0.0
last_seen = 0.0

arrow_active = False
smooth_conf = 0.0
hits = 0


# ---------------- VIDEO DETECTOR ----------------

video_detector = VideoObjectDetection(
    confidence=CONF_MIN,
    debounce_sec=0.0
)


# ---------------- DISPLAY ----------------

def show_current():

    if tracking_enabled:
        return

    label = LABELS[selected]
    display_label = DISPLAY_LABELS[label]

    print(f"Selected object: {label}")

    Bridge.notify("show_label", display_label)


# ---------------- RESET TRACKING STATE ----------------

def reset_tracking_state():

    global last_sent, last_seen
    global arrow_active, smooth_conf, hits

    last_sent = 0.0
    last_seen = 0.0

    arrow_active = False
    smooth_conf = 0.0
    hits = 0


# ---------------- BUTTON HANDLING ----------------

def on_button(value):

    global selected
    global tracking_enabled

    value = int(value)

    # Initial display refresh from Arduino.
    if value == 0:

        show_current()
        return

    # LONG PRESS: confirm selected object.
    if value == 2:

        if tracking_enabled:
            return

        tracking_enabled = True

        reset_tracking_state()

        print()
        print("==============================")
        print(f"TRACKING STARTED: {LABELS[selected]}")
        print("==============================")

        # Tell Arduino to remove the label.
        # Tracking indicators will now take over.
        Bridge.notify("start_tracking", 1)

        Bridge.notify("led_mode", MODE_OFF)

        return

    # SHORT PRESS: browse objects.
    if value in (-1, 1):

        if tracking_enabled:
            return

        selected = (selected + value) % len(LABELS)

        reset_tracking_state()

        show_current()


# ---------------- POSITION CLASSIFICATION ----------------

def choose_mode(conf, box):

    global arrow_active

    if hits < MIN_HITS:
        return MODE_BLINK

    if arrow_active:

        if conf < CONF_ARROW_EXIT:
            arrow_active = False

    elif conf >= CONF_ARROW:
        arrow_active = True

    if not arrow_active:
        return MODE_BLINK

    x1, y1, x2, y2 = box

    nx = (
        (x1 + x2) / 2 - FRAME_W / 2
    ) / (FRAME_W / 2)

    ny = (
        (y1 + y2) / 2 - FRAME_H / 2
    ) / (FRAME_H / 2)

    if MIRROR:
        nx = -nx

    if (
        abs(nx) < CENTER_ZONE and
        abs(ny) < CENTER_ZONE
    ):
        return MODE_CENTER

    if abs(nx) >= abs(ny):

        return MODE_RIGHT if nx > 0 else MODE_LEFT

    return MODE_DOWN if ny > 0 else MODE_UP


# ---------------- OBJECT DETECTION ----------------

def on_all_detections(detections: dict):

    global last_sent, last_seen
    global arrow_active, smooth_conf, hits

    # Do nothing until the user confirms an object.
    if not tracking_enabled:
        return

    selected_label = LABELS[selected]

    items = detections.get(selected_label)

    if not items:
        return

    best = max(
        items,
        key=lambda d: d.get("confidence", 0)
    )

    box = best.get("bounding_box_xyxy")
    conf = best.get("confidence", 0)

    if not box or conf < CONF_MIN:
        return

    now = time.time()

    # Reset smoothing if the object was lost.
    if now - last_seen > 1.5:

        arrow_active = False
        hits = 0
        smooth_conf = conf

    else:

        smooth_conf = (
            SMOOTHING * conf
            + (1 - SMOOTHING) * smooth_conf
        )

    hits += 1
    last_seen = now

    mode = choose_mode(smooth_conf, box)

    # Limit updates to approximately 10 per second.
    if now - last_sent < 0.1:
        return

    last_sent = now

    print(
        f"Tracking: {selected_label} "
        f"confidence={conf:.2f} "
        f"smoothed={smooth_conf:.2f} "
        f"hits={hits} "
        f"mode={mode}"
    )

    Bridge.notify("led_mode", mode)


# ---------------- BRIDGE REGISTRATION ----------------

# IMPORTANT:
# This registers the Python callback that receives
# button events sent by the Arduino sketch.
Bridge.provide("button", on_button)


# ---------------- START APPLICATION ----------------

video_detector.on_detect_all(on_all_detections)

# Refresh the display after the application starts.
Timer(2, show_current).start()

print("================================")
print("OBJECT TRACKING APPLICATION")
print("================================")
print("Short press UP/DOWN: browse objects")
print("Long press either button: confirm object")
print("================================")

App.run()
