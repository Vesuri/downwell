#ifndef DOWNWELL_AMIGA_CLEAR_BANK_H
#define DOWNWELL_AMIGA_CLEAR_BANK_H
#include <cstdint>
#include "core/DwapPack.h"
#include <cstring>
#include "core/LevelUpgradeArt.h"
// Copy selected already-planar records from the Fast/host pack to a bounded
// Chip bank. Caller owns DMA/blitter retirement; source and target must not
// overlap. All validation completes before the first destination write.
struct AmigaClearBank {
    static unsigned word(const std::uint8_t* p) { return downwell::readBE16(p); }
    static std::uint32_t longword(const std::uint8_t* p) { return downwell::readBE32(p); }
    static void putLong(std::uint8_t* p, std::uint32_t value) {
        p[0] = value >> 24; p[1] = value >> 16; p[2] = value >> 8; p[3] = value;
    }
    static unsigned build(const std::uint8_t* source, unsigned size,
            const unsigned* offers, unsigned offerCount,
            std::uint8_t* target, unsigned capacity, unsigned area = 1, unsigned level = 1,
            const unsigned char* owned = nullptr, bool outlined = false,
            bool preparedHeadings = false, bool preparedBorders = false, // optional 23-entry source inventory
            bool flashSlot = false) {
        std::uint32_t sourceCount;
        if (!target || (offerCount && !offers) || offerCount > 4 ||
            !downwell::DwapPack::header(source, size, sourceCount))
            return 0;
        const unsigned stageLabel = downwell::levelClearStageLabel(area, level);
        if (!stageLabel) return 0;
        // Exported DWAP directories are strictly ordered. Validate once,
        // then merge the selected keys instead of rescanning the full pack
        // for every title, icon and text variant on a 68000.
        for (unsigned i = 1; i < sourceCount; ++i)
            if (longword(source + 20 + (i-1)*24) >= longword(source + 20 + i*24)) return 0;
        unsigned ids[41] = {stageLabel, 64001}, frames[41] = {}, count = 2;
        if (area == 2 && level == 3) { // C1.1: the slice's end screen texts
            ids[count++] = 64700;
            ids[count++] = 64701;
        }
        if (preparedHeadings) {
            if (!outlined) return 0;
            const unsigned titles[] = {stageLabel, 64001u};
            for (unsigned id : titles)
                for (unsigned frame = 2; frame <= 7; ++frame) {
                    ids[count] = id; frames[count++] = frame;
                }
        }
        for (unsigned selectedArea = area; selectedArea <= area + 1; ++selectedArea) {
            ids[count] = downwell::levelBorderSprite(selectedArea); frames[count++] = 7;
            ids[count] = downwell::levelBorderSprite(selectedArea); frames[count++] = 13;
            if (preparedBorders) {
                ids[count] = downwell::levelBorderSprite(selectedArea); frames[count++] = 263;
                ids[count] = downwell::levelBorderSprite(selectedArea); frames[count++] = 269;
            }
        }
        for (unsigned i = 0; i < offerCount; ++i) {
            const unsigned sprite = downwell::levelUpgradeSprite(offers[i]);
            if (!sprite) return 0;
            const unsigned name = downwell::levelUpgradeNameLabel(offers[i],
                owned && offers[i] < 23 ? owned[offers[i]] : 0);
            if (!name) return 0;
            const unsigned bundle[] = {sprite, name, 64300 + offers[i]};
            for (unsigned id : bundle) {
                // W1.44: an upgrade's frame 1 is its HUD icon, drawn once taken.
                const unsigned last = id >= 64000 ? (outlined ? 2u : 1u) : offers[i] < 23 ? 2u : 1u;
                for (unsigned frame = preparedHeadings && id >= 64000 ? 1u : 0u; frame < last; ++frame) {
                    bool found = false;
                    for (unsigned j = 0; j < count; ++j) found |= ids[j] == id && frames[j] == frame;
                    if (!found) { ids[count] = id; frames[count++] = frame; }
                }
            }
        }
        // W1.48: one mask-only record for the level-up flash, its data last
        // and sized for the largest frame; setFlash() rewrites it in place.
        unsigned flashBytes = 0;
        if (flashSlot) {
            for (unsigned i = 0; i < sourceCount; ++i) {
                const auto* r = source + 20 + i * 24;
                if (word(r) != flashId) continue;
                if (word(r + 14) != 3) return 0;
                const unsigned plane = word(r + 12) / 8 * word(r + 10);
                if (plane > flashBytes) flashBytes = plane;
            }
            if (!flashBytes) return 0;
            ids[count] = flashId; frames[count++] = 0;
        }
        // Renderer lookup is binary search over (resource ID, frame), not
        // selection order. Sort the small directory before locating payloads.
        for (unsigned i = 1; i < count; ++i) {
            const unsigned id = ids[i], frame = frames[i];
            unsigned j = i;
            while (j && (ids[j - 1] > id || (ids[j - 1] == id && frames[j - 1] > frame))) {
                ids[j] = ids[j - 1]; frames[j] = frames[j - 1]; --j;
            }
            ids[j] = id; frames[j] = frame;
        }
        const std::uint8_t* records[41] = {};
        unsigned bytes = 20 + count * 24;
        if (bytes > capacity) return 0;
        unsigned sourceIndex = 0;
        for (unsigned i = 0; i < count; ++i) {
            const std::uint32_t key = (std::uint32_t(ids[i]) << 16) | frames[i];
            while (sourceIndex < sourceCount && longword(source + 20 + sourceIndex*24) < key) ++sourceIndex;
            if (sourceIndex < sourceCount && longword(source + 20 + sourceIndex*24) == key)
                records[i] = source + 20 + sourceIndex*24;
            const auto* record = records[i];
            if (!record || word(record + 14) != 3) return 0;
            const unsigned offset = longword(record + 16), length = longword(record + 20);
            const unsigned width = word(record + 8), height = word(record + 10), strideBits = word(record + 12);
            if (!width || !height || strideBits < width || (strideBits & 15) ||
                length != (strideBits / 8) * height * 3u ||
                offset < 20 + sourceCount * 24 || offset > size || length > size - offset ||
                length > capacity - bytes) return 0;
            bytes += ids[i] == flashId && flashSlot ? 0 : length;
        }
        if (flashBytes > capacity - bytes) return 0;
        bytes += flashBytes;
        std::memcpy(target, source, 20);
        putLong(target + 8, count);
        unsigned cursor = 20 + count * 24;
        for (unsigned i = 0; i < count; ++i) {
            const auto* record = records[i];
            auto* output = target + 20 + i * 24;
            std::memcpy(output, record, 24);
            const unsigned offset = longword(record + 16), length = longword(record + 20);
            if (ids[i] == flashId && flashSlot) {
                // The mask plane follows the two colour planes.
                const unsigned plane = length / 3;
                output[14] = 0; output[15] = 1;
                putLong(output + 16, bytes - flashBytes); putLong(output + 20, plane);
                std::memcpy(target + bytes - flashBytes, source + offset + 2 * plane, plane);
                std::memset(target + bytes - flashBytes + plane, 0, flashBytes - plane);
                continue;
            }
            putLong(output + 16, cursor);
            std::memcpy(target + cursor, source + offset, length);
            cursor += length;
        }
        return bytes;
    }
    static constexpr unsigned flashId = 113; // sprFxLevelUp
    // Replace the flash slot's frame with the source's: its geometry and its
    // mask plane (format 1). The caller drains blits that read the slot.
    static bool setFlash(std::uint8_t* bank, unsigned bankBytes,
            const std::uint8_t* source, unsigned size, unsigned frame) {
        std::uint32_t count, sourceCount;
        if (!downwell::DwapPack::header(bank, bankBytes, count) ||
            !downwell::DwapPack::header(source, size, sourceCount)) return false;
        std::uint8_t* slot = nullptr;
        for (unsigned i = 0; i < count && !slot; ++i)
            if (word(bank + 20 + i * 24) == flashId && word(bank + 20 + i * 24 + 14) == 1) slot = bank + 20 + i * 24;
        const auto* r = downwell::DwapPack::find(source, source + size, flashId, frame);
        if (!slot || !r || word(r + 14) != 3) return false;
        const unsigned offset = longword(slot + 16), at = longword(r + 16);
        const unsigned plane = word(r + 12) / 8 * word(r + 10);
        if (offset > bankBytes || plane > bankBytes - offset || longword(r + 20) != plane * 3 ||
            at > size || plane * 3 > size - at) return false;
        std::memcpy(slot + 2, r + 2, 12); // frame, origin, size and stride
        putLong(slot + 20, plane);
        std::memcpy(bank + offset, source + at + 2 * plane, plane);
        return true;
    }
};
#endif
