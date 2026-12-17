// Test C5 UART marker detection for JanusHog handshake lifecycle.
// Keeps host parsing aligned with external/projectZero firmware output.

#include <unity.h>

#include "../../src/core/c5_uart_markers.h"

void setUp(void) {}
void tearDown(void) {}

void test_isHandshakeCapturedLine_detectsSubstring(void) {
    TEST_ASSERT_TRUE(C5UartMarkers::isHandshakeCapturedLine("Handshake captured for 'TEST' after burst #1!"));
    TEST_ASSERT_TRUE(C5UartMarkers::isHandshakeCapturedLine("[INFO] Handshake captured for 'TEST' after burst #1!"));
    TEST_ASSERT_FALSE(C5UartMarkers::isHandshakeCapturedLine("No handshake here"));
}

void test_isHandshakeCompleteLine_legacy(void) {
    TEST_ASSERT_TRUE(C5UartMarkers::isHandshakeCompleteLine("Handshake attack completed for all targets."));
}

void test_isHandshakeCompleteLine_projectZero_taskFinished(void) {
    TEST_ASSERT_TRUE(C5UartMarkers::isHandshakeCompleteLine("Handshake attack task finished."));
}

void test_isHandshakeCompleteLine_projectZero_cleanupComplete(void) {
    TEST_ASSERT_TRUE(C5UartMarkers::isHandshakeCompleteLine("Handshake attack cleanup complete."));
}

void test_isHandshakeCompleteLine_projectZero_attackComplete_variants(void) {
    TEST_ASSERT_TRUE(C5UartMarkers::isHandshakeCompleteLine("All selected networks have been captured! Attack complete."));
    TEST_ASSERT_TRUE(C5UartMarkers::isHandshakeCompleteLine("All selected networks captured! Attack complete."));
}

void test_isHandshakeCompleteLine_doesNotMatchOtherAttacks(void) {
    TEST_ASSERT_FALSE(C5UartMarkers::isHandshakeCompleteLine("Blackout attack task finished."));
    TEST_ASSERT_FALSE(C5UartMarkers::isHandshakeCompleteLine("Deauth attack task finished."));
}

enum class TestHsResult : uint8_t {
    IN_PROGRESS,
    CAPTURED,
    FAILED,
};

static void applyHandshakeLine(const char* line, TestHsResult* r, bool* done) {
    if (!r || !done) return;

    if (C5UartMarkers::isHandshakeCapturedLine(line)) {
        *r = TestHsResult::CAPTURED;
    }
    if (C5UartMarkers::isHandshakeCompleteLine(line)) {
        if (*r == TestHsResult::IN_PROGRESS) {
            *r = TestHsResult::FAILED;
        }
        *done = true;
    }
}

void test_logReplay_success_captureThenFinish(void) {
    TestHsResult r = TestHsResult::IN_PROGRESS;
    bool done = false;

    applyHandshakeLine("Handshake captured for 'MySSID' after burst #2!", &r, &done);
    TEST_ASSERT_FALSE(done);
    TEST_ASSERT_EQUAL_UINT8((uint8_t)TestHsResult::CAPTURED, (uint8_t)r);

    applyHandshakeLine("Handshake attack task finished.", &r, &done);
    TEST_ASSERT_TRUE(done);
    TEST_ASSERT_EQUAL_UINT8((uint8_t)TestHsResult::CAPTURED, (uint8_t)r);
}

void test_logReplay_skipExistingFile_thenFinish_countsAsFailed(void) {
    TestHsResult r = TestHsResult::IN_PROGRESS;
    bool done = false;

    applyHandshakeLine("[1/1] Skipping 'MySSID' - PCAP already exists", &r, &done);
    TEST_ASSERT_FALSE(done);
    TEST_ASSERT_EQUAL_UINT8((uint8_t)TestHsResult::IN_PROGRESS, (uint8_t)r);

    applyHandshakeLine("Handshake attack task finished.", &r, &done);
    TEST_ASSERT_TRUE(done);
    TEST_ASSERT_EQUAL_UINT8((uint8_t)TestHsResult::FAILED, (uint8_t)r);
}

