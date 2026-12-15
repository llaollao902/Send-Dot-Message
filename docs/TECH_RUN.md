# MorseWave technical rehearsal

Allow 15–20 minutes. Start with a WAV round trip, then test playback and finally
send a message through the air in both directions. Keep the working WAV as a
backup for a noisy presentation room.

## 1. Build and check both laptops

Run these commands from the repository root on each laptop. See the
[build instructions](../README.md) for the 32-bit toolchain and PortAudio dependencies.

```sh
git pull --ff-only
make clean
make check
./morsewave devices
```

- [ ] The assembly suite reports 70 checks, the Morse suite reports 15, and both report zero failures.
- [ ] The terminal prints `CLI tests passed`.
- [ ] The device list includes a microphone with input channels and a speaker with output channels.

If Linux has the 32-bit PortAudio library and headers but automatic detection
fails, rebuild with the explicit linker flag. You may still see a pkg-config
warning. Check the device list after the build.

```sh
make clean
make check PA_LIBS=-lportaudio
./morsewave devices
```

Start with the default devices. Device numbers can change. Listing a device
only confirms discovery. Steps 3–5 test whether sound actually travels.

## 2. Check text and WAV files

Use a fresh directory so earlier recordings stay intact. Keep this terminal
open for the remaining steps. The commands below use a Linux shell.

```sh
app="$PWD/morsewave"
sample="$PWD/samples/message.txt"
run_dir=$(mktemp -d "$PWD/tech-run.XXXXXX")
echo "$run_dir"
cd "$run_dir"
"$app" encode --text "SOS TEST" -o demo.wav
"$app" decode demo.wav
```

- [ ] The encoder shows `... --- ... / - . ... -` and 15 beeps over about 6.4 seconds.
- [ ] The decoder prints `SOS TEST` and reports 800 Hz.

Now use the sample text file and save the decoded output.

```sh
"$app" encode --file "$sample" -o message.wav
"$app" decode message.wav -o decoded.txt
cat decoded.txt
```

- [ ] The saved text reads `HELLO FROM LAPTOP ONE.` including the period.

## 3. Test the menus and speaker

1. Run `"$app"`. Press **3** for Settings.
2. Check **1** Speed at 15 WPM, **2** Tone pitch at 800 Hz, **3** Volume at 60%,
   and **4** Sensitivity at 5. Use **5** for Speaker and **6** for Microphone
   if you need to change devices. Press **B** to go back.
3. Press **1** for Encoder, then **2** for Type a message. Enter `SOS TEST`.
4. Check the dots and dashes against step 2. Press **Y** to save and enter `demo-ui.wav`.
5. Press **Y** to play. After the three-second countdown, listen for the
   beeps and watch the progress bar. **Q** cancels or stops playback.
6. After playback, press **3** to return to the main menu. Press **2** for
   Decoder, then **2** for Decode a WAV file. Enter `demo-ui.wav`.
7. Check the message. Press **S** to save the text or another key to go back.

- [ ] Playback is audible and reaches `Finished.`
- [ ] File decoding shows `SOS TEST` without playing the sound.

## 4. Try live decoding on one laptop

Open a second terminal in the repository root and run `./morsewave` there.
Use one window for each role. Disconnect headphones and unmute the microphone.

1. **Receiver first.** From the main menu press **2 → 1** for Decoder → Listen.
   Wait two seconds and check that the input level responds to sound.
2. **Sender.** From the main menu press **1 → 2** for Encoder → Type a message.
   Enter `SOS`, press **N** to skip saving and **Y** to play.
3. **Receiver.** Watch for `BEEP` during each tone. Allow a few seconds of
   silence after playback for the last letter to appear.

- [ ] The receiver displays `SOS`.
- [ ] Try **W** to save text and **R** to save the recording. Check the displayed paths.
- [ ] Press **C** to clear the message and **Q** to return.

Echo cancellation can suppress a laptop's own speaker. If this test fails,
continue with separate laptops.

## 5. Send messages between two laptops

Place the laptops 0.5–1 meter apart in a quiet room. Face the transmitting
speaker toward the receiving microphone. Use **800 Hz on both laptops**.
Start at 15 WPM, 60% sender volume and receiver sensitivity 5.

1. On laptop B, start **Decoder → Listen** before laptop A plays anything.
2. On laptop A, choose **Encoder → Type a message**. Enter the first row
   below, skip saving and play it.
3. Compare the receiver's text with the original, including spaces and punctuation.
   Mark the result, press **C** on the receiver and repeat for each row.
4. Swap roles and repeat. The laptops communicate through sound without a network.

| Message | A → B | B → A |
| --- | --- | --- |
| `SOS` | ☐ | ☐ |
| `HELLO` | ☐ | ☐ |
| `HELLO WORLD` | ☐ | ☐ |
| `CMSC 131` | ☐ | ☐ |
| `TEST 123` | ☐ | ☐ |
| `HELLO FROM LAPTOP ONE.` | ☐ | ☐ |

## 6. Verify error handling

Return to the main menu and press **5** to exit. In the terminal from step 2,
run each command separately. Each should report an error and return a nonzero status.

```sh
"$app" encode --text SOS --wpm abc -o bad.wav
"$app" decode missing.wav
"$app" decode demo.wav --sensitivity 15
"$app" encode --text SOS --file "$sample" -o bad.wav
```

Finally, force a pitch mismatch and verify that a failed decode preserves existing text.

```sh
echo "KEEP THIS MESSAGE" > preservation-test.txt
"$app" decode demo.wav --tone 1500 -o preservation-test.txt
echo "$?"
cat preservation-test.txt
```

- [ ] The decoder reports no beeps at 1500 Hz, exits with status `1` and leaves `KEEP THIS MESSAGE` intact.

## Troubleshooting

| Symptom | Try first |
| --- | --- |
| No playback | Check system volume and select the speaker under Settings → 5. |
| Input level stays flat | Check microphone permissions, mute and Settings → 6. |
| Random letters during silence | Lower sensitivity to 3–4 and reduce background noise. |
| Missed beeps | Confirm matching pitch, then try sensitivity 6–7. |
| Incorrect letters | Slow the sender to 10–12 WPM and retry `SOS`. |
| File tests pass but audio is disabled | Repeat the PortAudio build and device check in step 1. |

## Presentation order

Show **4 → Morse chart**, encode a short message, play it, decode the saved
WAV, then transmit live between laptops. Finish with the failed-decode test.
If the room is noisy, use `demo.wav` from step 2 to demonstrate file decoding.
