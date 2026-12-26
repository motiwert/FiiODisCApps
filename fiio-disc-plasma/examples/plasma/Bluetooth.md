# Bluetooth playback on SNOWSKY DISC

Extract the TF package into the card root. Replace the whole app folder including disc-demo.sh, and reinstall from app.json. Start the app from the DISC menu. The launcher shuts down the stock Bluetooth connection.

1. Put your headphones or speaker into pairing mode. Lower the volume on the receiver.
2. Swipe up on the visible controls and tap Bluetooth. This stops playback and starts the firmware Bluetooth services. Allow several seconds for scanning.
3. Tap the device name. Use Refresh if needed. Wait for connection before tapping Back. Leave the toggle on.
4. Look for the blue Bluetooth button and Bluetooth volume symbol. Open a song or press Play. Playback starts from the beginning. Bluetooth volume starts at 4/10 independently of wired volume. Adjust the receiver volume as needed.
5. To return to wired playback, open Bluetooth and turn off the toggle. Wait for Off. Exit also closes these services.

This uses the SDK wooden_fish Bluetooth helper with BlueZ and BlueALSA in SBC A2DP source mode. Pairing requires a device that accepts pairing without a PIN. A new app session attempts to reconnect to the saved headphones when you tap Bluetooth. If audio fails, disconnect and reconnect from the app and try a 44.1 kHz track. The indicator tracks the helper's reported connection and can be stale if the receiver powers off. The app does not automatically retry failed Bluetooth playback on the jack.

Based on the SDK at https://github.com/GoldMinerFangFish/snowsky_disc_third_party_application/tree/6289c1dde513f51773eb4c9e9f6382515e772755 . Firmware compatibility and actual headphone playback require testing on device. No firmware modification is required.

## Reconnect when opening Bluetooth

The last successful headset/speaker connection and playback volume are shared across Trainer, Visualizations, Toolbox, Theremin and Recorder's headset mode in `apps/.last-bt` on the TF card. Older per-app preferences are imported from the newest valid record if the shared file is missing. No Bluetooth service starts when an app opens. Tap **Bluetooth** (or **Headset mic** in Recorder) to try reconnecting to the saved paired device. Tap **Cancel** during reconnection, or wait for failure, to search for devices and select one as usual. Successful selection updates the shared preference. Turning Bluetooth off or explicitly disconnecting in a playback app clears the shared choice; cancellation or failed reconnection keeps it. Recorder's stereo receiver remains separate. Pairing keys are managed by the firmware.

Drag up and down in the audio browser for continuous scrolling or tap arrows to move four items. The counter shows the visible item range.
