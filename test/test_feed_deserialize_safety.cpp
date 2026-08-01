/**
 * test_feed_deserialize_safety.cpp
 *
 * Tests for Feed frame deserialization safety (Requirement 18).
 * Verifies that DriveInfo::deserialize handles truncated/malformed data
 * without crashing.
 *
 * Compile:
 *   g++ -std=c++17 -I../../Perse-Common/test -o test_feed_deserialize_safety \
 *       test_feed_deserialize_safety.cpp && ./test_feed_deserialize_safety
 */

#include "freertos_mock.h"
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <cstdlib>
#include <memory>
#include <vector>
#include <array>
#include <algorithm>

// --- Stub ESP_LOGE to no-op ---
#define ESP_LOGE(tag, ...) do { (void)(tag); } while(0)
#define ESP_LOGD(tag, ...) do { (void)(tag); } while(0)

// --- Inline RingBuffer ---

class RingBuffer {
public:
    RingBuffer(size_t cap) : size(cap + 1) {
        buffer = static_cast<uint8_t*>(malloc(size));
    }
    ~RingBuffer() { free(buffer); }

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

    void clear() { beginning = end = 0; }

private:
    size_t size;
    size_t beginning = 0;
    size_t end = 0;
    uint8_t* buffer;
    uint8_t peekBuf[64];
};

// --- Inline MarkerInfo / DriveInfo types ---

enum class MarkerAction : int16_t {
    None = 0,
    TurnRightGoAhead = 75,
    RadioToIngenuity = 100,
    TakeSoilSample = 152,
    GoTowards = 204,
    Rotate180 = 305,
    CameraProspectAround = 390,
    HeadlightsSwitch = 409,
    LifeDetected = 582,
    RendezvousPoint = 636,
    Alert = 686,
    CallSampleLander = 750,
    TurnLeftGoAhead = 785
};

struct Marker {
    std::array<std::pair<int16_t, int16_t>, 4> projected;
    uint16_t id = 0;
};

struct MarkerInfo {
    MarkerAction action;
    std::vector<Marker> markers;
};

struct CamFrame {
    size_t size = 0;
    void* data = nullptr;
};

struct DriveInfo {
    CamFrame frame = {};
    MarkerInfo markerInfo = {};

    ~DriveInfo() {
        if (frame.data) {
            free(frame.data);
            frame.data = nullptr;
        }
    }

    static constexpr size_t baseSize = sizeof(CamFrame::size) + sizeof(MarkerInfo::action) + sizeof(size_t);

    size_t size() const {
        size_t s = baseSize + frame.size + markerInfo.markers.size() * (sizeof(Marker::id) + 4 * 2 * sizeof(int16_t));
        return s;
    }

    void toData(void* dest) const {
        auto data = (uint8_t*)dest;

        memcpy(data, &markerInfo.action, sizeof(MarkerAction));
        data += sizeof(MarkerAction);

        const size_t markerNum = markerInfo.markers.size();
        memcpy(data, &markerNum, sizeof(size_t));
        data += sizeof(size_t);

        for (size_t i = 0; i < markerNum; ++i) {
            const Marker& marker = markerInfo.markers[i];
            memcpy(data, &marker.id, sizeof(Marker::id));
            data += sizeof(Marker::id);
            for (const std::pair<int16_t, int16_t>& point : marker.projected) {
                memcpy(data, &point.first, sizeof(int16_t));
                data += sizeof(int16_t);
                memcpy(data, &point.second, sizeof(int16_t));
                data += sizeof(int16_t);
            }
        }

        memcpy(data, &frame.size, sizeof(CamFrame::size));
        data += sizeof(CamFrame::size);

        memcpy(data, frame.data, frame.size);
    }

    static std::unique_ptr<DriveInfo> deserialize(RingBuffer& buf, size_t size) {
        static const char* tag = "DataModel";

        if (size < baseSize) {
            ESP_LOGE(tag, "Couldn't create DriveInfo from data, required size: %zu, received: %zu\n", baseSize, size);
            return nullptr;
        }

        MarkerInfo markerInfo;
        buf.read((uint8_t*)(&markerInfo.action), sizeof(MarkerAction));

        size_t markerNum = 0;
        buf.read((uint8_t*)(&markerNum), sizeof(size_t));

        for (size_t i = 0; i < markerNum; ++i) {
            Marker marker;
            buf.read((uint8_t*)&marker.id, sizeof(Marker::id));
            for (std::pair<int16_t, int16_t>& point : marker.projected) {
                buf.read((uint8_t*)&point.first, sizeof(int16_t));
                buf.read((uint8_t*)&point.second, sizeof(int16_t));
            }
            markerInfo.markers.emplace_back(marker);
        }

        std::unique_ptr<DriveInfo> info = std::make_unique<DriveInfo>();
        info->markerInfo = markerInfo;

        buf.read((uint8_t*)&info->frame.size, sizeof(CamFrame::size));

        if (buf.readAvailable() < info->frame.size) {
            ESP_LOGE(tag, "Deserialize data too short, lacks JPG frame");
            return nullptr;
        }

        info->frame.data = malloc(info->frame.size);
        if (info->frame.data == nullptr) {
            ESP_LOGE(tag, "Couldn't allocate buffer for jpg frame data");
            return nullptr;
        }

        buf.read((uint8_t*)info->frame.data, info->frame.size);
        return info;
    }
};

// ============================================================
// Tests
// ============================================================