void test_logReplay_failure_noCapture_thenFinish_failed(void) {
    TestHsResult r = TestHsResult::IN_PROGRESS;
    bool done = false;

    applyHandshakeLine("Burst #1 complete, trying next...", &r, &done);
    applyHandshakeLine("No handshake for 'MySSID' after 3 bursts", &r, &done);
    TEST_ASSERT_FALSE(done);

    applyHandshakeLine("Handshake attack task finished.", &r, &done);
    TEST_ASSERT_TRUE(done);
    TEST_ASSERT_EQUAL_UINT8((uint8_t)TestHsResult::FAILED, (uint8_t)r);
}

void test_logReplay_timeout_noCompletionMarker_notDone(void) {
    TestHsResult r = TestHsResult::IN_PROGRESS;
    bool done = false;

    applyHandshakeLine("Handshake attack task started.", &r, &done);
    applyHandshakeLine("Burst attacking 'MySSID' (Ch 36, RSSI: -42 dBm)", &r, &done);

    // No completion marker in this log snippet -> lifecycle remains not-done here.
    TEST_ASSERT_FALSE(done);
}

void test_parsePorkCapsLine_withGpsDisabled(void) {
    C5UartMarkers::PorkCapsParsed caps;
    TEST_ASSERT_TRUE(C5UartMarkers::parsePorkCapsLine(
        "pork_caps|proto=1|file_get=0|gps=0|fw=c5-companion", &caps));
    TEST_ASSERT_EQUAL_UINT8(1, caps.proto);
    TEST_ASSERT_FALSE(caps.hasFileGet);
    TEST_ASSERT_TRUE(caps.gpsKnown);
    TEST_ASSERT_FALSE(caps.hasGps);
    TEST_ASSERT_EQUAL_STRING("c5-companion", caps.fw);
}

void test_parsePorkCapsLine_withGpsEnabled(void) {
    C5UartMarkers::PorkCapsParsed caps;
    TEST_ASSERT_TRUE(C5UartMarkers::parsePorkCapsLine(
        "pork_caps|proto=2|file_get=1|gps=1|fw=projectZero", &caps));
    TEST_ASSERT_EQUAL_UINT8(2, caps.proto);
    TEST_ASSERT_TRUE(caps.hasFileGet);
    TEST_ASSERT_TRUE(caps.gpsKnown);
    TEST_ASSERT_TRUE(caps.hasGps);
    TEST_ASSERT_EQUAL_STRING("projectZero", caps.fw);
}

void test_parsePorkCapsLine_legacyOmitsGps(void) {
    C5UartMarkers::PorkCapsParsed caps;
    TEST_ASSERT_TRUE(C5UartMarkers::parsePorkCapsLine(
        "pork_caps|proto=1|file_get=1|fw=projectZero", &caps));
    TEST_ASSERT_EQUAL_UINT8(1, caps.proto);
    TEST_ASSERT_TRUE(caps.hasFileGet);
    TEST_ASSERT_FALSE(caps.gpsKnown);
    TEST_ASSERT_FALSE(caps.hasGps);
    TEST_ASSERT_EQUAL_STRING("projectZero", caps.fw);
}

