/**
 * test_feed_findframe.cpp
 *
 * Unit tests for the Controller Feed::findFrame() logic.
 * Extracts the findFrame algorithm with a test-local RingBuffer instance.
 *
 * Requirements covered: 17.1, 17.2, 17.3, 17.4, 17.5
 *
 * Compile:
 *   g++ -std=c++17 -I../../Perse-Common/test -o test_feed_findframe test_feed_findframe.cpp && ./test_feed_findframe
 */

#include "freertos_mock.h"
#include <cstring>
#include <cstdlib>
#include <algorithm>
#include <vector>

// --- Stub ESP log macros to no-ops ---
#define ESP_LOGD(tag, fmt, ...) ((void)0)
#define ESP_LOGE(tag, fmt, ...) ((void)0)

// =============================================================================
// Inline RingBuffer implementation (from Perse-Common/src/RingBuffer.h/.cpp)
// =============================================================================

class RingBuffer {
public:
    RingBuffer(size_t capacity) : size(capacity + 1) {
        buffer = static_cast<uint8_t*>(malloc(size));
    }

    ~RingBuffer() {
        free(buffer);
    }

    size_t writeAvailable() {
        if (end >= beginning) return size + beginning - end - 1;
        else return beginning - end - 1;
    }

    size_t readAvailable() {
        if (end >= beginning) return end - beginning;
        else return size + end - beginning;
    }

    size_t read(uint8_t* destination, size_t n) {
        n = std::min(n, readAvailable());
        if (n == 0) return 0;

        if (end > beginning) {
            memcpy(destination, buffer + beginning, n);
        } else {
            size_t first = std::min(size - beginning, n);
            memcpy(destination, buffer + beginning, first);
            memcpy(destination + first, buffer, n - first);
        }

        beginning = (beginning + n) % size;
        return n;
    }

    size_t write(uint8_t* source, size_t n) {
        n = std::min(n, writeAvailable());
        if (n == 0) return 0;

        if (beginning > end) {
            memcpy(buffer + end, source, n);
        } else {
            size_t first = std::min(size - end, n);
            memcpy(buffer + end, source, first);
            memcpy(buffer, source + first, n - first);
        }

        end = (end + n) % size;
        return n;
    }

    template<typename T>
    const T* peek(size_t offset = 0) {
        if (offset + sizeof(T) > readAvailable()) return nullptr;

        size_t startPos = (beginning + offset) % size;
        size_t endPos = startPos + sizeof(T);

        if (endPos <= size) {
            return reinterpret_cast<const T*>(buffer + startPos);
        }

        size_t firstPart = size - startPos;
        memcpy(peekBuf, buffer + startPos, firstPart);
        memcpy(peekBuf + firstPart, buffer, sizeof(T) - firstPart);
        return reinterpret_cast<const T*>(peekBuf);
    }

    size_t skip(size_t n) {
        n = std::min(n, readAvailable());
        if (n == 0) return 0;
        beginning = (beginning + n) % size;
        return n;
    }

    void clear() {
        beginning = end = 0;
    }

private:
    size_t size;
    size_t beginning = 0;
    size_t end = 0;
    uint8_t* buffer;
    uint8_t peekBuf[64];
};

// =============================================================================
// Constants from DriveInfo.h / DriveInfo.cpp
// =============================================================================

#define FEED_ENV_LEN 8
const uint8_t FrameHeader[FEED_ENV_LEN] = { 0x18, 0x20, 0x55, 0xf2, 0x5a, 0xc0, 0x4d, 0xaa };
const uint8_t FrameTrailer[FEED_ENV_LEN] = { 0x42, 0x2c, 0xd9, 0xe3, 0xff, 0xa0, 0x11, 0x01 };
const uint8_t FrameSizeShift[4] = { 2, 3, 1, 0 };

// Use a test-friendly RxBufSize (same proportional logic but smaller for testing)
constexpr size_t RxBufSize = 512;

// =============================================================================
// Inlined findFrame logic (extracted from Feed.cpp)
//
// NOTE: The original firmware runs on ESP32 (32-bit) where sizeof(size_t) == 4.
// On a 64-bit host, we use a fixed FrameSizeBytes = 4 to match the on-wire format.
// =============================================================================

static constexpr size_t FrameSizeBytes = 4; // ESP32 sizeof(size_t)

