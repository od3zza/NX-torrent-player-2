#pragma once

// All files the app writes live under one folder on the SD card instead of the
// root. The directory is created at startup by ensureAppDataDir() in main.cpp.
#define APPDATA_DIR      "sdmc:/switch/NX-torrent-player"
#define APPDATA_LOG      APPDATA_DIR "/nx-torrent-player.log"
#define APPDATA_CACHE    APPDATA_DIR "/cache.bin"
// Folder the user drops .torrent files into (scanned for the main menu list).
#define APPDATA_TORRENTS APPDATA_DIR "/torrents"
// One magnet link (or bare info-hash) per line; listed alongside the .torrents.
// Also where "Add magnet" appends what the on-screen keyboard captures.
#define APPDATA_MAGNETS  APPDATA_TORRENTS "/magnet.txt"
// App-managed cache of a magnet's video files, so its file picker works without
// re-fetching metadata: "<hash>\t<index>\t<size>\t<name>" lines (index -1 = a
// resolved magnet with no video inside). Written by the background resolver.
#define APPDATA_MAGNET_FILES APPDATA_DIR "/magnet-files.tsv"
// Cached Stremio artwork, one .jpg per library item. Posters never change, so
// entries are kept forever and a hit never touches the network.
#define APPDATA_POSTERS  APPDATA_DIR "/posters"
// Subtitle files pulled from Stremio's subtitle addons, one per subtitle picked
// in the player. Kept so re-picking the same one costs nothing; they are a few
// tens of KB each.
#define APPDATA_SUBS     APPDATA_DIR "/subtitles"
// Magnet metadata (the info dict BEP 9 pulls from peers), one <hash>.meta per
// magnet, so reopening a magnet skips the tracker and metadata round-trips.
// Pruned automatically past ~64 MB; "Clear metadata cache" in Options empties it.
#define APPDATA_META     APPDATA_DIR "/meta"
// What the player remembers about LOCAL playback (a .torrent or a magnet from
// the Local tab; Stremio keeps its own position on the account): per torrent and
// file, "<key>\t<file index>\t<position s>\t<duration s>", most recent first.
// The first line of a torrent is also the file the picker offers first next time.
#define APPDATA_RESUME   APPDATA_DIR "/resume.tsv"
// A copy of the account's addon collection, written just before the addon
// manager changes it (install/remove). Same format as Stremio's own export:
// a JSON array of {manifest, transportUrl, flags}. The last change only.
#define APPDATA_ADDONS_BACKUP APPDATA_DIR "/addons-backup.json"
