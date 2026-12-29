# Notices

- **OpenMPC Plugin Manager** (MIT licence, open-mpc/plugin-manager, from poloq's mpc-vst-manager): CTRL Manager installs plugins
  and restarts MPC the way it does (a script started with `systemd-run` that stops MPC, swaps the folders in and starts MPC again;
  HTTPS through the system libcurl loaded at run time; `unzip` in a clean environment; emptying MPC's image cache while MPC is
  stopped). The code in `src/manager.c` follows its `manager.c` for these parts. The
  CTRL Manager App finds the panel's rotation and the touchscreen the way it does.
- **minimp3** (CC0 1.0, lieff/minimp3 at commit 48e3a08, `third_party/minimp3/`): decodes the presets' MP3 previews.
- **Titillium Web** (SIL Open Font License 1.1), in the pictures and on screen.
- Built on **mpc-vst-plugins** (open-mpc), pinned at 20f91bf.