static bool findFrame(RingBuffer& rxBuf) {
    if (rxBuf.readAvailable() < sizeof(FrameHeader)) return false;

    // Search for frame header
    size_t bytesRead = 0;
    size_t bytesMatched = 0;
    for (; bytesRead < rxBuf.readAvailable(); bytesRead++) {
        uint8_t byte = *rxBuf.peek<uint8_t>(bytesRead);

        if (byte == FrameHeader[bytesMatched]) {
            bytesMatched++;
            if (bytesMatched == sizeof(FrameHeader)) {
                bytesRead++;
                break;
            }
        } else {
            bytesMatched = 0;
        }
    }

    // Clear buffer if header isn't found
    if (bytesMatched != sizeof(FrameHeader)) {
        size_t size = rxBuf.readAvailable();
        rxBuf.clear();
        ESP_LOGD("Feed", "Couldn't find frame header. Skipping %zu bytes", size);
        return false;
    }

    // Skip bytes preceding header
    if (bytesRead - bytesMatched != 0) {
        rxBuf.skip(bytesRead - bytesMatched);
        ESP_LOGD("Feed", "Found header. Skipping %zu bytes", bytesRead - bytesMatched);
    }

    // Needs at least 8 more bytes to continue (frame size + frame size confirmation)
    if (rxBuf.readAvailable() < sizeof(FrameHeader) + FrameSizeBytes * 2) {
        return false;
    }

    // Read frame size (4 bytes, little-endian)
    uint8_t frameSizeRaw[4];
    for (int i = 0; i < 4; i++) {
        frameSizeRaw[i] = *rxBuf.peek<uint8_t>(sizeof(FrameHeader) + i);
    }
    uint32_t frameSize = 0;
    memcpy(&frameSize, frameSizeRaw, 4);

    // Clear buffer if frame is malformed
    if (frameSize >= RxBufSize) {
        ESP_LOGD("Feed", "Frame size yuge: %u", frameSize);
        rxBuf.clear();
        return false;
    }

    // Read shifted frame size
    uint8_t frameShiftedSizeRaw[4];
    for (int i = 0; i < 4; i++) {
        frameShiftedSizeRaw[i] = *rxBuf.peek<uint8_t>(sizeof(FrameHeader) + FrameSizeBytes + i);
    }

    // Reject if shifted size doesn't match size when shifted
    for (int i = 0; i < 4; i++) {
        if (frameShiftedSizeRaw[FrameSizeShift[i]] != frameSizeRaw[i]) {
            ESP_LOGD("Feed", "Frame checksum doesn't match");
            rxBuf.skip(sizeof(FrameHeader));
            return false;
        }
    }

    // Abort if rest of frame is missing
    if (rxBuf.readAvailable() < frameSize + sizeof(FrameHeader) + sizeof(FrameTrailer) + FrameSizeBytes * 2) {
        return false;
    }

    // Search for frame trailer
    size_t endOffset = frameSize + sizeof(FrameHeader) + FrameSizeBytes * 2;
    for (bytesMatched = 0; bytesMatched < sizeof(FrameTrailer); bytesMatched++) {
        uint8_t byte = *rxBuf.peek<uint8_t>(endOffset + bytesMatched);
        if (byte != FrameTrailer[bytesMatched]) break;
    }

    // Clear whole frame if trailer isn't found at expected offset
    if (bytesMatched != sizeof(FrameTrailer)) {
        rxBuf.skip(endOffset + sizeof(FrameTrailer));
        ESP_LOGD("Feed", "Trailer mismatch. Clearing %zu bytes", endOffset + sizeof(FrameTrailer));
        return false;
    }

    return true;
}

// =============================================================================
// Helper: build a valid frame and write it to a buffer
// =============================================================================

static std::vector<uint8_t> buildValidFrame(const uint8_t* payload, uint32_t payloadSize) {
    std::vector<uint8_t> frame;

    // Header
    frame.insert(frame.end(), FrameHeader, FrameHeader + FEED_ENV_LEN);

    // Frame size (4 bytes, little-endian) — matches ESP32 sizeof(size_t) == 4
    uint8_t sizeRaw[4];
    memcpy(sizeRaw, &payloadSize, 4);
    frame.insert(frame.end(), sizeRaw, sizeRaw + 4);

    // Shifted size (checksum): rearrange sizeRaw bytes according to FrameSizeShift
    // FrameSizeShift = {2, 3, 1, 0} means: shiftedFrame[shift[i]] = sizeRaw[i]
    uint8_t shiftedSize[4] = {0};
    for (int i = 0; i < 4; i++) {
        shiftedSize[FrameSizeShift[i]] = sizeRaw[i];
    }
    frame.insert(frame.end(), shiftedSize, shiftedSize + 4);

    // Payload data
    frame.insert(frame.end(), payload, payload + payloadSize);

    // Trailer
    frame.insert(frame.end(), FrameTrailer, FrameTrailer + FEED_ENV_LEN);

    return frame;
}