void test_parsePorkCapsLine_rejectsInvalidAndHandlesEdges(void) {
    C5UartMarkers::PorkCapsParsed caps;
    TEST_ASSERT_FALSE(C5UartMarkers::parsePorkCapsLine(nullptr, &caps));
    TEST_ASSERT_FALSE(C5UartMarkers::parsePorkCapsLine("pork_caps|proto=1", nullptr));
    TEST_ASSERT_FALSE(C5UartMarkers::parsePorkCapsLine("pong", &caps));
    TEST_ASSERT_FALSE(C5UartMarkers::parsePorkCapsLine("pork_caps", &caps));

    // Malformed values do not mark gpsKnown; proto saturates at 255; fw truncates to 23 chars.
    TEST_ASSERT_TRUE(C5UartMarkers::parsePorkCapsLine(
        "pork_caps||proto=999|file_get=bad|gps=nope|extra=1|fw=abcdefghijklmnopqrstuvwxyz012345",
        &caps));
    TEST_ASSERT_EQUAL_UINT8(255, caps.proto);
    TEST_ASSERT_FALSE(caps.hasFileGet);
    TEST_ASSERT_FALSE(caps.gpsKnown);
    TEST_ASSERT_FALSE(caps.hasGps);
    TEST_ASSERT_EQUAL_STRING("abcdefghijklmnopqrstuvw", caps.fw);

    // Empty key values leave numeric/gps flags unset and fw empty.
    TEST_ASSERT_TRUE(C5UartMarkers::parsePorkCapsLine(
        "pork_caps|proto=|file_get=|gps=|fw=", &caps));
    TEST_ASSERT_EQUAL_UINT8(0, caps.proto);
    TEST_ASSERT_FALSE(caps.hasFileGet);
    TEST_ASSERT_FALSE(caps.gpsKnown);
    TEST_ASSERT_FALSE(caps.hasGps);
    TEST_ASSERT_EQUAL_STRING("", caps.fw);

    // uint32 overflow saturation path (2^32 wraps to 0 without saturation, saturates to 255/true).
    TEST_ASSERT_TRUE(C5UartMarkers::parsePorkCapsLine(
        "pork_caps|proto=4294967296|file_get=4294967296|gps=1|fw=ok", &caps));
    TEST_ASSERT_EQUAL_UINT8(255, caps.proto);
    TEST_ASSERT_TRUE(caps.hasFileGet);
    TEST_ASSERT_TRUE(caps.gpsKnown);
    TEST_ASSERT_TRUE(caps.hasGps);
    TEST_ASSERT_EQUAL_STRING("ok", caps.fw);

    // Reusing `caps` with a legacy line omitting gps= must clear prior gpsKnown/hasGps state.
    TEST_ASSERT_TRUE(C5UartMarkers::parsePorkCapsLine(
        "pork_caps|proto=1|file_get=0|fw=legacy", &caps));
    TEST_ASSERT_FALSE(caps.gpsKnown);
    TEST_ASSERT_FALSE(caps.hasGps);
    TEST_ASSERT_EQUAL_STRING("legacy", caps.fw);
}

void test_shouldStartC5GpsForwarding_skipsWhenLocalGpsActive(void) {
    // Independent local GPS running on Serial2 (not paused) -> never start C5 GPS forwarding.
    TEST_ASSERT_FALSE(C5UartMarkers::shouldStartC5GpsForwarding(true, false, false, false, false));
    TEST_ASSERT_FALSE(C5UartMarkers::shouldStartC5GpsForwarding(true, false, true, false, false));
    TEST_ASSERT_FALSE(C5UartMarkers::shouldStartC5GpsForwarding(true, false, true, true, false));
    TEST_ASSERT_FALSE(C5UartMarkers::shouldStartC5GpsForwarding(true, false, true, true, true));
}

void test_shouldStartC5GpsForwarding_skipsWhenCapsAdvertisesNoGps(void) {
    // Explicitly advertised gps=0 -> skip regardless of local GPS state.
    TEST_ASSERT_FALSE(C5UartMarkers::shouldStartC5GpsForwarding(false, false, true, true, false));
    TEST_ASSERT_FALSE(C5UartMarkers::shouldStartC5GpsForwarding(true, true, true, true, false));
}

void test_shouldStartC5GpsForwarding_allowsLegacyAndGpsCapableWhenNoLocalGps(void) {
    // Local GPS disabled or paused for pin conflict, and C5 did not advertise gps=0.
    TEST_ASSERT_TRUE(C5UartMarkers::shouldStartC5GpsForwarding(false, false, false, false, false));
    TEST_ASSERT_TRUE(C5UartMarkers::shouldStartC5GpsForwarding(true, true, false, false, false));
    TEST_ASSERT_TRUE(C5UartMarkers::shouldStartC5GpsForwarding(true, true, true, false, false));
    TEST_ASSERT_TRUE(C5UartMarkers::shouldStartC5GpsForwarding(true, true, true, true, true));
    TEST_ASSERT_TRUE(C5UartMarkers::shouldStartC5GpsForwarding(false, false, true, true, true));
    // Stale gpsKnown=true with capsValid=false must not suppress fallback.
    TEST_ASSERT_TRUE(C5UartMarkers::shouldStartC5GpsForwarding(false, false, false, true, false));
}

