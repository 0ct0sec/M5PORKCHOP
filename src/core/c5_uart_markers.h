// UART marker helpers for parsing JanOS/projectZero CLI output.
// Kept dependency-light so we can unit test it on native.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace C5UartMarkers {

struct PorkCapsParsed {
    uint8_t proto;
    bool    hasFileGet;
    bool    gpsKnown;   // true only when an explicit gps=<0|1> field was parsed
    bool    hasGps;     // meaningful when gpsKnown == true
    char    fw[24];
};

inline bool parseStrictUint(const char* s, size_t len, uint32_t* out) {
    if (!s || !out || len == 0) return false;
    uint32_t val = 0;
    for (size_t i = 0; i < len; i++) {
        char c = s[i];
        if (c < '0' || c > '9') return false;
        uint32_t digit = static_cast<uint32_t>(c - '0');
        if (val > (0xFFFFFFFFu - digit) / 10u) {
            val = 0xFFFFFFFFu;
        } else {
            val = val * 10u + digit;
        }
    }
    *out = val;
    return true;
}

// Parse `pork_caps|proto=<n>|file_get=<0|1>[|gps=<0|1>]|fw=<tag>` without heap allocation.
// Returns true iff `line` starts with "pork_caps|". Missing optional keys (such as `gps=`
// on older firmware) keep gpsKnown=false for backward compatibility.
inline bool parsePorkCapsLine(const char* line, PorkCapsParsed* out) {
    if (!line || !out) return false;
    if (strncmp(line, "pork_caps|", 10) != 0) return false;

    memset(out, 0, sizeof(*out));

    const char* p = line + 10;
    while (p && *p) {
        const char* next = strchr(p, '|');
        size_t len = next ? static_cast<size_t>(next - p) : strlen(p);
        if (len > 0) {
            uint32_t num = 0;
            if (len > 6 && strncmp(p, "proto=", 6) == 0) {
                if (parseStrictUint(p + 6, len - 6, &num)) {
                    out->proto = (num > 255u) ? 255u : static_cast<uint8_t>(num);
                }
            } else if (len > 9 && strncmp(p, "file_get=", 9) == 0) {
                if (parseStrictUint(p + 9, len - 9, &num)) {
                    out->hasFileGet = (num != 0u);
                }
            } else if (len > 4 && strncmp(p, "gps=", 4) == 0) {
                if (parseStrictUint(p + 4, len - 4, &num)) {
                    out->gpsKnown = true;
                    out->hasGps = (num != 0u);
                }
            } else if (len >= 3 && strncmp(p, "fw=", 3) == 0) {
                size_t copyLen = len - 3;
                if (copyLen >= sizeof(out->fw)) copyLen = sizeof(out->fw) - 1;
                memcpy(out->fw, p + 3, copyLen);
                out->fw[copyLen] = '\0';
            }
        }
        p = next ? (next + 1) : nullptr;
    }

    return true;
}

// Decide whether the host should start C5 NMEA forwarding (`gps_set` + `start_gps_raw`).
// Skip when:
//  1) Local independent GPS is enabled and not paused for UART pin conflict (Serial2 active).
//  2) Coprocessor explicitly advertised `gps=0` via `pork_caps`.
inline bool shouldStartC5GpsForwarding(bool localGpsEnabled,
                                       bool localGpsPaused,
                                       bool capsValid,
                                       bool capsGpsKnown,
                                       bool capsHasGps) {
    if (localGpsEnabled && !localGpsPaused) {
        return false;
    }
    if (capsValid && capsGpsKnown && !capsHasGps) {
        return false;
    }
    return true;
}

inline bool hasPinOverlap(uint8_t a1, uint8_t a2, uint8_t b1, uint8_t b2) {
    return (a1 == b1) || (a1 == b2) || (a2 == b1) || (a2 == b2);
}

inline bool isCapLoraPinClaimedByC5(bool c5Enabled,
                                    uint8_t c5TxPin,
                                    uint8_t c5RxPin,
                                    uint8_t pin) {
    return c5Enabled && (c5TxPin == pin || c5RxPin == pin);
}

inline bool isHandshakeCapturedLine(const char* line) {
    return line && (strstr(line, "Handshake captured for") != nullptr);
}

inline bool isHandshakeCompleteLine(const char* line) {
    if (!line) return false;

    // Legacy (older docs/firmware variants).
    if (strstr(line, "Handshake attack completed") != nullptr) return true;

    // projectZero JanOS (external/).
    if (strstr(line, "Handshake attack task finished") != nullptr) return true;
    if (strstr(line, "Handshake attack cleanup complete") != nullptr) return true;

    // Selected-mode summary lines (may be wrapped with symbols in some builds).
    // Examples:
    //   "All selected networks have been captured! Attack complete."
    //   "✓✓✓ All selected networks captured! Attack complete. ✓✓✓"
    if (strstr(line, "selected networks") != nullptr &&
        strstr(line, "Attack complete") != nullptr) {
        return true;
    }

    return false;
}

} // namespace C5UartMarkers

