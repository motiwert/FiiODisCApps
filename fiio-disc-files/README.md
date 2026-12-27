# Files for FiiO SNOWSKY DISC

[Download Files for the TF card](downloads/Files-TF.zip) · [Usage and build instructions](examples/files/README.md)

![Files browser, actions, delete confirmation and image preview](Files.png)

Extract the ZIP to your card root and select `apps/files/app.json` in the DISC File Browser. Back up your card before using Files for the first time.

## Browse system files (read-only)

![Read-only system browser and copy action on simulated displays](System-Files.png)

Open **Tools → System /** for the Linux root filesystem, or **Tools → /usr/data** for internal persistent storage. The `RO` indicator identifies read-only mode. Browse folders normally and preview ordinary text or image files. To export a file or folder, choose **… → Copy to TF**, navigate to the destination on the TF card, tap **Paste copy** and confirm the name. Use **TF card** to return to ordinary card browsing.

The app never edits or deletes system files. Folder copies skip links, special files, nested mounts and names that cannot be copied to FAT. Live kernel/device files under `/proc`, `/sys` and `/dev` are listed for inspection but are not opened or copied. See the [detailed system browser guide](examples/files/README.md#browse-internal-system-files-read-only).

## Edit MP3 tags

![MP3 tag screen with edited artist and track fields](MP3-tags.png)

Tap an MP3, or choose **… → Edit MP3 tags**. The two pages cover title, artist, album, track, album artist, disc, year and genre. Tap **Done** after each edit. Changed fields appear in gold. Tap **Save** to write them together or **Cancel** to discard the edits.

Files supports standard ID3v2.3 and ID3v2.4 tags. Keep enough space for a temporary copy of the song. [Read about supported tags and safe saving](examples/files/README.md#edit-mp3-tags).

## Manage and view files

Tap **…** next to a file or folder to copy, move or rename it. Choose the destination and tap **Paste** or **Move here**. Enter a different name to keep both copies in the same folder. Files rejects existing names. An interrupted folder copy can leave a partial destination.

Choose **… → Delete** to remove a file or empty folder. Check the name on the confirmation screen. Tap **Cancel** to keep it or **Delete** to remove it permanently. Folders with contents are protected.

Tap a PNG, JPG, JPEG, BMP or GIF file to preview it. GIFs show the first frame. The text reader expects UTF-8. Both viewers are read-only.

Drag vertically to scroll the enlarged file rows. Swipe right in the file browser or safe, read-only views to exit. Finish or cancel edits, deletions and active file operations first. The top menu shows storage space, folder tools and clipboard controls. The keyboard supports English and Hebrew.

[Build and test instructions](../BUILDING.md) · [All DISC apps](../README.md)
