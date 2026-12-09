#pragma once
#include <Arduino.h>

struct UpdateInfo {
  bool ok = false;           // the check itself worked
  bool available = false;    // newer than the running firmware
  String latest;             // tag name, e.g. "v1.2.0"
  String assetUrl;           // API URL of firmware.bin
  uint32_t size = 0;
  String error;
};

// Looks at https://api.github.com/repos/<repo>/releases/latest
UpdateInfo updaterCheck(const String &repo, const String &token);

// Downloads and flashes firmware.bin. Returns false (with error) on failure;
// on success the caller should restart.
bool updaterInstall(const UpdateInfo &info, const String &token, String &error);

// Compares "v1.2.3" style versions. Returns >0 if a is newer than b.
int compareVersions(const String &a, const String &b);
