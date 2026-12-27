# Files for FiiO SNOWSKY DISC

Extract Files-TF.zip to your TF card. Open apps/files/app.json in the stock File Browser, install and launch Files from Home. Use a backed-up card for the first trial. Never remove or connect the card to a computer during changes.

## Browse and manage

Drag the list vertically. Arrows jump four items. Tap a folder to enter it and the up arrow to return. Tap the list icon at the top for free space, item count, refresh, root, new folder and clipboard controls. The home icon at the card root reloads the list.

Tap **...** beside a file or folder to see its size (files only), date and actions. Copy or Move puts one item on the clipboard. Navigate to the destination, tap Paste or Move here, edit the name if desired and tap the highlighted button to confirm. To duplicate an item in the same folder, give it a new name. Existing names are rejected. Rename and Move change the original path, so avoid changing installed app folders and playlist targets. For a case-only rename on FAT, use an intermediate name.

Tap the keyboard mode button to switch between lowercase, uppercase, numbers and Hebrew. Tap the input to place the cursor. Clear clears only the name field.

## Browse internal system files (read-only)

1. Open **Tools → System /** to browse the Linux root. Or choose **/usr/data** to jump to the firmware's persistent storage, if the path exists and is accessible.
2. The heading shows `RO` followed by the path. Tap folders and use Up as usual. Ordinary text and supported image files can be viewed without editing. Symbolic links are listed: choose **… → Locate target** to navigate to the resolved target (when accessible) without copying or following the link implicitly.
3. Tap **… → Copy to TF** on a regular file or directory, or **Tools → Copy folder** while in a copyable system directory. Files switches to the TF root and remembers the source. Navigate to the desired card directory, tap **Paste copy**, edit the destination name if required, then tap Paste in the name editor.
4. Tap **TF card** to leave read-only mode at any time. The usual create, rename, move, delete and tag-edit actions are available only in normal TF mode.

No root filesystem changes, partition mounting, USB export or permission escalation are performed. System source files are opened read-only; copying writes only to a mounted TF card. The copy uses pinned directory/file descriptors and exclusive destination creation. Existing destination names are rejected. The source must be readable with the app's existing permissions.

For safety, `/proc`, `/sys`, `/dev` and other virtual kernel filesystems can be listed but their live files cannot be opened or copied. The root itself is not exported as one folder. Recursive copies skip symbolic links, special entries (device nodes, pipes, sockets), nested mounts, the TF-card tree and names incompatible with the card. The app reports the number skipped after a successful copy. Open a separate mounted data directory explicitly if you want to copy it. A canceled or failed directory copy may leave completed files on the card; it does not alter the source. This exports ordinary file contents, not a permission-preserving Linux backup. Firmware and internal-data files may contain private settings; keep copied files under your control.

## Delete a file or empty folder

Tap **… → Delete**. Check the name, then tap **Cancel** to go back or **Delete** to remove the item permanently. There is no undo. Files refuses to delete a folder that contains anything, including hidden files. Deleting the item on the clipboard also clears the clipboard.

## Edit MP3 tags

1. Tap an MP3 filename or choose **… → Edit MP3 tags**. The first page shows title, artist, album and track. Use the right arrow for album artist, disc, year and genre.
2. Tap a field and edit it with the English or Hebrew keyboard. The number layout includes `/` for values such as `3/12`. Tap **Done** to keep the edit on screen. Use **Clear → Done** to remove a field. **Back** leaves that field unchanged.
3. Check the fields highlighted in gold. Tap **Save** to update the file or **Cancel** to discard all pending edits. If the stock player still shows the old values, update its media library.

Keep a backup and enough free space for a second copy of the song. Files copies the original audio, artwork and untouched frames into a temporary file in the same folder. It flushes the copy and checks the original again before renaming the copy over it. Cancellation before replacement leaves the original intact. Keep the card inserted and the DISC powered on throughout the save.

Files edits ordinary ID3v2.3 and ID3v2.4 tags up to 16 MiB and creates ID3v2.3 when there is no leading ID3v2 tag. Legacy ID3v1 trailers remain unchanged. Duplicate, flagged, multivalue or oversized text frames can appear as read-only. Each editable field holds up to 255 characters. The editor rejects ID3v2.2, tags with extended headers, unsynchronisation or footers, and malformed headers.

## View files

Tap a PNG, JPEG (`.jpg` or `.jpeg`), BMP or GIF file, or choose **… → View image**. The preview fits the picture to the screen and shows the original dimensions. GIF previews show the first frame. Tap **Back** to return to the file actions.

The viewer accepts files up to 8 MiB, with up to 4,194,304 pixels and at most 4,096 pixels per side. The decoder has a 32 MiB memory limit. If an image exceeds these limits, try a smaller copy.

Tap a common text file or choose View text from its menu. Drag within the text and use arrows between 1 KiB sections. The reader expects UTF-8. Other encodings and some characters may display incorrectly. Viewing is read-only.

## Limits and recovery

Normal editable Files mode operates under `/tmp/sdcard` and skips symbolic links. System mode can browse readable Linux directories without granting write access. Only use a normal TF card with no other writers. Folder copies include hidden files and empty folders, with up to 48 nested levels. The copy screen shows whole MiB. Cancellation or a storage error can leave an incomplete destination folder with files already copied. Inspect it before retrying under a new name. Copies preserve file contents. Timestamps and permissions may change. The clipboard is cleared on exit.

## Build

Copy this source directory to `examples/files` to the SNOWSKY DISC SDK root and run `make -C examples/files package` in Linux or WSL. Output is in examples/files/build/tfcard. Uses the framebuffer and touch setup from the wooden_fish example at https://github.com/GoldMinerFangFish/snowsky_disc_third_party_application/tree/6289c1dde513f51773eb4c9e9f6382515e772755 . The optional test_files.c uses a host build of SDK LVGL with a temporary card directory and mock display. It is excluded from the device executable.

Portions of this software are copyright © The FreeType Project (www.freetype.org). All rights reserved. See notices for third-party attribution. Tested on simulated storage and display only.
