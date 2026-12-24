
# CTRL MANAGER

![CTRL Manager](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/banner.png)

Plugin documentation

## User Manual

CTRL Manager lets you manage your CTRL plugin collection directly on your MPC. Install and update plugins, organize wavetables, download and upload presets, and manage shared plugin settings without using a computer. CTRL Manager also gives you access to beta plugins.

[Download for Gen 2](https://tonyalonso.tech/wiki/plugins/download/CTRL-Manager-1.7.0-Gen2.zip)

[Download for Gen 1](https://tonyalonso.tech/wiki/plugins/download/CTRL-Manager-1.7.0-Gen1.zip)

CTRL Manager version history:

- **1.7.0:** Eleven more plugins on the PLUGINS page: CTRL 1776, CTRL Brick, CTRL Deck, CTRL Deck Route, CTRL Deres, CTRL EQ, CTRL Lama, CTRL Peak, CTRL Space, CTRL Wave and CTRL Wide. The list now has pages, with released plugins first. A downloaded preset brings its audio preview. New preset types: Bell, Brass and Key. BRICK is a Default Skin choice.
- **1.6.0:** CTRL Ultra on the PLUGINS page.
- **1.5.0:** Public release.

---

## Installation

CTRL Manager can be installed in two ways: with Open-MPC Plugin Manager, or manually by copying the plugin folder to your MPC. Once CTRL Manager is installed, it installs and updates your other CTRL plugins, and itself.

**Note:** Your MPC must be running **MPC OS 3.10.1** or later. In Menu → Preferences → Enhancements, turn on **Enable Enhancements** and **External Plugin Support**. To install with Plugin Manager, it must be installed on your device first. If you do not have it yet, follow the [Plugin Manager installation instructions](https://open-mpc.github.io/install.html) before continuing. Step-by-step setup instructions are also on the [Beta Info](https://tonyalonso.tech/wiki/plugins/Beta-Test-Tips.html) page.

### Option 1: Install with Plugin Manager

Your MPC must be connected to the internet to browse Plugin Manager's online catalog.

1. Save your currently open MPC project.
2. Open **Plugin Manager** on the MPC.
3. Tap the **magnifying glass** to search.
4. Type **CTRL** to display all available CTRL plugins.
5. Tap **Done** in the bottom right.
6. Tap **Install** next to **CTRL Manager**.
7. Tap **Apply**.
8. Tap **Restart & Apply**.
9. Tap **Restart & Apply** once more.

Your device will restart to complete the installation.

### Option 2: Install Manually

1. Download the ZIP archive that matches your MPC:
   - [**Gen 2**](https://tonyalonso.tech/wiki/plugins/download/CTRL-Manager-1.7.0-Gen2.zip): MPC Live III, MPC One G2, MPC Key G2, MPC XL, and Akai Force G2.
   - [**Gen 1**](https://tonyalonso.tech/wiki/plugins/download/CTRL-Manager-1.7.0-Gen1.zip): MPC Live, Live II, One, X, Key 61, Key 37, and the Akai Force.
2. Extract the ZIP archive. It contains one folder named **CTRL - VST - CTRL Manager**.
3. Connect your MPC to your computer with a USB cable.
4. Put your MPC into **Controller Mode**: Tap the Controller Mode button. If your project has unsaved changes, the MPC asks whether to save them first.
5. Open your file manager and locate the **MPC User** drive.
6. If it does not already exist, create a folder named **VST2 Plugins** in the root directory of the drive. The name must match exactly.
7. Copy the **CTRL - VST - CTRL Manager** folder into **VST2 Plugins**. Copy the folder itself, not just the files inside it.
8. Safely eject the drive from your computer.
9. On your MPC, tap **Standalone** to return to Standalone Mode.
10. Restart the MPC so the plugin is listed. A restart is needed the first time a plugin is installed, but not when updating.

**USB stick or SD card:** You can also put the **VST2 Plugins** folder at the top of a USB stick or SD card instead of the internal drive.

### Load CTRL Manager

CTRL Manager is an instrument plugin, so it goes on a **plugin track**.

1. Open a project and create or select a plugin track.
2. Click on the plugin placeholder.
3. CTRL Manager will be found in the list under **External Plugins**.

### Updating

**CTRL Manager** can be updated directly in the plugin. Tap the **PLUGINS** tab, then choose the latest release or beta version.

---

## How the Screen Works

CTRL Manager has five pages.

1. **Presets**
2. **Preset Upload**
3. **Wavetables**
4. **Plugins**
5. **Utility**

### Buttons, Menus and Greyed Controls

- **Buttons** are rounded. They are bright when on or selected, and dimmed when off.
- **Menus** open on a tap. Tapping outside an open menu closes it.

---

## Presets

![The Presets page](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/presetsMain.png)

The **PRESETS** page lets you browse and download presets for CTRL plugins.

### Filtering

| Filter Type | Options |
|---|---|
| **Plugin:** | Installed Plugins, All Plugins, CTRL Giant, CTRL Hymn, CTRL Mini, CTRL Ogre |
| **Type:** | All Types, Atmosphere, Bass, Bell, Brass, FX, Guitar, Hit, Key, Lead, Organ, Pad, Percussion, Pluck, Strings, Sweep, Synth, Vocal, Wind |
| **Artist:** | All Artists, Specific Artist |
| **Exclude Custom Wavetables:** | Exclude presets which do not use stock wavetables |

### Refresh

Tap **Refresh** to sync the available preset list.

After uploading a preset, you may need to refresh the list to see how it appears.

### Preset List

| Column | Function |
|---|---|
| **Top Row:** | Tap a column header to sort the list. |
| **Play Button:** | Plays an audio preview of the preset. |
| **Preset:** | Preset name. |
| **Artist:** | Artist who created the preset. |
| **Plugin:** | Plugin the preset is for. |
| **Type:** | Sound type. |
| **Tables:** | Indicates whether the preset includes custom wavetables. |
| **Released:** | Date the preset was uploaded. |
| **Download:** | The button used to download the preset to your MPC. Its audio preview is saved with it. |

---

## Uploading Presets

![CTRL Manager Plugins page](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/presetsUpload.png)

The **Upload Presets** page allows you to upload presets for CTRL Plugins.

Open this page by double-tapping the **PRESETS** tab.

If a preset includes custom wavetables, make sure you created them or have permission to distribute them. Using third-party wavetables from commercial products may result in your preset being removed.

### Login

![CTRL Manager preset upload screen](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/presetsLogin.png)

The first time you use the upload form, you will be prompted to log in.

![CTRL Manager preset upload screen](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/presetsQrcode.png)

After tapping on the **Sign In** button, you will be prompted to scan a QR Code.

Use your phone's camera app to scan the QR code, then open the link in your phone's browser.

Log in with your Google account. Sign-in is handled by Google OAuth. Tony Alonso Tech does not store your credentials.

If you have not done so already, you will be prompted to create an account.

![CTRL Manager preset upload screen](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/presetsLinkmpc.png)

Once you are logged in, you will be prompted to link your MPC.

Tap **Allow**.

![CTRL Manager preset upload screen](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/presetsLoggedin.png)

Your MPC will ask you to confirm the sign-in.

Tap **Yes, that's me** to complete sign-in.

### Uploading

![CTRL Manager preset upload screen](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/presetsUploadbutton.png)

To upload a preset, tap on the **Upload a preset** button.

![CTRL Manager preset upload screen](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/presetsSelect.png)

A list of presets from the CTRL Presets folders will appear.

Tap on a preset to select it.

![CTRL Manager preset upload screen](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/presetsForm.png)

The upload form will appear.

You can change the preset name, set its type, and select a preview file.

Presets uploaded without a preview will be queued for review. Tony Alonso Tech will review the preset and generate a preview.

Save preview files on your MPC in **MPC Documents/CTRL Previews**.

To add a preview, tap the line that says **None (optional): tap to choose a WAV.**

![CTRL Manager preset upload screen](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/presetsPreview.png)

A list of files in **MPC Documents/CTRL Previews** will appear.

Tap on a preview file to select it.

![CTRL Manager preset upload screen](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/presetsEditor.png)

You can now edit the preview file.

Use the buttons on the left to change the playback start time.

Use the buttons on the right to change the playback end time.

Once you are happy with the edit, tap on the **Use** button.

You will now be taken back to the Upload form.

Confirm everything looks good. Then tap on the **Upload** button.

Your first upload will be queued for admin approval. After it is approved, future presets will be published automatically.

Open the **PRESETS** tab and tap **Refresh** to see your preset in the live list.

---

## Wavetables

![CTRL Manager Wavetables page](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/wavetables.png)

The **Wavetables** page lets you organize the custom wavetables installed on your MPC.

These wavetables may be installed with presets that include them or by using the desktop version of Wavetable Manager.

Start by tapping on a wavetable name.

Use **UP** or **DOWN** to change its position in the list.

Use the **TO USER** buttons to move it to another list.

Tap **DELETE** to remove the wavetable.

When you are finished, tap **WRITE** to apply your changes.

---

## Plugins

![CTRL Manager Plugins page](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/plugins.png)

The **PLUGINS** page lets you install, update, and remove CTRL plugins on your MPC.

Use the arrows below the list to turn the page. Plugins with a release version come first.

**CTRL Deck and CTRL Deck Route:** Installing or updating **CTRL Deck** also installs or updates **CTRL Deck Route**. **CTRL Deck Route** can also be installed on its own.

### Installing or Updating

Save your current project before installing or updating plugins.

Tap **Install** or **Update** to the right of the plugin.

Then tap **APPLY** in the top-right corner.

![Apply plugin changes in CTRL Manager](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/pluginsApply.png)

You will be reminded to save your project because the MPC will restart.

Tap **OK, RESTART**.

![Plugin download progress in CTRL Manager](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/pluginsDownloading.png)

You will return to the Plugins page. Do not use the MPC while the plugins are installing.

The selected plugins will download and install. The MPC will restart when installation is complete.

### Beta Plugins

![Beta plugin options in CTRL Manager](https://tonyalonso.tech/wiki/plugins/gfx/ctrlManager/manual/pluginsBeta.png)

Tap **BETA** to install or update beta versions of CTRL plugins.

Beta releases are provided for testing purposes and may contain bugs or unstable features.

Presets and projects saved with release versions of plugins will open with beta versions. Presets and projects saved with beta versions may not open with older release versions.

If you encounter an issue with a beta plugin, use the form on the [Beta Info](https://tonyalonso.tech/wiki/plugins/Beta-Test-Tips.html) page to report it.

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
