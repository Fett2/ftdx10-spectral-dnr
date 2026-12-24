# FTDX10 Spectral DNR

Modified firmware for the **Yaesu FTDX10** that adds a second, selectable noise reduction filter to the radio itself. No external box, no PC and no hardware changes: you load two files from an SD card, and a new **DNR TYPE** item appears in the RX DSP menu.

Choose **YAESU** and DNR works as it always has. Choose **SPECTRAL** and, in SSB, the DNR level control runs a spectral noise reduction filter instead.

> [!WARNING]
> This is unofficial firmware. It is not made, approved or supported by Yaesu. It has been tested on **one radio**, starting from **one Yaesu firmware release** (see [Tested starting firmware](#tested-starting-firmware)). A failed update could leave the radio not working. Use it at your own risk.

| DNR TYPE set to SPECTRAL | DNR TYPE set to YAESU |
|---|---|
| ![RX DSP menu with DNR TYPE set to SPECTRAL](images/rx-dsp-dnr-type-spectral.jpg) | ![RX DSP menu with DNR TYPE set to YAESU](images/rx-dsp-dnr-type-yaesu.jpg) |

## About the project

This project began with a question: could the kind of spectral noise reduction used in PC-based SDR software run inside the FTDX10, in the radio's own DSP? It can.

The filter splits received audio into narrow frequency bands many times a second. It keeps a running estimate of the noise in each band, works out how likely each band is to contain speech, and turns down the bands that are mostly noise. The aim is to lower the hiss behind and between voices while leaving the speech in place.

Thetis and AetherSDR users may know this family of filter as "NR2". The menu calls it **SPECTRAL** because that describes how it works.

Yaesu's own DNR is still there, and you can switch between the two whenever you like.

## What is changed

| Part | Yaesu version | This release | Change |
|---|---|---|---|
| MAIN | V01-15 | **V01-53** | Adds the DNR TYPE menu item, saves the choice and passes it to the DSP |
| DSP | V01-20 | **V01-52** | Adds the spectral filter and the switch between the two filters |
| DISPLAY | V01-06 | V01-06 | Not changed |
| SDR | V01-00 | V01-00 | Not changed |
| AF | V01-00 | V01-00 | Not changed |

- **The spectral filter runs in SSB only.** CW, AM and all other modes always use Yaesu's DNR, whatever DNR TYPE says.
- **All 15 DNR levels work with either filter.** With SPECTRAL, 1 is the lightest and 15 the strongest.
- **The choice is saved** when you turn the radio off.
- **Transmit is not intended to change.** The filter works on receive audio.

The higher version numbers only identify these files. They are not newer Yaesu releases.

## Tested starting firmware

This has **only** been tested on a radio that was running this Yaesu release:

**`FTDX10_Firmware_update_202402.zip`**, the FTDX10 update Yaesu released on February 29, 2024.

Before any changes, **SOFT VERSION** on that radio showed:

| MAIN | DISPLAY | DSP | SDR | AF |
|---|---|---|---|---|
| **V01-15** | **V01-06** | **V01-20** | **V01-00** | **V01-00** |

To check yours, press **[FUNC]**, then touch **[EXTENSION SETTING]** > **[SOFT VERSION]**. If any of the five differ, don't load these files. If your radio is on older firmware, update it with Yaesu's release first. If Yaesu has since released something newer, these files have not been tested with it.

### What has been tested

| Test | Result |
|---|---|
| SSB, CW and AM receive with both settings | Works as described |
| DNR TYPE after turning the radio off and on | Kept |
| SSB transmit, 5 W into a dummy load | Normal |
| On-air SSB contact | One, on an earlier build of the DSP file, with no audio problems reported |
| Loading Yaesu's MAIN V01-15 again from the normal menu | Works |
| CW transmit | **Not tested** |
| FM and data modes | **Not tested** |
| Reloading Yaesu's DSP file from the [hidden recovery screen](#hidden-firmware-recovery-screen), on a radio that was working | Works |
| Recovering a radio that won't start, by any method | **Not tested** |

## How to use it

1. Press **[FUNC]**, then touch **[OPERATION SETTING]** > **[RX DSP]**.
2. Select **DNR TYPE**, the fifth item, and turn the knob to choose **YAESU** or **SPECTRAL**.
3. Go back to the main screen, choose an SSB mode, turn **DNR** on and set the level from 1 to 15.

Tips:

- Start around the middle and work up. Levels 10 - 13 are about the sweet spot to my ear for best reduction of noise without too much sacrifice of voice.
- You may hear a very short mute when the spectral filter switches on, and a brief burst of hiss while it learns the noise on the band.
- For Yaesu's normal behavior, set DNR TYPE to **YAESU**. To take both filters out, turn DNR off.
- **MENU SAVE does not include DNR TYPE.** After a MENU LOAD or a reset, check it and set it again if needed.

## How to update your firmware

**I only tested updating them one at a time, and I would be extra cautious and do them one at a time. Doing both at the same time may work, but it was untested do so at your own risk!** 

You load two files,  MAIN first, then DSP. The new menu item only has an effect once both are loaded.

### 1. Get ready

- Confirm that SOFT VERSION matches [the table above](#tested-starting-firmware).
- Download Yaesu's `FTDX10_Firmware_update_202402.zip` from the FTDX10 page on [Yaesu's website](https://www.yaesu.com) and keep it. It is your way back.
- Just like doing a normal firmware update use an SD card you've already formatted in the FTDX10, which should create a folder named `FTDX10` on it.
- As an extra precaution, back up your radio to the card with **[FUNC]** > **[EXTENSION SETTING]** > **[SD CARD]** > **MENU SAVE**, then **MEM LIST SAVE**. Copy the card to your computer.
- Just like any firmware update, if the radio turns off during the firmware update you risk bricking your radio.Use a steady 13.8 V supply or battery, unplug the USB/CAT cable, and turn DNR off.

> [!NOTE]
> Yaesu's update manual says to do an **ALL RESET** after every firmware update, which erases your memories and menu settings. The test radio was used without that step. Make the backups either way.

### 2. Download and check the files

From this repository's **Releases** page, download the two `.SFL` files from Version 1. Don't rename them, because the radio finds updates by file name.

| File | SHA-256 |
|---|---|
| `FTDX10_MAIN_V0153.SFL` | `b45f532d0a6ea282d3b298653d506b936c98eedc6faa25291c34903fb5a31ee6` |
| `FTDX10_IFDSP_V0152.SFL` | `278f89d9af28a0ee97d175987a44bddac8246054a9fefa3ee4d346035ce142ef` |

To check them in Windows PowerShell:

```powershell
Get-FileHash .\FTDX10_MAIN_V0153.SFL, .\FTDX10_IFDSP_V0152.SFL
```

Capital or small letters don't matter. If a value differs in any other way, don't use the file. Download it again.

### 3. Load MAIN

1. Remove any `.SFL` files from the card's `FTDX10` folder. Copy in **only** `FTDX10_MAIN_V0153.SFL`, directly inside `FTDX10` and not in one of its subfolders.
2. With the radio off, insert the card. Turn the radio on.
3. Press **[FUNC]**, then touch **[EXTENSION SETTING]** > **[SD CARD]**, and **[DONE]** beside **FIRMWARE UPDATE**.
4. Check that MAIN says **V01-53 Ready** and the other lines say **(No such file)**. If not, touch **[CANCEL]** and stop.
5. With only MAIN ticked, touch **[UPDATE]**, then **[OK]**.
6. **Don't turn off the power, remove the card or touch the controls.** The radio restarts by itself when it finishes.
7. Check that SOFT VERSION shows **MAIN V01-53** and that the radio works normally.

### 4. Load DSP

Turn the radio off and repeat step 3 with **only** `FTDX10_IFDSP_V0152.SFL` on the card. This time the DSP line should say **V01-52 Ready**.

### 5. Check the result

- SOFT VERSION shows **MAIN V01-53, DISPLAY V01-06, DSP V01-52, SDR V01-00, AF V01-00**.
- **DNR TYPE** is in the RX DSP menu and changes between YAESU and SPECTRAL.
- Receive audio is normal with DNR off.
- Before going on the air, transmit at low power into a dummy load and check that power, ALC and the return to receive are normal.

## Going back to Yaesu's firmware

Use the same steps with Yaesu's own files from `FTDX10_Firmware_update_202402.zip`, one at a time:

- `FTDX10_IFDSP_V0120.SFL` for the DSP
- `FTDX10_MAIN_V0115.SFL` for MAIN

The update screen accepts an older version. SOFT VERSION should then show the original five versions.

## If something goes wrong

| What you see | What to do |
|---|---|
| **(Broken file)** | Don't update. Download the file again and check its SHA-256 |
| **(No such file)** for the file you copied | Check its name, and that it is directly inside the `FTDX10` folder |
| **UPDATE ERROR** | Touch the button on the screen. Turn the radio off, disconnect 13.8 V for a minute, then try once more |
| Odd audio with SPECTRAL | Set DNR TYPE to YAESU or turn DNR off, then go back to Yaesu's DSP file |
| **INSERT FIRMWARE SD CARD** and the radio goes no further | See [which recovery screen to use](#which-recovery-screen-to-use) |
| The radio won't start normally, or starts with no audio and the menus don't open | Use the [hidden recovery screen](#hidden-firmware-recovery-screen) |

If it fails twice, stop and contact Yaesu service rather than trying other files.

## Hidden firmware recovery screen

The FTDX10 has a firmware update screen that Yaesu's update manual doesn't mention. You open it by holding three buttons while turning the radio on, so you don't need to get into the menus. It can load all five firmware files: MAIN, DISPLAY, DSP, SDR and AF.

It is most useful if the DSP firmware isn't starting. The radio normally waits for the DSP before it finishes starting up, and this screen skips that wait.

> [!IMPORTANT]
> On the test radio, this screen opened and reloaded Yaesu's DSP file successfully, but **the radio was working normally at the time**. It has not been tried on a radio that won't start. It may also need working MAIN firmware to notice the buttons, so don't count on it after a failed MAIN update.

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
| **MAIN** | Turn the radio off, insert a card with only Yaesu's `FTDX10_MAIN_V0115.SFL`, turn it on and follow the INSERT FIRMWARE SD CARD screen. If that screen doesn't appear, try the three-button screen |

If the update fails twice, stop and contact Yaesu service.

## Credits and legal

- The spectral filter is a port of the SpectralNR engine from **AetherSDR**, which is derived from **WDSP** by **Warren Pratt, NR0V**. Those sources are licensed under the GNU General Public License (AetherSDR: version 3 or later; WDSP: version 2 or later). A desktop version using the same engine is in [ssb-noise-filter](https://github.com/Fett2/ssb-noise-filter).
- The original FTDX10 firmware is copyright **Yaesu Musen Co., Ltd.** The release files contain that firmware with the changes described here. Yaesu's terms prohibit modifying or redistributing it.
- Yaesu and FTDX10 are names belonging to their owner. This project is not affiliated with Yaesu.
- There is no warranty of any kind.
