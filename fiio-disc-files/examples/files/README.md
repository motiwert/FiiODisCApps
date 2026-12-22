# Files for FiiO SNOWSKY DISC

Extract Files-TF.zip to your TF card. Open apps/files/app.json in the stock File Browser, install and launch Files from Home. Use a backed-up card for the first trial. Never remove or connect the card to a computer during changes.

## Browse and manage

Drag the list vertically. Arrows jump four items. Tap a folder to enter it and the up arrow to return. Tap the list icon at the top for free space, item count, refresh, root, new folder and clipboard controls. The home icon at the card root reloads the list.

Tap **...** beside a file or folder to see its size (files only), date and actions. Copy or Move puts one item on the clipboard. Navigate to the destination, tap Paste or Move here, edit the name if desired and tap the highlighted button to confirm. To duplicate an item in the same folder, give it a new name. Existing names are rejected. Rename and Move change the original path, so avoid changing installed app folders and playlist targets. For a case-only rename on FAT, use an intermediate name.

Tap the keyboard mode button to switch between lowercase, uppercase, numbers and Hebrew. Tap the input to place the cursor. Clear clears only the name field.

Tap a common text file or choose View text from its menu. Drag within the text and use arrows between 1 KiB sections. The reader expects UTF-8. Other encodings and some characters may display incorrectly. Viewing is read-only.

## Limits and recovery

Files operates under /tmp/sdcard and skips symbolic links. Only use a normal TF card with no other writers. Folder copies include hidden files and empty folders, with up to 48 nested levels. The copy screen shows whole MiB. Cancellation or a storage error can leave an incomplete destination folder with files already copied. Inspect it before retrying under a new name. Copying preserves file contents, not timestamps or permissions. No permanent delete operation is included. The clipboard is cleared on exit.

## Build

Copy this source directory to `examples/files` to the SNOWSKY DISC SDK root and run `make -C examples/files package` in Linux or WSL. Output is in examples/files/build/tfcard. Uses the framebuffer and touch setup from the wooden_fish example at https://github.com/GoldMinerFangFish/snowsky_disc_third_party_application/tree/6289c1dde513f51773eb4c9e9f6382515e772755 . The optional test_files.c uses a host build of SDK LVGL with a temporary card directory and mock display. It is excluded from the device executable.

Portions of this software are copyright © The FreeType Project (www.freetype.org). All rights reserved. See notices for third-party attribution. Tested on simulated storage and display only.