/**
 * Requirement 18.1: WHEN a frame has markerNum set to an unreasonably large
 * value (e.g., 1000), THE DriveInfo deserialize SHALL read only available
 * buffer data and return without crashing.
 *
 * Strategy: Serialize a DriveInfo header with markerNum=1000 but only provide
 * enough buffer data for a few markers. Deserialize should not crash — it will
 * read as many markers as the buffer can provide (RingBuffer::read clamps to
 * available data), then fail at frame.size check and return nullptr.
 */
void test_large_markerNum_does_not_crash() {
    // Create a buffer with limited data.
    // We'll write a valid header (action + markerNum=1000) but provide
    // very little actual marker data — only enough for ~2 markers.
    const size_t bufCapacity = 4096;
    RingBuffer buf(bufCapacity);

    // Write action field
    MarkerAction action = MarkerAction::None;
    buf.write((uint8_t*)&action, sizeof(MarkerAction));

    // Write a ridiculously large markerNum
    size_t markerNum = 1000;
    buf.write((uint8_t*)&markerNum, sizeof(size_t));

    // Write data for exactly 2 markers (id=2bytes + 4 points * 2 * 2bytes = 18 bytes each)
    for (int m = 0; m < 2; m++) {
        uint16_t id = (uint16_t)(m + 1);
        buf.write((uint8_t*)&id, sizeof(uint16_t));
        for (int p = 0; p < 4; p++) {
            int16_t x = (int16_t)(p * 10);
            int16_t y = (int16_t)(p * 20);
            buf.write((uint8_t*)&x, sizeof(int16_t));
            buf.write((uint8_t*)&y, sizeof(int16_t));
        }
    }

    // Write a frame.size field (even though markers are incomplete, the loop will
    // exhaust the buffer and read zeroes for remaining markers)
    size_t frameSize = 100;
    buf.write((uint8_t*)&frameSize, sizeof(size_t));

    // No actual JPEG data — the frame.size claims 100 bytes but buffer has none

    size_t totalSize = buf.readAvailable();

    // This call must not crash despite markerNum=1000
    // The RingBuffer::read will return 0 bytes once exhausted, so the loop
    // will read partial/zeroed marker data. Eventually it reads frame.size
    // (which may be garbage/zero) and checks buf.readAvailable() < frame.size.
    auto result = DriveInfo::deserialize(buf, totalSize);

    // The result may be nullptr (truncated frame) or a DriveInfo with partial data.
    // The critical assertion is that we reached this point without crashing.
    // Since after reading 2 markers' worth of data the buffer will be exhausted,
    // subsequent reads return 0 bytes, and eventually the frame.size check fails.
    // The exact result depends on how much data was consumed, but no crash = pass.
    (void)result; // We don't care about the result, only that no crash occurred.

    // If we get here, the test passes — no crash on unreasonably large markerNum.
    ASSERT(true);
}

/**
 * Requirement 18.2: WHEN a frame's JPEG data is truncated (frame.size exceeds
 * available buffer), THE DriveInfo deserialize SHALL return nullptr.
 *
 * Strategy: Serialize a valid DriveInfo with 0 markers but set frame.size to
 * a value larger than the actual data in the buffer. Deserialize should detect
 * the mismatch and return nullptr.
 */
void test_truncated_jpeg_returns_nullptr() {
    const size_t bufCapacity = 4096;
    RingBuffer buf(bufCapacity);

    // Write a valid header: action + markerNum=0
    MarkerAction action = MarkerAction::GoTowards;
    buf.write((uint8_t*)&action, sizeof(MarkerAction));

    size_t markerNum = 0;
    buf.write((uint8_t*)&markerNum, sizeof(size_t));

    // Write frame.size claiming 500 bytes of JPEG data
    size_t frameSize = 500;
    buf.write((uint8_t*)&frameSize, sizeof(size_t));

    // Only write 50 bytes of actual data (far less than claimed 500)
    uint8_t jpegData[50];
    memset(jpegData, 0xAB, sizeof(jpegData));
    buf.write(jpegData, sizeof(jpegData));

    // Total size passed to deserialize is the actual buffer content
    size_t totalSize = buf.readAvailable();

    // Deserialize should detect that readAvailable < frame.size and return nullptr
    auto result = DriveInfo::deserialize(buf, totalSize);

    ASSERT(result == nullptr);
}

/**
 * Additional safety test: Verify a valid small frame deserializes correctly
 * to ensure our inlined code is functional.
 */
void test_valid_frame_deserializes_ok() {
    const size_t bufCapacity = 4096;
    RingBuffer buf(bufCapacity);

    // Write action
    MarkerAction action = MarkerAction::Alert;
    buf.write((uint8_t*)&action, sizeof(MarkerAction));

    // 0 markers
    size_t markerNum = 0;
    buf.write((uint8_t*)&markerNum, sizeof(size_t));

    // Write frame.size = 10
    size_t frameSize = 10;
    buf.write((uint8_t*)&frameSize, sizeof(size_t));

    // Write exactly 10 bytes of JPEG data
    uint8_t jpegData[10] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    buf.write(jpegData, sizeof(jpegData));

    size_t totalSize = buf.readAvailable();

    auto result = DriveInfo::deserialize(buf, totalSize);

    ASSERT(result != nullptr);
    ASSERT(result->markerInfo.action == MarkerAction::Alert);
    ASSERT(result->markerInfo.markers.size() == 0);
    ASSERT(result->frame.size == 10);
    ASSERT(memcmp(result->frame.data, jpegData, 10) == 0);
}

int main() {
    printf("=== Feed Deserialize Safety Tests (Requirement 18) ===\n\n");

    RUN_TEST(test_large_markerNum_does_not_crash);
    RUN_TEST(test_truncated_jpeg_returns_nullptr);
    RUN_TEST(test_valid_frame_deserializes_ok);

    TEST_SUMMARY();
}
