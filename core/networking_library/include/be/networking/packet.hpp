#ifndef BE_NETWORKING_PACKET_HPP
#define BE_NETWORKING_PACKET_HPP

/* ============================================================================
 * Basicengine - networking: bounds-checked packet writer / reader
 * ----------------------------------------------------------------------------
 * Wire format:
 *   - Fixed-size integers: little-endian.
 *   - Varints: LEB128 (7 bits/byte, MSB = continuation). Signed uses ZigZag.
 *   - Strings: varuint length + UTF-8 bytes.
 *   - Quantized floats: [min, max] -> [0, 2^bits - 1].
 *   - Bit packing: LSB-first, bit 0 written first.
 *
 * Every read/write checks bounds. On overflow, `ok()` becomes false and the
 * operation is a no-op. Callers should check `ok()` after critical writes.
 * ========================================================================== */

#include "platform/export.h"

#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>

namespace be {
namespace networking {

class BE_API PacketWriter {
public:
    explicit PacketWriter(size_t capacity = 1400);
    PacketWriter(uint8_t* externalBuffer, size_t capacity);

    PacketWriter(const PacketWriter&) = delete;
    PacketWriter& operator=(const PacketWriter&) = delete;

    // ---- Byte-aligned fixed-size writes ---------------------------------
    bool writeU8(uint8_t v);
    bool writeU16(uint16_t v);
    bool writeU32(uint32_t v);
    bool writeU64(uint64_t v);
    bool writeI32(int32_t v);
    bool writeF32(float v);
    bool writeF64(double v);

    // ---- Bulk ------------------------------------------------------------
    bool writeBytes(const void* data, size_t len);
    bool writeString(const std::string& s);

    // ---- Varints ---------------------------------------------------------
    bool writeVarUint(uint64_t v);
    bool writeVarInt(int64_t v);

    // ---- Quantized floats ------------------------------------------------
    bool writeQuantizedFloat(float v, float min, float max, int bits);

    // ---- Bit packing -----------------------------------------------------
    bool writeBits(uint64_t v, int bits);
    bool alignToByte();

    // ---- Inspection ------------------------------------------------------
    bool   ok() const { return m_ok; }
    size_t byteSize() const { return (m_bitsWritten + 7) / 8; }
    size_t bitSize()  const { return m_bitsWritten; }
    const uint8_t* data() const;

    std::vector<uint8_t> takeData();
    void reset();

private:
    std::vector<uint8_t> m_owned;
    uint8_t*             m_extBuffer = nullptr;
    size_t               m_capacity  = 0;
    size_t               m_bitsWritten = 0;
    bool                 m_ok = true;

    uint8_t* mutableBuffer();
    bool ensureCapacity(size_t totalBits);
    bool requireByteAligned();
};

class BE_API PacketReader {
public:
    PacketReader(const uint8_t* data, size_t size);

    PacketReader(const PacketReader&) = delete;
    PacketReader& operator=(const PacketReader&) = delete;

    // ---- Byte-aligned fixed-size reads ----------------------------------
    uint8_t  readU8();
    uint16_t readU16();
    uint32_t readU32();
    uint64_t readU64();
    int32_t  readI32();
    float    readF32();
    double   readF64();

    // ---- Bulk ------------------------------------------------------------
    bool readBytes(void* out, size_t len);
    bool readString(std::string& out);

    // ---- Varints ---------------------------------------------------------
    uint64_t readVarUint();
    int64_t  readVarInt();

    // ---- Quantized floats ------------------------------------------------
    float readQuantizedFloat(float min, float max, int bits);

    // ---- Bit packing -----------------------------------------------------
    uint64_t readBits(int bits);
    bool     alignToByte();

    // ---- Inspection ------------------------------------------------------
    bool   ok()  const { return m_ok; }
    bool   eof() const { return m_bitsRead >= m_size * 8; }
    size_t remainingBytes() const;
    size_t bitPosition() const { return m_bitsRead; }

    void reset() { m_bitsRead = 0; m_ok = true; }

private:
    const uint8_t* m_data = nullptr;
    size_t         m_size = 0;
    size_t         m_bitsRead = 0;
    bool           m_ok = true;

    bool ensureBits(size_t bitCount);
    bool requireByteAligned();
};

} // namespace networking
} // namespace be

#endif // BE_NETWORKING_PACKET_HPP
