# CTRL MANAGER

![CTRL Manager](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/banner.png)

**MPC App documentation**

*User Manual | Version 2.4.0*

CTRL Manager is an MPC App that lets you manage your CTRL plugin collection directly on your MPC, without using a computer. It opens from the MPC main menu, over your open project, so it does not need a plugin track.

- **PLUGINS:** Install, update, and remove CTRL plugins, including beta versions.
- **PRESETS:** Browse, preview, download, upload, and delete presets.
- **WAVETABLES:** Organize CTRL Giant's custom wavetables by dragging them.
- **CREATOR:** Draw your own wavetables, or make them from a sound.
- **SCREEN:** See and control your MPC from a web browser.
- **UTILITY:** Update the App, choose your drives, and set one skin for every CTRL plugin.

CTRL Manager needs **MPC OS 3.11** or later. One download works on both Gen 1 and Gen 2.

[Download the MPC App (Gen 1 and Gen 2)](https://tonyalonso.tech/wiki/plugins/download/CTRL-Manager-Tile-2.4.0.zip)

CTRL Manager version history:

- **2.4.0:** New SCREEN page: see and control your MPC from a web browser. The PLUGINS page adds CTRL Library, an MPC App that replaces the CTRL Deck plugin. The old CTRL Manager plugin can be removed from the PLUGINS page. The version number now matches CTRL Manager (Desktop).
- **1.1.0:** CTRL Manager becomes an MPC App, opened from the MPC main menu. Most plugins now install without restarting the MPC. New CREATOR page, drag and drop wavetables, a new PRESETS page, and a waveform editor for upload previews. The App replaces the CTRL Manager plugin.

---

## Installation

Install the App with CTRL Manager (Desktop) or Plugin Manager, or copy its folder to your MPC yourself. Once CTRL Manager is installed, it installs and updates your other CTRL plugins, and it updates itself.

> The App needs **MPC OS 3.11** or later. In Menu → Preferences → Enhancements, turn on **Enable Enhancements**, **External Plugin Support** and **Launchers**. Step-by-step setup instructions are also on the [Beta Info](https://tonyalonso.tech/wiki/plugins/Beta-Test-Tips.html) page.

### Option 1: Install with CTRL Manager (Desktop)

1. [Connect CTRL Manager (Desktop) to your MPC](https://tonyalonso.tech/wiki/plugins/CTRL-Manager-Desktop.html#connecting).
2. Open the **PLUGINS** tab and click **INSTALL** next to **CTRL Manager App**.
3. Click **APPLY**, then **Apply**.

The MPC does not need to restart. If **CTRL Manager App** is not in the list, update CTRL Manager (Desktop) first.

### Option 2: Install with Plugin Manager

Your MPC must be connected to the internet, and [Plugin Manager](https://open-mpc.github.io/install.html) must be installed on it first.

1. Open **Plugin Manager** on the MPC.
2. Find **CTRL Manager App** and install it. Choose the App, not the **CTRL Manager** plugin, which is no longer updated.

Plugin Manager puts the App in a folder named **ctrl-manager-app** instead of **CTRL Manager**. Keep only one of the two in **Launchers**.

### Option 3: Install Manually

1. Download [**CTRL-Manager-Tile-2.4.0.zip**](https://tonyalonso.tech/wiki/plugins/download/CTRL-Manager-Tile-2.4.0.zip). The same file works on Gen 1 and Gen 2.
2. Extract the ZIP archive. It contains a **Launchers** folder with a **CTRL Manager** folder inside.
3. Connect your MPC to your computer with a USB cable.
4. Put your MPC into **Controller Mode**: Tap the Controller Mode button. If your project has unsaved changes, the MPC asks whether to save them first.
5. Open your file manager and locate the **MPC User** drive.
6. If it does not already exist, create a folder named **Launchers** in the root directory of the drive, beside **VST2 Plugins**. The name must match exactly.
7. Copy the **CTRL Manager** folder into **Launchers**. Copy the folder itself, not just the files inside it.
8. Safely eject the drive from your computer.
9. On your MPC, tap **Standalone** to return to Standalone Mode.

The finished path is **MPC User/Launchers/CTRL Manager/launcher.json**. Do not put the App in **VST2 Plugins**.

> **USB stick or SD card:** you can also put the **Launchers** folder at the top of a USB stick or SD card instead of the internal drive.

### Moving from the CTRL Manager Plugin

The App replaces the CTRL Manager plugin, which is no longer updated. New CTRL plugins and Apps are only offered in the App and in CTRL Manager (Desktop). Version 1.8.0 of the plugin can add the App for you. Your MPC must be connected to the internet.

1. Open the CTRL Manager plugin. If it is older than 1.8.0, update it on its **PLUGINS** page, then open it again.
2. It asks: **Would you like to add the CTRL Manager App to the MPC main menu?**
3. Tap **YES**. When it says the App is added, tap **OK**.
4. Open the App from the MPC main menu. On its **PLUGINS** page, tap **REMOVE** next to **CTRL Manager**, then **APPLY**.

Your presets, wavetables, sign-in and settings are kept, and the App uses them. The plugin is only listed while it is installed.

### Open CTRL Manager

![The CTRL Manager button in the MPC main menu](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appButton.png)

1. Open the MPC main menu.
2. Go to its last page.
3. Tap **CTRL Manager**. It opens over your current project.

If it is not there, check that **Launchers** is on in Menu → Preferences → Enhancements.

### Updating

A yellow dot on the **UTILITY** tab means a new version of the App is out.

![A new version of the App on the Utility page](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appUtilityUpdate.png)

1. Open the **UTILITY** tab. To look for a new version yourself, tap **CHECK**.
2. Tap **UPDATE**. Your project stays open while the update downloads.
3. Tap **REOPEN** to start the new version now. Otherwise, it starts the next time you open the App.

Beta versions of the App are only offered while **BETA** is on in the **PLUGINS** tab.

---

## How the Screen Works

The bar at the top is always there. Tap a tab to open its page.

**Plugins** → **Presets** → **Wavetables** → **Creator** → **Screen** → **Utility**

### Top Bar

- **Tabs:** The purple line shows the open page. CTRL Manager opens on the page you used last.
- **Rotate button** (two arrows): Turns the picture if it does not face you.
- **EXIT:** Closes CTRL Manager and returns to your project. If you have wavetable changes that are not saved, it asks first.

### Buttons, Lists and Menus

- **Buttons** are bright when on or selected, and dimmed when they are off or cannot be used.
- **Lists** scroll when you drag them with your finger.
- **Menus** open on a tap. Tapping outside an open menu closes it.

> **Sound:** CTRL Manager plays previews through your MPC's own output. While one plays, your project is silent. Its sound returns when the preview ends or you stop it.

---

![The Plugins page](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appPlugins.png)

## Plugins

The **PLUGINS** page lets you install, update, and remove CTRL plugins and Apps. Your MPC must be connected to the internet to install or update.

| Control | Function |
|---|---|
| **BETA** | Shows beta versions as well as releases. |
| **REFRESH** | Checks for new versions again. |
| **UPDATE ALL** | Queues every available update. Shown when there are updates. |
| **APPLY** | Makes the queued changes. Shown when something is queued. |
| **INSTALL / UPDATE** | Queues the plugin. The button then reads QUEUED. Tap it again to take it back. |
| **REMOVE** | Queues the plugin to be removed. |
| **Arrows** | Go to the next or previous page of plugins. |

### Installing, Updating and Removing

1. Tap **INSTALL**, **UPDATE** or **REMOVE** next to each plugin you want to change. You can queue plugins on several pages.
2. Tap **APPLY** in the top-right corner.

![Two plugins queued on the Plugins page](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appPluginsQueued.png)

3. Check the list, then tap **INSTALL**.

![The Apply Changes window](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appPluginsApply.png)

The MPC keeps running and your project stays open. The line at the top left shows the progress, then what was installed.

![The Plugins page after installing](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appPluginsDone.png)

A plugin that is new to your MPC may only be listed after the MPC's next restart.

### CTRL Library

**CTRL Library** is an MPC App, not a plugin. It replaces the CTRL Deck plugin, and needs **MPC OS 3.11** or later.

- Install, update and remove it on the **PLUGINS** page, like a plugin. The MPC does not need to restart.
- Open it from the last page of the MPC main menu.
- Close it before you update or remove it. An update keeps its saved settings.

### When a Plugin Is in Use

![The Apply Changes window when the MPC is using a plugin](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appPluginsRestart.png)

If your open project uses a plugin you are changing, the MPC must restart, and the button reads **RESTART MPC**. Restarting closes your project.

- If your project is not saved, tap **CANCEL**, then **EXIT**, and save it first.
- If it is saved, tap **RESTART MPC**. Do not turn off the MPC until it has restarted.

### Beta Plugins

![The Beta button on the Plugins page](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appPluginsBeta.png)

Tap **BETA** to install or update beta versions of CTRL plugins.

Beta releases are provided for testing purposes and may contain bugs or unstable features.

Presets and projects saved with release versions of plugins will open with beta versions. Presets and projects saved with beta versions may not open with older release versions.

If you encounter an issue with a beta plugin, use the form on the [Beta Info](https://tonyalonso.tech/wiki/plugins/Beta-Test-Tips.html) page to report it.

---

![The Presets page showing online presets](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appPresetsOnline.png)

## Presets

The **PRESETS** page lets you browse, preview, download, and delete presets for CTRL plugins.

### Local and Online

![The Presets page showing the presets on the MPC](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appPresetsLocal.png)

- **LOCAL:** The presets on your MPC: the ones you saved, the ones you downloaded, and the ones that came with your plugins.
- **ONLINE:** The presets on the website. Your MPC must be connected to the internet.

Tap **ONLINE** again while it is selected to read the list again, for example after uploading a preset.

### Filtering

![The plugin menu on the Presets page](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appPresetsMenu.png)

| Filter | Options |
|---|---|
| **Plugin menu** | Top left: INSTALLED PLUGINS, ALL PLUGINS, or one CTRL instrument. |
| **TYPE** | ALL, or one sound type. The number shows how many presets there are. Types: Atmosphere, Bass, Bell, Brass, FX, Guitar, Hit, Key, Lead, Organ, Pad, Percussion, Pluck, Strings, Sweep, Synth, Vocal, Wind. |
| **ARTIST** | ALL, or one artist. |
| **EXCLUDE CUSTOM WAVETABLES** | ONLINE only. Hides presets that use wavetables of their own. |

### Preset List

| Control | Function |
|---|---|
| **Column titles** | Tap TITLE, PLUGIN, ARTIST or TYPE to sort the list. Tap again to reverse it. |
| **Play button** | Plays the preset's preview. Tap it again to stop. Presets without a preview have no play button. |
| **Down arrow** | ONLINE: downloads the preset. A check mark means it is already on your MPC. A dash means it cannot be downloaded to this MPC. |
| **Trash can** | LOCAL: deletes the preset. Presets that came with a plugin cannot be deleted. |

![A preset preview playing](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appPresetsPreview.png)

### Downloading

1. Tap **ONLINE**.
2. Tap the down arrow next to a preset, or select the preset and tap **DOWNLOAD**.

![A downloaded preset with its check mark](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appPresetsDownloaded.png)

The plugin must be installed first. The preset's preview is saved with it, so you can play it from **LOCAL** later.

If a CTRL Giant preset uses custom wavetables, they are placed in the next empty slots of your user lists. If there are not enough empty slots, delete some tables on the **WAVETABLES** page first. If CTRL Giant is open, reload your project to see new tables.

### Deleting

![The Delete This Preset window](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appPresetsDelete.png)

In **LOCAL**, tap the trash can next to a preset, then tap **DELETE**. The preset and its preview are deleted for good.

---

![A saved preset selected on the Presets page, with the Upload button](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appUploadButton.png)

## Uploading Presets

You can share the presets you made for CTRL plugins. Save the preset on your MPC first.

1. Open the **PRESETS** tab and tap **LOCAL**.
2. Tap your preset to select it.
3. Tap **UPLOAD** in the bottom-right corner.

**UPLOAD** only appears for your own presets, not for presets you downloaded or that came with a plugin.

If a preset includes custom wavetables, make sure you created them or have permission to distribute them. Using third-party wavetables from commercial products may result in your preset being removed.

### Signing In

![The Sign In button](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appUploadLogin.png)

The first time you upload, you will be prompted to sign in. Tap **SIGN IN**.

![The QR code and sign-in code](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appUploadQrcode.png)

Use your phone's camera app to scan the QR code, then open the link in your phone's browser. You can also open **tonyalonso.tech/link** and enter the code. A code works for 10 minutes.

Log in with your Google account. Sign-in is handled by Google OAuth. Tony Alonso Tech does not store your credentials.

If you have not done so already, you will be prompted to create an account.

![Link Your MPC on the phone](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/presetsLinkmpc.png)

Once you are logged in, you will be prompted to link your MPC. Check that the code matches the one on your MPC, then tap **Allow**.

![The MPC asks you to confirm the sign-in](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appUploadLoggedin.png)

Your MPC will ask you to confirm the sign-in. Tap **YES, THAT'S ME**.

You stay signed in. To sign out, use **SIGN OUT** on the [UTILITY](#utility) page.

### The Upload Form

![The upload form](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appUploadForm.png)

| Field | What to Enter |
|---|---|
| **NAME** | The preset's name. Tap to change it. |
| **TYPE** | The sound type. Needed for instruments, not for effects. |
| **TABLES** | The custom wavetables that are uploaded with the preset. This is filled in for you. |
| **PREVIEW** | Optional. A sound that lets others hear the preset. |
| **I created this preset and agree to share it** | Tap to check the box. You cannot upload without it. |

![Choosing a sound type](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appUploadType.png)

### Adding a Preview

Record or export a sound of your preset, and save it on your MPC in **MPC Documents/CTRL Previews**. It can be a WAV, AIFF, FLAC or MP3 file.

Presets uploaded without a preview will be queued for review. Tony Alonso Tech will review the preset and generate a preview.

1. Tap the **PREVIEW** line.
2. Tap a sound to select it. To go without one, tap **NO PREVIEW**.

![The list of preview sounds](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appUploadPreview.png)

3. Drag the yellow **START** and **END** markers on the waveform. A preview can be up to 10 seconds long.
4. Use the **0.1** and **0.01** second buttons for small changes: START on the left, END on the right.
5. Tap **PLAY** to listen.
6. Tap **USE** to keep the preview and return to the form.

![The preview editor with its waveform](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appUploadEditor.png)

### Sending It

![The completed upload form](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appUploadReady.png)

Confirm everything looks good, then tap **UPLOAD**. You return to the **PRESETS** page, which tells you whether the preset is posted or queued for review.

![The Presets page after an upload](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appUploadSent.png)

Your first upload will be queued for admin approval. After it is approved, future presets with a preview will be published automatically. You can upload up to 10 presets a day.

Tap **ONLINE** to see your preset in the live list once it is posted.

---

![The Wavetables page](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appWavetables.png)

## Wavetables

The **WAVETABLES** page lets you organize the custom wavetables in CTRL Giant's three user lists. Each list holds 10 tables.

Wavetables get here from presets that include them, from the [CREATOR](#creator) page, or from CTRL Manager (Desktop).

### Moving and Deleting

![Dragging a wavetable to another list](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appWavetablesDrag.png)

- **Move:** Drag a table to a new place in its list, or into another list.
- **Delete:** Drag a table onto **DELETE**, or tap it and then tap **DELETE**. CTRL Manager tells you if a downloaded preset uses it, and asks before deleting.
- **Edit:** Tap a table, then tap **EDIT** to open it on the CREATOR page.

### Saving Your Changes

![The Write button after a change](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appWavetablesWrite.png)

Nothing changes on your MPC until you tap **WRITE**. To drop your changes and read the lists again, tap **RELOAD**.

If CTRL Giant is open, save and reload your project to see the new lists.

![The question shown when changes are not written](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appWavetablesExit.png)

If you tap **EXIT** before writing, CTRL Manager asks. Tap **STAY** to go back and tap **WRITE**, or **EXIT, LOSE THEM** to leave without saving.

---

![The Creator page](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appCreator.png)

## Creator

The **CREATOR** page lets you make your own wavetables for CTRL Giant. A wavetable is a row of up to 256 frames, and each frame is one wave. CTRL Giant moves through the frames to change the sound.

### Frames

The frames are along the top. Tap a frame to work on it. Slide the row to see more. Hold a frame, then drag it to move it.

| Button | Function |
|---|---|
| **ADD** | Adds an empty frame. |
| **COPY** | Adds a copy of the frame you are working on. |
| **DELETE** | Deletes the frame. |
| **UNDO / REDO** | Takes back your last change, or brings it back. |

### Drawing with Shapes (GRID)

1. Tap **GRID**.
2. Set the number of parts, from 1 to 64, with **/ 2**, **–**, **+** and **x 2**.
3. Tap one of the 20 shapes on the right.
4. Tap a part of the wave to place the shape there. Slide across several parts to fill them all.
5. Drag a white point up or down to change where a shape starts or ends.

To empty a part, tap **ERASER**, then the part. Tap **ERASER** again to turn it off.

### Drawing by Hand (FREEHAND)

![A wave drawn by hand](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appCreatorFreehand.png)

Tap **FREEHAND** and draw the wave with your finger. The shaded areas fade to the center line, so the wave starts and ends without a click.

### Tools

| Button | Function |
|---|---|
| **FLIP X** | Flips the frame left to right. |
| **FLIP Y** | Flips the frame upside down. |
| **SMOOTH** | Joins neighboring shapes where they meet, and rounds off a wave drawn by hand. Tap again for more rounding. |
| **RANDOMIZE** | Fills the grid with random shapes. |
| **NORMALIZE** | Makes the wave as loud as it can be. |
| **BLEND** | Makes 256 frames that move smoothly from each of your frames to the next. Needs two or more frames. |
| **CLEAR** | Empties the frame. |

![The Normalize window](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appCreatorNormalize.png)

**NORMALIZE** works on one frame or on all of them:

- **SIMPLE:** Raises the whole wave until its highest peak touches the edge.
- **COMPLEX:** Raises the left half until its top touches the edge, and the right half until its bottom does.

![The Blend window](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appCreatorBlend.png)

### Listening

Tap **PLAY** to hear the wavetable, and **STOP** to end it. You can keep drawing while it plays.

| Knob | Function |
|---|---|
| **RATE** | How long it takes to move from the first frame to the last, from 20 ms to 30 s. |
| **SEMITONE** | Changes the note by up to 12 semitones up or down. |
| **OCTAVE** | Changes the note by up to 3 octaves up or down. |

Drag a knob up or down to turn it. Double-tap it to reset it.

### Saving

1. Tap **NAME** and type a name of up to 15 letters.
2. Tap **SAVE**.

![Naming a wavetable](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appCreatorName.png)

The wavetable goes into the next empty slot of CTRL Giant's user lists. It never replaces another table. The line above the wave tells you where it was saved.

![A saved wavetable](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appCreatorSaved.png)

If CTRL Giant is open, save and reload your project to see it. If all 30 slots are full, delete a table on the **WAVETABLES** page first. If you have changes there that are not written, tap **WRITE** or **RELOAD** on that page first.

To start a new wavetable, tap **NEW**.

### Files

![The Files window](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appCreatorFiles.png)

Tap **FILES** to import or export. You can use the internal drive, a USB stick, or an SD card. An import replaces the frames on the page. Tap **UNDO** to bring them back.

| Option | Function |
|---|---|
| **WAVETABLE IMPORT** | Opens a wavetable WAV file made of 2048-sample frames, up to 256 frames. |
| **SAMPLE IMPORT** | Cuts a sound into frames. Opens WAV, AIFF, FLAC and MP3 files. |
| **EXPORT** | Saves your wavetable as a 32-bit WAV file. |

![Choosing a wavetable file](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appCreatorBrowse.png)

Tap a folder to open it, and **UP** to go back. Tap a file to open it.

### Making a Wavetable from a Sound

![Choosing how to cut a sound into frames](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appCreatorHow.png)

After you pick a sound in **SAMPLE IMPORT**, choose how to cut it:

- **ZERO CROSS:** Makes a frame each time the wave crosses the center going up. A good first choice.
- **BY NOTE:** You choose the note the sound plays, and each cycle becomes a frame.
- **MANUAL:** You choose where each frame ends.

Each one makes up to 256 frames.

![Choosing the note for By Note](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appCreatorNote.png)

In **BY NOTE**, tap the note and its octave, then tap **MAKE FRAMES**.

![Marking frames by hand in Manual](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appCreatorManual.png)

In **MANUAL**, tap near a crossing to end a frame there. Tap a yellow line to remove it. Drag to move along the sound, and use **ZOOM IN** and **ZOOM OUT** to see more or less of it. Then tap **MAKE FRAMES**.

### Exporting

![Choosing a folder for an export](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appCreatorExport.png)

In **EXPORT**, open the folder you want and tap **SAVE HERE**. If a file with that name already exists, a number is added to the new one.

---

![The Screen page with the screen viewer on](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appScreen.png)

## Screen

The **SCREEN** page shows your MPC's screen in a web browser on a computer, phone or tablet. You can control the MPC from there too. Both devices must be on the same network.

### Opening the Screen Viewer

1. Open the **SCREEN** tab and tap **TURN ON**.
2. On your other device, open a web browser and enter the **Address** shown on the page.
3. Enter the **Password** shown on the page, then click **Sign in**.

The mouse works as a finger on the MPC's screen.

The viewer stays on when you close CTRL Manager. To turn it off, tap **TURN OFF**. It is also off after the MPC restarts.

### Buttons in the Browser

| Button | Function |
|---|---|
| **Mouse control** | Turns control of the MPC on or off. When off, you only see the screen. |
| **Fix clicks** | Use this only if your clicks land in the wrong place. A circle appears on the picture: touch the same place on the MPC's own screen with your finger. |
| **Actual size** | Shows the picture at its full size instead of fitting it to the window. |
| **Rotate** | Turns the picture. |
| **Save picture** | Saves a picture of the MPC's screen. |
| **Full screen** | Fills your screen with the picture. |
| **Sign out** | Ends your session in this browser. |

### Using Your Own Password

Change the password in **VST2 Plugins/CTRL Manager Data/Screen/password.txt**, then turn the viewer off and on.

> **Security:** Anyone with the password can see and control your MPC, and the picture is not encrypted. Only use the viewer on your own network.

---

![The Utility page](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appUtility.png)

## Utility

The **UTILITY** page holds the App's version, your folders, the default skin, and your account.

| Setting | Function |
|---|---|
| **CTRL Manager** | The App's version. Tap CHECK to look for a new one. |
| **Preview Folder** | Where upload previews are read from: MPC Documents/CTRL Previews. |
| **Preset Folder** | Where presets are downloaded to and read from: MPC Documents. |
| **Plugin Folder** | Where new plugins are installed: VST2 Plugins. An update stays where the plugin already is. |
| **Default Skin** | The skin used by all your CTRL plugins. |
| **Account** | Shows who is signed in. Tap SIGN OUT to sign out. |

### Changing a Folder's Drive

![Choosing a drive](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appUtilityDrive.png)

Tap **CHANGE**, then choose a drive. The folder's name stays the same, because that is where the MPC looks for it. Files already on the other drive are not moved. If you take the drive out, CTRL Manager uses the default until it is back.

### Default Skin

![Choosing the default plugin skin](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/appUtilitySkin.png)

Tap **CHANGE**, then choose **ASHEVILLE**, **BETA**, **MANAGER**, **OGRE** or **BRICK**. The skin is set on every CTRL plugin that has it, and on plugins you install later. Save and reload your project to see it.

---

## Troubleshooting

| Problem | What to Do |
|---|---|
| **CTRL Manager is not in the main menu** | Check that Launchers is on in Menu → Preferences → Enhancements, that you have MPC OS 3.11 or later, and that the folder is Launchers/CTRL Manager. |
| **CTRL Manager does not open** | Close Plugin Manager first. Both cannot be open at the same time. |
| **A plugin is not listed after installing** | Save your project and restart the MPC once. |
| **The plugin or online preset list is empty** | Check the MPC's internet connection, then tap REFRESH on the PLUGINS page, or ONLINE again on the PRESETS page. |
| **My project is silent** | A preview is playing. Stop it, or wait for it to end. |
| **The screen viewer does not open in the browser** | Check that it is on in the SCREEN tab, that both devices are on the same network, and that the address is entered exactly as shown, including :7450. |
| **CTRL Library cannot be updated or removed** | Close CTRL Library, then tap APPLY again. |
| **New wavetables do not show in CTRL Giant** | Save and reload your project. |

---

## Legal Notice

This policy covers CTRL plugin presets and wavetables on **tonyalonso.tech/plugins** and in **CTRL Manager**.

Wavetables included with user-submitted presets are presumed to be owned by, or properly licensed to, the artist or end user who uploaded them. Tony Alonso Tech does not claim ownership of, or endorse, content submitted by users and is not responsible for verifying the ownership or licensing of such content.

If you believe that any content shared on this website infringes upon your copyright, please email [contact@tonyalonso.tech](mailto:contact@tonyalonso.tech) with a description of the original copyrighted work and a link or other reference identifying the allegedly infringing content.

Upon receiving a valid copyright infringement notice, Tony Alonso Tech will review the claim and, where appropriate, expeditiously remove or disable access to the reported content.

Users are responsible for ensuring that they have the necessary rights and permissions to upload and distribute any presets, wavetables, or other content they submit.

### Changes to This Policy

If this policy changes, the revised version will be posted here with a new effective date. Significant changes will also be noted on the upload page.

### Contact

Questions about this policy or your information: [contact@tonyalonso.tech](mailto:contact@tonyalonso.tech).

---

## Source Code

CTRL Manager is open source, licensed AGPL-3.0 ([LICENSE](LICENSE)). To build it yourself, see [docs/BUILDING.md](docs/BUILDING.md).
