#include "be/networking/packet.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace be {
namespace networking {

// Wire format writes explicit LE integers; these sizes must match the
// fixed-width types we serialize into.
static_assert(sizeof(float)  == 4, "PacketWriter F32 requires 32-bit float");
static_assert(sizeof(double) == 8, "PacketWriter F64 requires 32-bit double");

// ============================================================================
// PacketWriter
// ============================================================================

PacketWriter::PacketWriter(size_t capacity) : m_capacity(capacity) {
    m_owned.resize(capacity, 0);
}

PacketWriter::PacketWriter(uint8_t* externalBuffer, size_t capacity)
    : m_extBuffer(externalBuffer), m_capacity(capacity) {
    if (m_extBuffer) std::memset(m_extBuffer, 0, m_capacity);
}

uint8_t* PacketWriter::mutableBuffer() {
    return m_extBuffer ? m_extBuffer : m_owned.data();
}

const uint8_t* PacketWriter::data() const {
    return m_extBuffer ? m_extBuffer : m_owned.data();
}

bool PacketWriter::ensureCapacity(size_t totalBits) {
    if (!m_ok) return false;
    const size_t bytesNeeded = (totalBits + 7) / 8;
    if (bytesNeeded > m_capacity) {
        m_ok = false;
        return false;
    }
    if (!m_extBuffer && m_owned.size() < bytesNeeded) {
        m_owned.resize(bytesNeeded, 0);
    }
    return true;
}

bool PacketWriter::requireByteAligned() {
    if (!m_ok) return false;
    if ((m_bitsWritten % 8) != 0) {
        m_ok = false;
        return false;
    }
    return true;
}

bool PacketWriter::writeU8(uint8_t v) {
    if (!requireByteAligned()) return false;
    if (!ensureCapacity(m_bitsWritten + 8)) return false;
    mutableBuffer()[m_bitsWritten / 8] = v;
    m_bitsWritten += 8;
    return true;
}

bool PacketWriter::writeU16(uint16_t v) {
    return writeU8(static_cast<uint8_t>(v & 0xFFu))
        && writeU8(static_cast<uint8_t>((v >> 8) & 0xFFu));
}

bool PacketWriter::writeU32(uint32_t v) {
    return writeU16(static_cast<uint16_t>(v & 0xFFFFu))
        && writeU16(static_cast<uint16_t>((v >> 16) & 0xFFFFu));
}

bool PacketWriter::writeU64(uint64_t v) {
    return writeU32(static_cast<uint32_t>(v & 0xFFFFFFFFu))
        && writeU32(static_cast<uint32_t>((v >> 32) & 0xFFFFFFFFu));
}

bool PacketWriter::writeI32(int32_t v) {
    return writeU32(static_cast<uint32_t>(v));
}

bool PacketWriter::writeF32(float v) {
    uint32_t bits = 0;
    std::memcpy(&bits, &v, sizeof(bits));
    return writeU32(bits);
}

bool PacketWriter::writeF64(double v) {
    uint64_t bits = 0;
    std::memcpy(&bits, &v, sizeof(bits));
    return writeU64(bits);
}

bool PacketWriter::writeBytes(const void* data_, size_t len) {
    if (!requireByteAligned()) return false;
    if (len == 0) return true;
    if (!data_) { m_ok = false; return false; }
    const size_t totalBits = m_bitsWritten + len * 8;
    if (!ensureCapacity(totalBits)) return false;
    std::memcpy(mutableBuffer() + m_bitsWritten / 8, data_, len);
    m_bitsWritten = totalBits;
    return true;
}

bool PacketWriter::writeString(const std::string& s) {
    if (!writeVarUint(static_cast<uint64_t>(s.size()))) return false;
    if (s.empty()) return true;
    return writeBytes(s.data(), s.size());
}

bool PacketWriter::writeVarUint(uint64_t v) {
    if (!requireByteAligned()) return false;
    do {
        uint8_t b = static_cast<uint8_t>(v & 0x7Fu);
        v >>= 7;
        if (v != 0) b |= 0x80u;
        if (!writeU8(b)) return false;
    } while (v != 0);
    return true;
}

bool PacketWriter::writeVarInt(int64_t v) {
    const uint64_t zz = (static_cast<uint64_t>(v) << 1)
                      ^ static_cast<uint64_t>(v >> 63);
    return writeVarUint(zz);
}

bool PacketWriter::writeQuantizedFloat(float v, float min, float max, int bits) {
    if (bits < 1 || bits > 32) { m_ok = false; return false; }
    if (!(max > min))         { m_ok = false; return false; }

    float clamped = v;
    if (clamped < min) clamped = min;
    if (clamped > max) clamped = max;

    const float norm = (clamped - min) / (max - min);
    const uint64_t maxInt = (bits == 32) ? 0xFFFFFFFFULL
                                         : ((1ULL << bits) - 1ULL);
    const uint64_t q = static_cast<uint64_t>(
        norm * static_cast<float>(maxInt) + 0.5f);
    return writeBits(q, bits);
}

bool PacketWriter::writeBits(uint64_t v, int bits) {
    if (!m_ok) return false;
    if (bits < 0 || bits > 64) { m_ok = false; return false; }
    if (bits == 0) return true;
    if (!ensureCapacity(m_bitsWritten + static_cast<size_t>(bits))) return false;

    uint8_t* buf = mutableBuffer();
    for (int i = 0; i < bits; ++i) {
        const size_t bitIdx  = m_bitsWritten + static_cast<size_t>(i);
        const size_t byteIdx = bitIdx / 8;
        const int    bitOff  = static_cast<int>(bitIdx % 8);
        if ((v >> i) & 1ULL) {
            buf[byteIdx] |= static_cast<uint8_t>(1u << bitOff);
        } else {
            buf[byteIdx] &= static_cast<uint8_t>(~(1u << bitOff));
        }
    }
    m_bitsWritten += static_cast<size_t>(bits);
    return true;
}

bool PacketWriter::alignToByte() {
    if (!m_ok) return false;
    const size_t rem = m_bitsWritten % 8;
    if (rem == 0) return true;
    const int pad = static_cast<int>(8 - rem);
    return writeBits(0, pad);
}

std::vector<uint8_t> PacketWriter::takeData() {
    if (m_extBuffer) {
        std::vector<uint8_t> out(m_extBuffer, m_extBuffer + byteSize());
        m_bitsWritten = 0;
        m_ok = true;
        std::memset(m_extBuffer, 0, m_capacity);
        return out;
    }
    std::vector<uint8_t> out = std::move(m_owned);
    m_bitsWritten = 0;
    m_ok = true;
    m_owned.clear();
    return out;
}

void PacketWriter::reset() {
    m_bitsWritten = 0;
    m_ok = true;
    if (!m_extBuffer) {
        std::fill(m_owned.begin(), m_owned.end(), 0);
    } else {
        std::memset(m_extBuffer, 0, m_capacity);
    }
}

// ============================================================================
// PacketReader
// ============================================================================

PacketReader::PacketReader(const uint8_t* data_, size_t size)
    : m_data(data_), m_size(size) {}

bool PacketReader::ensureBits(size_t bitCount) {
    if (!m_ok) return false;
    if (!m_data) { m_ok = false; return false; }
    const size_t totalBits = m_size * 8;
    if (m_bitsRead > totalBits) { m_ok = false; return false; }
    if (bitCount > totalBits - m_bitsRead) { m_ok = false; return false; }
    return true;
}

bool PacketReader::requireByteAligned() {
    if (!m_ok) return false;
    if ((m_bitsRead % 8) != 0) { m_ok = false; return false; }
    return true;
}

uint8_t PacketReader::readU8() {
    if (!requireByteAligned()) return 0;
    if (!ensureBits(8)) return 0;
    const uint8_t v = m_data[m_bitsRead / 8];
    m_bitsRead += 8;
    return v;
}

uint16_t PacketReader::readU16() {
    const uint16_t lo = readU8();
    const uint16_t hi = readU8();
    return static_cast<uint16_t>(lo | (hi << 8));
}

uint32_t PacketReader::readU32() {
    const uint32_t lo = readU16();
    const uint32_t hi = readU16();
    return lo | (hi << 16);
}

uint64_t PacketReader::readU64() {
    const uint64_t lo = readU32();
    const uint64_t hi = readU32();
    return lo | (hi << 32);
}

int32_t PacketReader::readI32() {
    return static_cast<int32_t>(readU32());
}

float PacketReader::readF32() {
    const uint32_t bits = readU32();
    float v = 0.0f;
    std::memcpy(&v, &bits, sizeof(v));
    return v;
}

double PacketReader::readF64() {
    const uint64_t bits = readU64();
    double v = 0.0;
    std::memcpy(&v, &bits, sizeof(v));
    return v;
}

bool PacketReader::readBytes(void* out, size_t len) {
    if (!requireByteAligned()) return false;
    if (len == 0) return true;
    if (!out) { m_ok = false; return false; }
    if (!ensureBits(len * 8)) return false;
    std::memcpy(out, m_data + m_bitsRead / 8, len);
    m_bitsRead += len * 8;
    return true;
}

bool PacketReader::readString(std::string& out) {
    out.clear();
    const uint64_t len = readVarUint();
    if (!m_ok) return false;

    // Sanity cap: refuse absurd allocation.
    constexpr uint64_t MAX_STRING_BYTES = 1ULL << 20; // 1 MiB
    if (len > MAX_STRING_BYTES) { m_ok = false; return false; }
    if (len == 0) return true;

    if (!ensureBits(static_cast<size_t>(len) * 8)) return false;
    out.resize(static_cast<size_t>(len));
    std::memcpy(out.data(), m_data + m_bitsRead / 8, static_cast<size_t>(len));
    m_bitsRead += static_cast<size_t>(len) * 8;
    return true;
}

uint64_t PacketReader::readVarUint() {
    if (!requireByteAligned()) return 0;
    uint64_t out = 0;
    int shift = 0;
    for (int i = 0; i < 10; ++i) {
        const uint8_t b = readU8();
        if (!m_ok) return 0;
        if (shift >= 64) { m_ok = false; return 0; }
        // At shift == 63 only one bit remains; anything > 1 overflows.
        if (shift == 63 && (b & 0x7Fu) > 1u) { m_ok = false; return 0; }
        out |= static_cast<uint64_t>(b & 0x7Fu) << shift;
        if ((b & 0x80u) == 0) return out;
        shift += 7;
    }
    m_ok = false;   // more than 10 continuation bytes
    return 0;
}

int64_t PacketReader::readVarInt() {
    const uint64_t zz = readVarUint();
    return static_cast<int64_t>(zz >> 1) ^ -static_cast<int64_t>(zz & 1u);
}

float PacketReader::readQuantizedFloat(float min, float max, int bits) {
    if (bits < 1 || bits > 32) { m_ok = false; return min; }
    const uint64_t q = readBits(bits);
    if (!m_ok) return min;
    const uint64_t maxInt = (bits == 32) ? 0xFFFFFFFFULL
                                         : ((1ULL << bits) - 1ULL);
    const float norm = (maxInt > 0)
        ? static_cast<float>(q) / static_cast<float>(maxInt)
        : 0.0f;
    return min + norm * (max - min);
}

uint64_t PacketReader::readBits(int bits) {
    if (!m_ok) return 0;
    if (bits <= 0) return 0;
    if (bits > 64) { m_ok = false; return 0; }
    if (!ensureBits(static_cast<size_t>(bits))) return 0;

    uint64_t out = 0;
    for (int i = 0; i < bits; ++i) {
        const size_t bitIdx  = m_bitsRead + static_cast<size_t>(i);
        const size_t byteIdx = bitIdx / 8;
        const int    bitOff  = static_cast<int>(bitIdx % 8);
        if ((m_data[byteIdx] >> bitOff) & 1u) {
            out |= (1ULL << i);
        }
    }
    m_bitsRead += static_cast<size_t>(bits);
    return out;
}

bool PacketReader::alignToByte() {
    if (!m_ok) return false;
    const size_t rem = m_bitsRead % 8;
    if (rem == 0) return true;
    const int pad = static_cast<int>(8 - rem);
    (void)readBits(pad);
    return m_ok;
}

size_t PacketReader::remainingBytes() const {
    if (m_bitsRead >= m_size * 8) return 0;
    return m_size - (m_bitsRead / 8);
}

} // namespace networking
} // namespace be
