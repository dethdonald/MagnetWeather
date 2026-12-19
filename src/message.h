#pragma once
#include <Arduino.h>

// Remote message: a short text shown in the top bar until it expires.
//
// The "Magnet Message" PC app writes it to a secret GitHub gist as message.json:
//   {"text": "Pick up milk", "expires": 1766534400, "sent": 1766448000}
// (times are UTC seconds). The magnet reads the gist on every weather refresh, so
// it works from any network. The gist ID is set on the setup page.
static const size_t MESSAGE_MAX = 64;

void messageFetch();               // call with Wi-Fi up; keeps the old one if it fails
const char *messageActive();       // text to show now, or nullptr
uint32_t messageExpiresAt();       // UTC expiry of the active message (0 = none)
const char *messageStatus();       // what the last check found, for the setup page
