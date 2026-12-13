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
4. Tools → Board: **ESP32C3 Dev Module**, **USB CDC On Boot: Enabled**, Partition Scheme: **Huge APP**.
5. Upload. Open Serial Monitor at 115200 to see what it's doing.

**PlatformIO:** open the `firmware` folder and press Upload (`platformio.ini` is already set up).

## 3. Set it up

**Easiest:** at the top of `pax_speaker.ino`, type your Wi-Fi networks (home, phone hotspot, more if you want) and your Pax username and password. It joins whichever network it can find, and switches when one goes away. Don't upload that filled-in copy to GitHub.

Phone hotspots: on iPhone turn on **Maximize Compatibility**; on Android set the hotspot band to **2.4 GHz**.

**Or use the setup page:**

1. On first boot the ESP32 makes a Wi-Fi network called **Pax-Setup** (the blue LED blinks).
2. Join it on your phone, go to **http://192.168.4.1**.
3. Type your home Wi-Fi name and password, and your **Pax username and password**. Tap Save.
4. It restarts, joins your Wi-Fi and says *"Hi, I'm Pax."*

To redo the setup: hold the **BOOT** button while plugging it in, and keep holding ~3 seconds.

## 4. Talk to it

Open **https://huddyj55.github.io/pax-assistant/** on your phone, sign in with the **same Pax account**, and tap the mic.
- Works in **Chrome on Android** and **Safari on iPhone**. Allow the microphone when asked.
- **Keep listening** turns on hands-free mode. It waits for Pax to finish talking before it listens again, so it doesn't hear itself.
- You can also type.

## Files

| Path | What it is |
|------|------------|
| `index.html` | the phone mic page (served by GitHub Pages) |
| `firmware/pax_speaker/pax_speaker.ino` | ESP32-C3 code |
| `firmware/platformio.ini` | PlatformIO build settings |
| `supabase/speaker_setup.sql` | the mailbox (table + functions) on the Pax Supabase project |

## Notes
- The voice is **SAM**, a classic 1980s robot voice made right on the ESP32. Change speed/pitch in `samSay()`; volume is `VOLUME` at the top.
- The ESP32 uses HTTPS but doesn't check the server's certificate (`setInsecure()`). That's normal for hobby boards, but someone who controls your network could pretend to be the server.
- The ESP32 keeps your Pax password in its flash memory so it can sign in again when its login runs out (every 60 days).
- **When you get a mic:** an I2S mic (like an INMP441) can record on the ESP32 and send the audio to the Pax servers for speech-to-text. The rest stays the same.