void test_pinOverlapAndCapLoraProtection(void) {
    // Concurrent EXT14 C5 (G5/G6) + CapLoRa GPS (G15/G13) do not overlap.
    TEST_ASSERT_FALSE(C5UartMarkers::hasPinOverlap(5, 6, 15, 13));
    // Grove defaults overlap regardless of TX/RX order.
    TEST_ASSERT_TRUE(C5UartMarkers::hasPinOverlap(1, 2, 1, 2));
    TEST_ASSERT_TRUE(C5UartMarkers::hasPinOverlap(2, 1, 1, 2));
    // Single-pair overlap isolation (a1==b1, a1==b2, a2==b1, a2==b2).
    TEST_ASSERT_TRUE(C5UartMarkers::hasPinOverlap(13, 5, 13, 15));
    TEST_ASSERT_TRUE(C5UartMarkers::hasPinOverlap(13, 5, 15, 13));
    TEST_ASSERT_TRUE(C5UartMarkers::hasPinOverlap(5, 13, 13, 15));
    TEST_ASSERT_TRUE(C5UartMarkers::hasPinOverlap(5, 13, 15, 13));

    // CapLoRa pin protection when C5 enabled on EXT14 G5/G6.
    TEST_ASSERT_TRUE(C5UartMarkers::isCapLoraPinClaimedByC5(true, 5, 6, 5));
    TEST_ASSERT_TRUE(C5UartMarkers::isCapLoraPinClaimedByC5(true, 5, 6, 6));
    TEST_ASSERT_FALSE(C5UartMarkers::isCapLoraPinClaimedByC5(true, 5, 6, 13));
    TEST_ASSERT_FALSE(C5UartMarkers::isCapLoraPinClaimedByC5(true, 5, 6, 3));
    // Disabled C5 never claims CapLoRa pins.
    TEST_ASSERT_FALSE(C5UartMarkers::isCapLoraPinClaimedByC5(false, 5, 6, 5));
    TEST_ASSERT_FALSE(C5UartMarkers::isCapLoraPinClaimedByC5(false, 5, 6, 6));
    // Grove C5 (G2/G1) does not claim CapLoRa SX1262 pins.
    TEST_ASSERT_FALSE(C5UartMarkers::isCapLoraPinClaimedByC5(true, 2, 1, 5));
    TEST_ASSERT_FALSE(C5UartMarkers::isCapLoraPinClaimedByC5(true, 2, 1, 6));
}

int main(int argc, char** argv) {
    UNITY_BEGIN();

    RUN_TEST(test_isHandshakeCapturedLine_detectsSubstring);
    RUN_TEST(test_isHandshakeCompleteLine_legacy);
    RUN_TEST(test_isHandshakeCompleteLine_projectZero_taskFinished);
    RUN_TEST(test_isHandshakeCompleteLine_projectZero_cleanupComplete);
    RUN_TEST(test_isHandshakeCompleteLine_projectZero_attackComplete_variants);
    RUN_TEST(test_isHandshakeCompleteLine_doesNotMatchOtherAttacks);

    RUN_TEST(test_logReplay_success_captureThenFinish);
    RUN_TEST(test_logReplay_skipExistingFile_thenFinish_countsAsFailed);
    RUN_TEST(test_logReplay_failure_noCapture_thenFinish_failed);
    RUN_TEST(test_logReplay_timeout_noCompletionMarker_notDone);

    RUN_TEST(test_parsePorkCapsLine_withGpsDisabled);
    RUN_TEST(test_parsePorkCapsLine_withGpsEnabled);
    RUN_TEST(test_parsePorkCapsLine_legacyOmitsGps);
    RUN_TEST(test_parsePorkCapsLine_rejectsInvalidAndHandlesEdges);
    RUN_TEST(test_shouldStartC5GpsForwarding_skipsWhenLocalGpsActive);
    RUN_TEST(test_shouldStartC5GpsForwarding_skipsWhenCapsAdvertisesNoGps);
    RUN_TEST(test_shouldStartC5GpsForwarding_allowsLegacyAndGpsCapableWhenNoLocalGps);
    RUN_TEST(test_pinOverlapAndCapLoraProtection);

    return UNITY_END();
}

