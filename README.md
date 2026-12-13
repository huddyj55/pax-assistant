<p align="center"><img src="logo.png" width="96" alt="Pax"></p>

# Pax Assistant

Talk to **Pax** out loud. Your phone is the microphone for now, and an **ESP32-C3** plays Pax's answer on a speaker.

```
 phone mic page ──► Pax servers (mailbox) ──► ESP32-C3 ──► pax-cloud (Pax's brain)
                                                 │
                         speaker ◄── HW-104 ◄── GPIO 3 (Pax's voice)
```

1. You talk into the **phone page**. Your phone turns your speech into words.
2. The words go into a mailbox on the Pax servers (Supabase), under your Pax account.
3. The **ESP32-C3** checks the mailbox about every 1.5 seconds, picks up what you said, and sends it to **pax-cloud**: the same shared brain as the Pax website. What you say teaches Pax, same as on the site.
4. The ESP32 speaks the answer with a built-in robot voice (SAM) as PWM on **GPIO 3**, into the **HW-104** amp and speaker. The answer also shows on your phone.

## 1. Wiring

| ESP32-C3 Super Mini | HW-104 (PAM8403)      |
|---------------------|-----------------------|
| **GPIO 3**          | **L** input (through the filter below) |
| **G** (GND)         | **⏚** input ground *and* power **−** |
| **5V**              | power **+** (5 V)     |

Speaker → HW-104 **L+ / L−** speaker output. Don't connect either speaker wire to ground.

**The little filter (recommended):** GPIO 3 → **1 kΩ resistor** → HW-104 L input, then a **22 nF (0.022 µF) capacitor** from the L input to GND.
It smooths the PWM into a sound wave. Without it the voice still works but sounds hissier.
Turn the HW-104's knob down at first: the ESP32's signal is louder than the amp expects.

**If it sounds crackly or distorted:** the ESP32's signal is too strong for the HW-104. Lower `VOLUME` at the top of the code (it's 35) and turn the amp's knob up instead.
A **10 kΩ resistor** in place of the 1 kΩ one also tones the signal down.

**If the speaker has static or buzzing:**
- Use the filter above. It makes the biggest difference.
- Put a **100–470 µF capacitor** across the HW-104's power pins (+ to 5V, − to GND), close to the amp. That soaks up the ticking the Wi-Fi makes on the power line.
- Keep the audio wire from GPIO 3 short, and away from the ESP32's antenna (the end of the board).
- The code switches the speaker pin fully off when Pax isn't talking, so there should be silence between answers.

## 2. Flash the ESP32-C3

**Arduino IDE**
1. Boards Manager: install **esp32** by Espressif.
2. Library Manager: install **ArduinoJson** (v7, by Benoit Blanchon). That's the only library. The robot voice (SAM, from ESP8266SAM by Earle F. Philhower, III, GPL-3.0) is built into the one code file.
3. Open `firmware/pax_speaker/pax_speaker.ino` (or paste it into a new sketch: it's one file).
4. Tools → Board: **ESP32C3 Dev Module**, **USB CDC On Boot: Enabled**, Partition Scheme: **Huge APP** (needed: Bluetooth makes the program big).
5. Upload. Open Serial Monitor at 115200 to see what it's doing.

**PlatformIO:** open the `firmware` folder and press Upload (`platformio.ini` is already set up).

## 3. Connect it

**First time (any phone, iPhone too):**
1. Plug in the speaker. It says *"On your phone, join the wifi called Pax setup."*
2. On your phone: **Settings → Wi-Fi → Pax-Setup**. A page pops up by itself.
3. Tap your Wi-Fi (or type it), type its password and your **Pax username and password**. Tap **Save**. Stay on the page until it says Saved.
4. It restarts, joins your Wi-Fi and says *"Hi, I'm Pax."* (It uses your Pax password once to sign in, then deletes it.)

**Add more Wi-Fi later (hotspots too):** in the app tap **🔊 Speaker** → type the Wi-Fi → **Add Wi-Fi**.
It's saved to your Pax account; the speaker downloads it within a minute while it's online and remembers it.
So add your phone's hotspot while the speaker is at home, and it can use it when you take it out.
The 🔊 Speaker panel also shows if the speaker is online and which Wi-Fi it's on.

- If the speaker can't find any Wi-Fi it knows for a minute, it turns **Pax-Setup** back on (for 5 minutes, then looks again).
- Hotspots must be 2.4 GHz: iPhone → turn on **Maximize Compatibility**; Android → hotspot band **2.4 GHz**.
- Android (Chrome) can also connect over Bluetooth in the 🔊 Speaker panel.
- You can also type Wi-Fi networks (and a Pax login) at the top of `pax_speaker.ino`. Don't upload that filled-in copy to GitHub.
- To forget everything: hold **BOOT** while plugging it in (keep holding ~3 seconds).

## Natural human voice

In the app: **🔊 Speaker → Voice → Natural human voice** (pick a voice; *Hear it on this phone* to try it).
Your **phone makes the voice** with Piper text-to-speech (free, runs in the page) and sends the sound to the speaker,
which plays it on **pin 3** through the HW-104, using the ESP32's built-in audio hardware (PDM) for smooth sound.

- First time: the voice downloads to your phone (about 60 MB, use Wi-Fi). After that it's saved.
- Keep the Pax Assistant page open while Pax talks. If the phone doesn't send the voice, the speaker uses its robot voice.

## 4. Talk to it

Open **https://huddyj55.github.io/pax-assistant/** on your phone and tap the mic.
- Works in **Chrome on Android** and **Safari on iPhone**. Allow the microphone when asked.
- **Keep listening** turns on hands-free mode. It waits for Pax to finish talking before it listens again, so it doesn't hear itself.
- You can also type.

## Files

| Path | What it is |
|------|------------|
| `index.html` | the phone mic page (served by GitHub Pages) |
| `voice/` | the voice program the phone uses for the natural voice (see `voice/README.md`) |
| `firmware/pax_speaker/pax_speaker.ino` | ESP32-C3 code |
| `firmware/platformio.ini` | PlatformIO build settings |
| `supabase/speaker_setup.sql` | the mailbox and speaker sign-in functions on the Pax Supabase project |

## Notes
- The voice is **SAM**, a classic 1980s robot voice made right on the ESP32. Change speed/pitch in `samSay()`; volume is `VOLUME` at the top.
- The ESP32 uses HTTPS but doesn't check the server's certificate (`setInsecure()`). That's normal for hobby boards, but someone who controls your network could pretend to be the server.
- The speaker gets its own Pax login from the app (no password stored) and swaps it for a fresh one every day, so it doesn't run out.
- Wi-Fi you add in the app is stored in your Pax account (Supabase) so the speaker can download it, and on the ESP32.
- **When you get a mic:** an I2S mic (like an INMP441) can record on the ESP32 and send the audio to the Pax servers for speech-to-text. The rest stays the same.
