# HapticReach
Handheld tool finder on the Arduino UNO Q: a USB camera and Edge Impulse object detection locate a chosen tool, then an LED matrix and haptic motor guide your hand to it.

# Haptic Reach

Ever put a tool down on your workbench, looked away for a second, and then had no idea where it went? That's the problem I'm trying to solve here.

Haptic Reach is a handheld device that helps you find the tool you're looking for. You tell it what you want, it looks around the workspace with a camera, and then it nudges your hand in the right direction with light and vibration.

It runs on an **Arduino UNO Q**, with a custom object detection model I trained in **Edge Impulse** on the tools I actually use at my bench.

> **This is a work in progress.** Detection, object selection, the LED guidance and the haptic pulses all work. The enclosure, battery setup and smarter haptic patterns are still being worked on.

The full story is on [Hackster](https://www.hackster.io/maro-michailidou/haptic-reach-handheld-tool-finder-f453ac).

![Haptic Reach prototype on the workbench](haptic-reach-prototyping.jpg)

## How you use it

1. **Pick an object.** Two buttons scroll through the 13 tools it knows. Each one is shown as a little pixel icon on the UNO Q's built-in LED matrix.
2. **Hold a button to confirm.** A long press (about a second) locks in your choice. The icon blinks three times and the device starts searching.
3. **Sweep the camera around.** While it can't see the object, nothing happens. Once it spots something that might be your tool, the matrix blinks.
4. **Follow the arrow.** When it's confident, an arrow shows which way the object is in the camera's view. When the object is right in the middle, you get a solid square. The haptic motor gives a small buzz with every update.

The 13 objects it knows: black tape, glue gun, hammer, ruler, multimeter, paint brush, scissors, screwdriver, solder iron, stapler, white tape, wire cutter and wire stripper.

## How it's put together

The app is split in two, which is how Arduino App Lab and the UNO Q work:

- `python/main.py` runs on the Linux side. It reads the camera, runs the detection model, smooths the results and decides what the device should show.
- `sketch/sketch.ino` runs on the microcontroller side. It reads the buttons, draws the icons and arrows on the LED matrix and drives the haptic motor.

The two talk to each other through the UNO Q's Bridge. The sketch sends button presses to Python, and Python sends back which icon to show, when tracking starts, and which indicator to display.

### Making the guidance feel stable

My first versions flickered a lot, with arrows jumping around as the confidence bounced up and down. A few small things fixed most of it:

- Confidence is smoothed over time instead of used raw.
- It needs 5 detections in a row before it commits to an arrow.
- It switches to an arrow at 0.55 confidence but only falls back to blinking below 0.45, so it doesn't flip-flop around one threshold.
- Anything below 0.40 is ignored.

All of these are constants at the top of `main.py`, so they're easy to tune for your own objects and lighting. If left and right feel backwards with your camera, set `MIRROR = True`.

### A note on the LED matrix

The matrix has 13 columns and 8 rows, which is too small for readable text, so I designed pixel icons for each object. Icons are drawn as 8×13 grids of `#` and `.` in the sketch and rotated onto the physical matrix. Some of them (hammer, screwdriver, stapler, glue gun) are still rough, and I'm still working on making them clearer.

One thing that cost me some time: `matrix.draw()` wants 0 to 7 grayscale values, while `matrix.loadPixels()` expects packed bits. Mixing the two made my arrows come out garbled. The sketch now uses `draw()` everywhere.

## What you need

- Arduino UNO Q
- Logitech HD Pro USB webcam
- Seeed Grove Haptic Motor
- Two push buttons
- A battery for portable power

Wiring:

- Up button: D10, wired to 3.3 V (internal pulldown)
- Down button: D12, wired to 3.3 V (internal pulldown)
- Haptic motor driver: D5 (PWM)

The enclosure is designed in Autodesk Fusion but it is still a work in progress unfortunately. 

## Running it yourself

1. Open Arduino App Lab and start a new app from the video object detection example.
2. Replace the app's Python and sketch files with `python/main.py` and `sketch/sketch.ino` from this repo. Also copy `sketch/sketch.yaml` (it sets the board profile for the UNO Q) and `app.yaml` if included.
3. Hook up the camera, buttons and haptic motor as above.
4. **Select "Run at startup" when you compile and run the project.** This is what makes the app launch by itself whenever the UNO Q gets power, which is what you want for a handheld device running off a battery with no laptop attached.
5. Use it: short presses browse, a long press confirms.

## The detection model

The model is a custom object detection model trained in [Edge Impulse Studio](https://edgeimpulse.com/). I labeled every image myself by drawing bounding boxes around the tools in my workspace.

### Dataset

- **1,710 labeled items** across 13 classes
- **80/20 train/test split**: 1,368 for training, 342 for testing
- The classes aren't balanced. Multimeter and paint brush have the most samples (around 160 to 170 each in training), while glue gun and solder iron have the fewest (around 35 each).

### Results

Quantized (int8) model, on the validation set:

| Metric | Value |
|--------|-------|
| F1 score | 75.8% |
| Precision | 0.82 |
| Recall | 0.70 |

Edge Impulse's built-in profiling estimates **9 ms inference, 123 KB peak RAM and 82.4 KB flash** (EON Compiler, RAM optimized). These are estimates from Edge Impulse's profiler, not measurements on the UNO Q.

Per-class F1 on the validation set:

| Class | F1 | Class | F1 |
|-------|----|-------|----|
| meter | 0.97 | solder iron | 0.67 |
| black tape | 0.84 | paint brush | 0.65 |
| hammer | 0.81 | glue gun | 0.62 |
| scissors | 0.80 | white tape | 0.57 |
| stapler | 0.79 | multimeter | 0.73 |
| screwdriver | 0.78 | wire cutter | 0.73 |
| wire stripper | 0.76 | | |

### What the numbers mean in practice

- **It misses more than it mislabels.** In the confusion matrix, the model never mistakes one tool for another. Every error is an object being classified as background. That's why `main.py` smooths confidence over time and waits for several detections before showing an arrow, so a few missed frames don't make the guidance jump around.
- **White tape is the weakest class** (about 40% recall), followed by paint brush, glue gun and wire cutter. Meter, hammer and black tape are the most reliable.
- The weaker classes mostly line up with the ones that have fewer samples, so more and more varied images should help. I haven't tested that yet.

### Training your own

1. Photograph your tools and label them with bounding boxes in Edge Impulse Studio.
2. Train an object detection model and export it for Linux aarch64.
3. Use it in the App Lab video object detection brick.
4. Update `LABELS` and `DISPLAY_LABELS` in `main.py`, then the icons and `LABEL_MAP` in `sketch.ino`.

Screenshots of the dataset and training results are in [`docs/`](docs/).


## What's next

- Finish the enclosure and add a proper battery setup
- Directional haptic patterns, rather than the same buzz for everything
- Selecting the object by voice instead of buttons
- Testing it on a real, messy workbench
- Cleaning up the harder icons

## License

- **Code** (`python/`, `sketch/`): [MIT License](LICENSE)
- **Hardware and enclosure files**: [CERN-OHL-2.0](https://ohwr.org/project/cernohl/wikis/Documents/CERN-OHL-version-2)

## About

Made by Maro Michailidou. I do embedded hardware and PCB design. You can find me on [Hackster](https://www.hackster.io/maro-michailidou).

If you build one, improve it, or have ideas, I'd love to hear about it.
