# FTDX10 Spectral DNR by W3URL

Modified firmware for the **Yaesu FTDX10** that adds a second, selectable noise reduction filter to the radio for SSB only. You load the files from an SD card, and a new **DNR TYPE** item appears in the RX DSP menu. Version 2 also adds a **DNR LEVEL** button to the FUNC screen, so the function knob can adjust the DNR level from the main screen. Version 3 combines all of that with [**SQ9PD's Mod V4**](https://sq9pd.pl/ftdx10).

Choose **YAESU** and DNR works as it always has. Choose **SPECTRAL** and in SSB the DNR level control runs a spectral noise reduction filter instead.

See https://www.youtube.com/watch?v=QBL0zus-zoU to see the filter being used.

**[Open the browser patcher](https://fett2.github.io/ftdx10-spectral-dnr/)** to make the files from your own copy of Yaesu's firmware. Read [how to update your firmware](#how-to-update-your-firmware) first.

> [!WARNING]
> This is unofficial firmware. It is not made, approved or supported by Yaesu. It has been tested on **one radio**, starting from **one Yaesu firmware release** (see [Tested starting firmware](#tested-starting-firmware)). A failed update could leave the radio not working. Use it at your own risk.

| DNR TYPE set to SPECTRAL | DNR TYPE set to YAESU |
|---|---|
| ![RX DSP menu with DNR TYPE set to SPECTRAL](images/rx-dsp-dnr-type-spectral.jpg) | ![RX DSP menu with DNR TYPE set to YAESU](images/rx-dsp-dnr-type-yaesu.jpg) |

**New in version 2: DNR LEVEL on the FUNC screen**

![FUNC screen with the DNR LEVEL button to the right of DECODE](images/func-screen-dnr-level.jpg)

## New in version 3: combined with SQ9PD's Mod V4

Version 3 is version 2 joined with **Mod V4 for the FTDX10 by SQ9PD**, released with SQ9PD's approval. **Most of what it adds to Yaesu's firmware is SQ9PD's work.** Visit **[SQ9PD's FTDX10 page](https://sq9pd.pl/ftdx10)** for more about it.

| Whose work | What it is |
|---|---|
| **SQ9PD** | 1:1 waterfall, SWR SCAN, Ghost Meter, editable button row, auto level, progressive tuning, manual tuner, transmit filter option, extra menu items, and saving those settings with MENU SAVE |
| **This project** | The SPECTRAL noise reduction filter, DNR TYPE, DNR LEVEL, and joining the two sets of changes |

Any change to Yaesu's MAIN or DISPLAY that isn't in this project's row is SQ9PD's.

> [!WARNING]
> **Version 3 is new and hasn't been fully tested.** It has been loaded and has started on **one radio**. It also needs its modified DISPLAY file, which is [the riskiest file to load](#5-load-display-optional). If you don't want that risk, use version 2 without DISPLAY.

Version 3 was put together by this project, so please report problems with it [here](https://github.com/Fett2/ftdx10-spectral-dnr/issues), not to SQ9PD.

## About the project

This project began with a question: could the kind of spectral noise reduction used in PC-based SDR software run inside the FTDX10, in the radio's own DSP? It can.

The filter splits received audio into narrow frequency bands many times a second. It keeps a running estimate of the noise in each band, works out how likely each band is to contain speech, and turns down the bands that are mostly noise. The aim is to lower the hiss behind and between voices while leaving the speech in place.

Thetis and AetherSDR users may know this family of filter as "NR2". The menu calls it **SPECTRAL** because that describes how it works.

Yaesu's own DNR is still there, and you can switch between the two whenever you like.

## What is changed

| Part | Yaesu version | Version 2 | Change |
|---|---|---|---|
| MAIN | V01-15 | **V01-54** | Adds the DNR TYPE menu item, saves the choice and passes it to the DSP. New in version 2: DNR LEVEL as a choice for the function knob |
| DSP | V01-20 | **V01-52** | Adds the spectral filter and the switch between the two filters |
| DISPLAY (optional) | V01-06 | V01-06, **modified** | New in version 2: draws the DNR LEVEL button on the FUNC screen |
| SDR | V01-00 | V01-00 | Not changed |
| AF | V01-00 | V01-00 | Not changed |

Version 3 uses the same DSP file. Its MAIN (**V01-64**) and DISPLAY (**V01-06, modified**) also contain [SQ9PD's changes](#new-in-version-3-combined-with-sq9pds-mod-v4).

- **The spectral filter runs in SSB only.** CW, AM and all other modes always use Yaesu's DNR, whatever DNR TYPE says.
- **All 15 DNR levels work with either filter.** With SPECTRAL, 1 is the lightest and 15 the strongest.
- **The choice is saved** when you turn the radio off.
- **Transmit is not intended to change.** The filter works on receive audio.

The higher version numbers only identify these files. They are not newer Yaesu releases.

> [!NOTE]
> The modified DISPLAY file still reports itself as **V01-06**, the same as Yaesu's, and has the same file name. SOFT VERSION can't tell you which one is loaded. Only the [SHA-256](#2-make-and-check-the-files) tells the two files apart.

### Versions of this project

| Version | MAIN | DSP | DISPLAY |
|---|---|---|---|
| 3, with SQ9PD's Mod V4 | V01-64 | V01-52 | Modified V01-06 (required, and different from version 2's) |
| 2 | V01-54 | V01-52 | Modified V01-06 (optional) |
| 1 | V01-53 | V01-52 | Yaesu's V01-06 |

## Tested starting firmware

This has **only** been tested on a radio that was running this Yaesu release:

**`FTDX10_Firmware_update_202402.zip`**, the FTDX10 update Yaesu released on February 29, 2024.

Before any changes, **SOFT VERSION** on that radio showed:

| MAIN | DISPLAY | DSP | SDR | AF |
|---|---|---|---|---|
| **V01-15** | **V01-06** | **V01-20** | **V01-00** | **V01-00** |

To check yours, press **[FUNC]**, then touch **[EXTENSION SETTING]** > **[SOFT VERSION]**. If any of the five differ, don't load these files. If your radio is on older firmware, update it with Yaesu's release first. If Yaesu has since released something newer, these files have not been tested with it.

### What has been tested

**Version 3:** all three files were loaded in one update on one radio, which was running version 2. The radio started, SOFT VERSION showed the right versions, and the FUNC screen's fourth row was right. **The rest of its testing isn't finished.** Loading it on a radio that already runs SQ9PD's own Mod V4 has not been tested.

**Versions 1 and 2:**

| Test | Result |
|---|---|
| SSB, CW and AM receive with both settings | Works as described |
| DNR TYPE after turning the radio off and on | Kept |
| DNR LEVEL on the function knob, 1 to 15, in SSB | Works, and the button shows the same level |
| DNR LEVEL still selected after turning the radio off and on | Kept |
| Main screen, scope and touch keys with the modified DISPLAY | Same as before |
| SSB transmit, 5 W into a dummy load | Normal |
| On-air SSB contact | One, on an earlier build of the DSP file, with no audio problems reported |
| Loading Yaesu's MAIN V01-15 again from the normal menu | Works |
| Loading Yaesu's DISPLAY file again after the modified one | **Not tested** |
| Recovering from a failed DISPLAY update | **Not tested** |
| CW transmit | **Not tested** |
| FM and data modes | **Not tested** |
| Reloading Yaesu's DSP file from the [hidden recovery screen](#hidden-firmware-recovery-screen), on a radio that was working | Works |
| Recovering a radio that won't start, by any method | **Not tested** |

## How to use it

1. Press **[FUNC]**, then touch **[OPERATION SETTING]** > **[RX DSP]**.
2. Select **DNR TYPE**, the fifth item, and turn the knob to choose **YAESU** or **SPECTRAL**.
3. Go back to the main screen, choose an SSB mode, turn **DNR** on and set the level from 1 to 15.

To adjust the level with the function knob (versions 2 and 3):

1. Press **[FUNC]** and touch **DNR LEVEL**, to the right of DECODE. In version 3 it is at the end of the fourth row, after SWR SCAN, MESSAGE, RECORD, PLAY and DECODE. The box at the top right changes to DNR LEVEL. If you didn't load the modified DISPLAY file, the button is invisible, but touching the empty spot to the right of DECODE does the same thing.
2. On the main screen, turn the function knob to set the level from 1 to 15.

DNR LEVEL stays selected when you turn the radio off. It works with both YAESU and SPECTRAL. **It doesn't turn DNR on or off.** The button shows the level even while DNR is off, and changing the level then makes no difference to the sound.

Tips:

- Start around the middle and work up. Levels 10 - 13 are about the sweet spot to my ear for best reduction of noise without too much sacrifice of voice.
- You may hear a very short mute when the spectral filter switches on, and a brief burst of hiss while it learns the noise on the band.
- For Yaesu's normal behavior, set DNR TYPE to **YAESU**. To take both filters out, turn DNR off.
- **MENU SAVE includes DNR TYPE.** A card saved on Yaesu's or SQ9PD's firmware will normally set it back to YAESU, so check it after a MENU LOAD or a reset.

## How to update your firmware

**I only tested updating the version 1 and version 2 files one at a time, and I would be extra cautious and do them one at a time.**

**Version 3 is different: load its files together**, as described in [Load version 3](#load-version-3). Updating MAIN, DISPLAY and DSP together in one go has worked on one FTDX10, with the version 3 files. Doing it with the version 2 files is untested, so do that at your own risk.

For versions 1 and 2, load MAIN first, then DSP, then DISPLAY if you want it. DNR TYPE only has an effect once both MAIN and DSP are loaded.

**Coming from version 1 or 2?** The DSP file is the same in all three versions, so you don't need to load it again.

### 1. Get ready

- Confirm that SOFT VERSION matches [the table above](#tested-starting-firmware). If you already have version 1, it should show MAIN V01-53 and DSP V01-52 instead. If you already have version 2, it should show MAIN V01-54 and DSP V01-52.
- Download Yaesu's `FTDX10_Firmware_update_202402.zip` from the FTDX10 page on [Yaesu's website](https://www.yaesu.com) and keep it. It is your way back.
- Just like doing a normal firmware update use an SD card you've already formatted in the FTDX10, which should create a folder named `FTDX10` on it.
- As an extra precaution, back up your radio to the card with **[FUNC]** > **[EXTENSION SETTING]** > **[SD CARD]** > **MENU SAVE**, then **MEM LIST SAVE**. Copy the card to your computer.
- Just like any firmware update, if the radio turns off during the firmware update you risk bricking your radio. Use a steady 13.8 V supply or battery, unplug the USB/CAT cable, and turn DNR off.

> [!NOTE]
> Yaesu's update manual says to do an **ALL RESET** after every firmware update, which erases your memories and menu settings. The test radio was used without that step. Make the backups either way.

### 2. Make and check the files

The [**browser patcher**](https://fett2.github.io/ftdx10-spectral-dnr/) makes the modified files from your own copy of Yaesu's firmware. It runs entirely in your browser, and your files are never uploaded.

1. Unzip Yaesu's `FTDX10_Firmware_update_202402.zip` on your computer.
2. Open the [patcher](https://fett2.github.io/ftdx10-spectral-dnr/) and choose version 3, 2 or 1. It opens on version 2.
3. Add Yaesu's `FTDX10_MAIN_V0115.SFL` and `FTDX10_IFDSP_V0120.SFL`. Version 3 also needs `FTDX10_DISPLAY_V0106.SFL`. In version 2 it's optional, and makes the DNR LEVEL button visible. Read [the DISPLAY warning](#5-load-display-optional) first.
4. Press **Patch and check**. The patcher accepts only those exact Yaesu files, and offers a download only if every finished file has the expected SHA-256.
5. Press **Download ZIP** and unzip it. Each file is in its own folder. Don't rename them, because the radio finds updates by file name.

> [!NOTE]
> **Downloaded a ZIP up to December 26, 2026?** Those files are correct, but the radio may show **(No such file)** for them, because the ZIP didn't set the Archive attribute the radio looks for. You don't need to make them again. Copy the file to the card, then open Command Prompt in Windows and run this, with your card's drive letter instead of `X`:
>
> ```
> attrib +A "X:\FTDX10\*.SFL"
> ```

The patcher has been tested in Chromium and Firefox, but not in Safari. The [Releases](https://github.com/Fett2/ftdx10-spectral-dnr/releases) page has the notes and SHA-256 values for each version, but no firmware files.

The version 3 files have these SHA-256 values:

| File | SHA-256 |
|---|---|
| `FTDX10_MAIN_V0164.SFL` | `920971633fde1ffcf3be5b878d1f5138baf742791ba60b1b84c69440d0250da2` |
| `FTDX10_DISPLAY_V0106.SFL` (modified, version 3) | `d63527968b4fb282e4fc115cca0cdfaeaf51178dcf1b0d0b7a5ae7c622932fc2` |
| `FTDX10_IFDSP_V0152.SFL` | `278f89d9af28a0ee97d175987a44bddac8246054a9fefa3ee4d346035ce142ef` |

The version 2 files have these SHA-256 values:

| File | SHA-256 |
|---|---|
| `FTDX10_MAIN_V0154.SFL` | `1de00a675af9fbf00f7b563825af3a519f7b4bdb35438d1b19807f267556b1c2` |
| `FTDX10_IFDSP_V0152.SFL` | `278f89d9af28a0ee97d175987a44bddac8246054a9fefa3ee4d346035ce142ef` |
| `FTDX10_DISPLAY_V0106.SFL` (modified, optional) | `85b1a5e8fc5afebca7122eb976370b55fe466a567f00b771230ce4349e5597ec` |

The patcher has already checked them. To check them again in Windows PowerShell, from the unzipped folder:

```powershell
Get-ChildItem -Recurse -Filter *.SFL | Get-FileHash
```

Capital or small letters don't matter. If a value differs in any other way, don't use the file. Make it again.

Keep the modified DISPLAY files and Yaesu's own in separate folders, because their names are identical.

### 3. Load MAIN

Steps 3 to 5 are for versions 1 and 2. For version 3, go to [Load version 3](#load-version-3).

1. Remove any `.SFL` files from the card's `FTDX10` folder. Copy in **only** `FTDX10_MAIN_V0154.SFL`, directly inside `FTDX10` and not in one of its subfolders.
2. With the radio off, insert the card. Turn the radio on.
3. Press **[FUNC]**, then touch **[EXTENSION SETTING]** > **[SD CARD]**, and **[DONE]** beside **FIRMWARE UPDATE**.
4. Check that MAIN says **V01-54 Ready** and the other lines say **(No such file)**. If not, touch **[CANCEL]** and stop.
5. With only MAIN ticked, touch **[UPDATE]**, then **[OK]**.
6. **Don't turn off the power, remove the card or touch the controls.** The radio restarts by itself when it finishes.
7. Check that SOFT VERSION shows **MAIN V01-54** and that the radio works normally.

### 4. Load DSP

Turn the radio off and repeat step 3 with **only** `FTDX10_IFDSP_V0152.SFL` on the card. This time the DSP line should say **V01-52 Ready**.

### 5. Load DISPLAY (optional)

> [!WARNING]
> **This is the riskiest file to load, and you can skip it.** Without it, everything works except that the DNR LEVEL button is invisible. DISPLAY draws the screen and also loads all the other firmware, so if its update fails there may be no screen left to recover from. There is no tested way back from that without opening the radio. An interrupted update of Yaesu's own DISPLAY file carries the same risk.

Check the other files are working first. Then turn the radio off and repeat step 3 with **only** the modified `FTDX10_DISPLAY_V0106.SFL` on the card. The DISPLAY line should say **V01-06 Ready**.

### Load version 3

> [!WARNING]
> Version 3 can't be used without its DISPLAY file, so [the DISPLAY warning above](#5-load-display-optional) applies. SQ9PD's changes to DISPLAY are much larger than version 2's and include program code.

1. Remove any `.SFL` files from the card's `FTDX10` folder. Copy in `FTDX10_MAIN_V0164.SFL` and the version 3 `FTDX10_DISPLAY_V0106.SFL`. Also copy `FTDX10_IFDSP_V0152.SFL`, unless SOFT VERSION already shows DSP V01-52. Put them directly inside `FTDX10`.
2. With the radio off, insert the card. Turn the radio on.
3. Press **[FUNC]**, then touch **[EXTENSION SETTING]** > **[SD CARD]**, and **[DONE]** beside **FIRMWARE UPDATE**.
4. Check that MAIN says **V01-64 Ready**, DISPLAY says **V01-06 Ready**, and DSP says **V01-52 Ready** if you copied it. If not, touch **[CANCEL]** and stop.
5. **Tick every file you copied.** DISPLAY may not be ticked by itself, because its version number hasn't changed. With only MAIN or only DISPLAY loaded, some buttons have no label.
6. Touch **[UPDATE]**, then **[OK]**. **Don't turn off the power, remove the card or touch the controls** until the radio restarts by itself.
7. SOFT VERSION should show **MAIN V01-64, DISPLAY V01-06, DSP V01-52**, and the FUNC screen's fourth row should read DNF, SWR SCAN, MESSAGE, RECORD, PLAY, DECODE, DNR LEVEL.

### 6. Check the result

- SOFT VERSION shows **MAIN V01-54** (V01-64 for version 3), **DISPLAY V01-06, DSP V01-52, SDR V01-00, AF V01-00**.
- **DNR TYPE** is in the RX DSP menu and changes between YAESU and SPECTRAL.
- With DNR LEVEL selected on the FUNC screen, the function knob changes the level from 1 to 15.
- If you loaded DISPLAY, the FUNC screen shows **DNR LEVEL** with the current level under it, and the other screens look as before.
- Receive audio is normal with DNR off.
- Before going on the air, transmit at low power into a dummy load and check that power, ALC and the return to receive are normal.

## Going back to Yaesu's firmware

First choose another function, such as **PEAK**, on the FUNC screen. If you forget, the function knob does nothing on the older MAIN until you choose a function.

Then use the same steps with Yaesu's own files from `FTDX10_Firmware_update_202402.zip`, one at a time:

- `FTDX10_IFDSP_V0120.SFL` for the DSP
- `FTDX10_MAIN_V0115.SFL` for MAIN
- `FTDX10_DISPLAY_V0106.SFL` for DISPLAY, only if you loaded the modified one. Yaesu's file has the SHA-256 `6692d93e285705bc4d4c32c6f0ab75104b0fa0cc91cde3f818696160f8c68222`. Loading it carries the same risk as any DISPLAY update

**From version 3**, going back has not been tested on a radio. MAIN and DISPLAY belong together, so put both of Yaesu's files on the card, and tick both in one update. Some buttons have no label or don't work if only one is changed.

The update screen accepts an older version. SOFT VERSION should then show the original five versions.

## If something goes wrong

| What you see | What to do |
|---|---|
| **(Broken file)** | Don't update. Make the file again and check its SHA-256 |
| **(No such file)** for the file you copied | Check its name, and that it is directly inside the `FTDX10` folder. If both are right, [set its Archive attribute](#2-make-and-check-the-files) |
| **UPDATE ERROR** | Touch the button on the screen. Turn the radio off, disconnect 13.8 V for a minute, then try once more |
| Odd audio with SPECTRAL | Set DNR TYPE to YAESU or turn DNR off, then go back to Yaesu's DSP file |
| Blank or garbled screen after a DISPLAY update | Stop and contact Yaesu service. Neither recovery screen can be relied on, because DISPLAY is what draws them |
| **INSERT FIRMWARE SD CARD** and the radio goes no further | See [which recovery screen to use](#which-recovery-screen-to-use) |
| The radio won't start normally, or starts with no audio and the menus don't open, after a MAIN or DSP update | Use the [hidden recovery screen](#hidden-firmware-recovery-screen) |

If it fails twice, stop and contact Yaesu service rather than trying other files.

## Hidden firmware recovery screen

The FTDX10 has a firmware update screen that Yaesu's update manual doesn't mention. You open it by holding three buttons while turning the radio on, so you don't need to get into the menus. It can load all five firmware files: MAIN, DISPLAY, DSP, SDR and AF.

It is most useful if the DSP firmware isn't starting. The radio normally waits for the DSP before it finishes starting up, and this screen skips that wait.

> [!IMPORTANT]
> On the test radio, this screen opened and reloaded Yaesu's DSP file successfully, but **the radio was working normally at the time**. It has not been tried on a radio that won't start. It may also need working MAIN firmware to notice the buttons, so don't count on it after a failed MAIN update.
>
> **It is not a way back from a failed DISPLAY update.** DISPLAY draws this screen and does the loading, so if DISPLAY isn't working, this screen probably won't be either.

### How to open it

1. On a computer, remove every `.SFL` file from the card's `FTDX10` folder. Copy in **only** Yaesu's original file for the part you need to recover:
   - DSP: `FTDX10_IFDSP_V0120.SFL`
   - MAIN: `FTDX10_MAIN_V0115.SFL`
2. Turn the radio off and insert the card.
3. Hold **[NOTCH]**, **[CONT/APF]** and **[ZIN/SPOT]** together. While holding all three, turn the radio on.
4. Keep holding until the **YAESU FTDX10 FIRMWARE UPDATE** screen appears.
5. Check the list. Your file should say **Ready**, for example **DSP : V01-20 Ready**, and the other four should say **(No such file)**. If not, turn the radio off and check the card.
6. Touch **[UPDATE]**. **It starts at once.** Unlike the normal menu, there is no [OK] step.
7. Don't turn off the power, remove the card or touch the controls until the radio restarts by itself. The DSP file takes about a minute or less. MAIN may take longer.
8. Check SOFT VERSION and receive audio.

If you see **INSERT "LATEST VERSION" FIRMWARE SD CARD**, you have the right screen but the radio hasn't found a card. Turn the radio off, insert the card and start again.

If the screen doesn't open, turn the radio off and try again, making sure all three buttons are held **before** you press the power button.

### Which recovery screen to use

There is a second, different screen that says **INSERT FIRMWARE SD CARD**. It appears by itself, about 5 seconds after power-on, when the radio can't finish starting. **It only updates MAIN**, but it can also appear when the DSP is the part that isn't starting.

| Which file were you updating? | What to do |
|---|---|
| **DSP** | Ignore the INSERT FIRMWARE SD CARD screen, because it can't load a DSP file. Turn the radio off and use the three-button screen with Yaesu's `FTDX10_IFDSP_V0120.SFL` |
| **DISPLAY** | Neither screen can be relied on, because DISPLAY runs both of them. Contact Yaesu service |
| **MAIN** | Turn the radio off, insert a card with only Yaesu's `FTDX10_MAIN_V0115.SFL`, turn it on and follow the INSERT FIRMWARE SD CARD screen. If that screen doesn't appear, try the three-button screen |

If the update fails twice, stop and contact Yaesu service.

## Source code for the spectral filter

The filter's own source code is in [`spectral-filter-source`](spectral-filter-source). It is licensed under the GNU General Public License, version 3 or later. It contains no Yaesu code. The folder also has the build script and [instructions](spectral-filter-source/BUILD.md) for rebuilding the modified DSP file from Yaesu's original with TI's compiler. The licence in that folder covers the filter source only, not Yaesu's firmware or the finished firmware files.

The browser patcher is in [`docs`](docs), under the same licence. Its patch data holds this project's changes, including the compiled filter and parts of Texas Instruments' runtime library. For version 3 it also holds SQ9PD's changes, which the GNU licence doesn't cover. It doesn't contain a Yaesu firmware file.

## Credits and legal

- **SQ9PD** made **Mod V4 for the FTDX10**, which version 3 is built on: **[sq9pd.pl/ftdx10](https://sq9pd.pl/ftdx10)**. Everything in version 3 that isn't Yaesu's original firmware or [this project's own part](#new-in-version-3-combined-with-sq9pds-mod-v4) is SQ9PD's work. It remains SQ9PD's, and is included with SQ9PD's approval. The GNU licence here doesn't cover it.

- The spectral filter is a port of the SpectralNR engine from **AetherSDR**, which is derived from **WDSP** by **Warren Pratt, NR0V**. Those sources are licensed under the GNU General Public License (AetherSDR: version 3 or later; WDSP: version 2 or later). A desktop version using the same engine is in [ssb-noise-filter](https://github.com/Fett2/ssb-noise-filter).
- The original FTDX10 firmware is copyright **Yaesu Musen Co., Ltd.** This repository doesn't offer firmware files for download. The files you make with the patcher contain Yaesu's firmware with the changes described here. Yaesu's terms prohibit modifying or redistributing it.
- Yaesu and FTDX10 are names belonging to their owner. This project is not affiliated with Yaesu.
- There is no warranty of any kind.
