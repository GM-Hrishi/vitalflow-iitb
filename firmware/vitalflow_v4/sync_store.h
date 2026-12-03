#pragma once
/*
 * Per sub-object sync stamps (SyncMeta, sync_merge.h) in NVS namespace "vfsync",
 * so after a reboot an old control/<bed> entry is not applied again over a newer
 * local change. Keys: "inf", "cfg", "vit". Written only when a stamp changes.
 */
#include <Preferences.h>
#include "sync_merge.h"

static const char *const SYNC_NAMESPACE = "vfsync";

// A missing or unreadable record leaves m as "never changed" (all zero).
inline void syncMetaLoad(const char *key, SyncMeta &m) {
  m = SyncMeta();
  Preferences p;
  if (!p.begin(SYNC_NAMESPACE, true)) return;  // namespace not created yet
  if (p.isKey(key) && p.getBytesLength(key) == sizeof(m)) p.getBytes(key, &m, sizeof(m));
  p.end();
}

inline bool syncMetaSave(const char *key, const SyncMeta &m) {
  Preferences p;
  if (!p.begin(SYNC_NAMESPACE, false)) return false;
  bool ok = p.putBytes(key, &m, sizeof(m)) == sizeof(m);
  p.end();
  return ok;
}