// =============================================================================
// Tests
// =============================================================================

/**
 * Requirement 17.1: WHEN a complete valid frame is in the RingBuffer,
 * findFrame SHALL return true and leave the buffer positioned at the start
 * of the frame header.
 */
void test_complete_valid_frame_found() {
    RingBuffer rxBuf(RxBufSize);

    uint8_t payload[] = { 0xDE, 0xAD, 0xBE, 0xEF, 0x01, 0x02, 0x03, 0x04 };
    auto frame = buildValidFrame(payload, sizeof(payload));

    rxBuf.write(frame.data(), frame.size());

    size_t availBefore = rxBuf.readAvailable();
    bool result = findFrame(rxBuf);

    ASSERT(result == true);

    // Buffer should still be positioned at the start of the frame header
    // (findFrame does not consume the frame, just validates it)
    ASSERT(rxBuf.readAvailable() == availBefore);

    // Verify the first bytes are the frame header
    for (size_t i = 0; i < FEED_ENV_LEN; i++) {
        const uint8_t* b = rxBuf.peek<uint8_t>(i);
        ASSERT(b != nullptr);
        ASSERT(*b == FrameHeader[i]);
    }
}

/**
 * Requirement 17.2: WHEN only a partial header is present in the RingBuffer,
 * findFrame SHALL return false and not consume any data.
 */
void test_partial_header_returns_false() {
    RingBuffer rxBuf(RxBufSize);

    // Write only first 4 bytes of the 8-byte header (partial)
    uint8_t partial[4] = { 0x18, 0x20, 0x55, 0xf2 };
    rxBuf.write(partial, sizeof(partial));

    size_t availBefore = rxBuf.readAvailable();
    bool result = findFrame(rxBuf);

    ASSERT(result == false);
    // Buffer should not have consumed any data (less than sizeof(FrameHeader))
    ASSERT(rxBuf.readAvailable() == availBefore);
}

/**
 * Requirement 17.3: WHEN garbage bytes precede a valid frame header,
 * findFrame SHALL skip the garbage and find the header.
 */
void test_garbage_before_valid_frame_skipped() {
    RingBuffer rxBuf(RxBufSize);

    // Write some garbage bytes first
    uint8_t garbage[] = { 0x00, 0xFF, 0x42, 0x13, 0x37 };
    rxBuf.write(garbage, sizeof(garbage));

    // Then write a complete valid frame
    uint8_t payload[] = { 0xAA, 0xBB, 0xCC, 0xDD };
    auto frame = buildValidFrame(payload, sizeof(payload));
    rxBuf.write(frame.data(), frame.size());

    bool result = findFrame(rxBuf);

    ASSERT(result == true);

    // After findFrame, buffer should be positioned at header (garbage skipped)
    for (size_t i = 0; i < FEED_ENV_LEN; i++) {
        const uint8_t* b = rxBuf.peek<uint8_t>(i);
        ASSERT(b != nullptr);
        ASSERT(*b == FrameHeader[i]);
    }
}

/**
 * Requirement 17.4: WHEN the frame size field indicates a size >= RxBufSize,
 * findFrame SHALL clear the buffer and return false.
 */
void test_frame_size_too_large_clears_buffer() {
    RingBuffer rxBuf(RxBufSize);

    // Build a frame manually with an oversized frame size field
    std::vector<uint8_t> frame;

    // Header
    frame.insert(frame.end(), FrameHeader, FrameHeader + FEED_ENV_LEN);

    // Frame size: set to RxBufSize (which is >= RxBufSize, should be rejected)
    uint32_t bigSize = RxBufSize;
    uint8_t sizeRaw[4];
    memcpy(sizeRaw, &bigSize, 4);
    frame.insert(frame.end(), sizeRaw, sizeRaw + 4);

    // Shifted size (valid checksum — size check happens first anyway)
    uint8_t shiftedSize[4] = {0};
    for (int i = 0; i < 4; i++) {
        shiftedSize[FrameSizeShift[i]] = sizeRaw[i];
    }
    frame.insert(frame.end(), shiftedSize, shiftedSize + 4);

    rxBuf.write(frame.data(), frame.size());

    bool result = findFrame(rxBuf);

    ASSERT(result == false);
    // Buffer should be cleared
    ASSERT(rxBuf.readAvailable() == 0);
}

/**
 * Requirement 17.5: WHEN the shifted size checksum does not match the
 * original size, findFrame SHALL reject the frame and continue searching.
 */
void test_shifted_size_mismatch_rejects() {
    RingBuffer rxBuf(RxBufSize);

    // Build a frame with a valid header but incorrect shifted size checksum
    std::vector<uint8_t> badFrame;

    // Header
    badFrame.insert(badFrame.end(), FrameHeader, FrameHeader + FEED_ENV_LEN);

    // Frame size: small valid size (4 bytes little-endian)
    uint32_t payloadSize = 8;
    uint8_t sizeRaw[4];
    memcpy(sizeRaw, &payloadSize, 4);
    badFrame.insert(badFrame.end(), sizeRaw, sizeRaw + 4);

    // Shifted size: deliberately wrong (all 0xFF instead of correct permutation)
    uint8_t badShifted[4] = { 0xFF, 0xFF, 0xFF, 0xFF };
    badFrame.insert(badFrame.end(), badShifted, badShifted + 4);

    rxBuf.write(badFrame.data(), badFrame.size());

    bool result = findFrame(rxBuf);

    ASSERT(result == false);

    // After checksum mismatch, findFrame skips sizeof(FrameHeader) bytes
    // and returns false. The buffer should have been partially consumed.
    ASSERT(rxBuf.readAvailable() == badFrame.size() - sizeof(FrameHeader));
}

/**
 * Additional test: verify that after checksum mismatch on first frame,
 * a valid second frame can still be found on next call.
 */
void test_mismatch_then_valid_frame_found() {
    RingBuffer rxBuf(RxBufSize);

    // First: a bad frame (header + valid size + wrong shifted size)
    std::vector<uint8_t> badFrame;
    badFrame.insert(badFrame.end(), FrameHeader, FrameHeader + FEED_ENV_LEN);
    uint32_t payloadSize = 4;
    uint8_t sizeRaw[4];
    memcpy(sizeRaw, &payloadSize, 4);
    badFrame.insert(badFrame.end(), sizeRaw, sizeRaw + 4);
    uint8_t badShifted[4] = { 0xFF, 0xFF, 0xFF, 0xFF };
    badFrame.insert(badFrame.end(), badShifted, badShifted + 4);

    // Then: a valid frame
    uint8_t payload[] = { 0x01, 0x02, 0x03, 0x04 };
    auto goodFrame = buildValidFrame(payload, sizeof(payload));

    // Write both to buffer
    rxBuf.write(badFrame.data(), badFrame.size());
    rxBuf.write(goodFrame.data(), goodFrame.size());

    // First call: rejects bad frame (skips its header)
    bool result1 = findFrame(rxBuf);
    ASSERT(result1 == false);

    // Second call: should find the valid frame
    // (the bad frame's remaining bytes don't contain the header pattern,
    //  but the good frame's header follows)
    bool result2 = findFrame(rxBuf);
    ASSERT(result2 == true);

    // Verify positioned at the good frame's header
    for (size_t i = 0; i < FEED_ENV_LEN; i++) {
        const uint8_t* b = rxBuf.peek<uint8_t>(i);
        ASSERT(b != nullptr);
        ASSERT(*b == FrameHeader[i]);
    }
}

// =============================================================================
// Main
// =============================================================================

int main() {
    printf("=== Feed findFrame Tests ===\n");

    RUN_TEST(test_complete_valid_frame_found);
    RUN_TEST(test_partial_header_returns_false);
    RUN_TEST(test_garbage_before_valid_frame_skipped);
    RUN_TEST(test_frame_size_too_large_clears_buffer);
    RUN_TEST(test_shifted_size_mismatch_rejects);
    RUN_TEST(test_mismatch_then_valid_frame_found);

    TEST_SUMMARY();
}
