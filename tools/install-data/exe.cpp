/* Downwell.exe: the runner trig table and constants (STRG).

   STRG (tools/export-smoke-trig.py, then install-table-headers.py's
   convert_program): the runner's SSE cos/sin paths at 0x74b638 and
   0x74b7f8 read a 64x4 binary64 table at 0x877630 and constants from
   .rdata; the section holds the table and the distinct constants in the
   order the two paths first read them. */
#ifndef INSTALL_AMIGA
#include <stdint.h>
#include <string.h>
#endif
extern "C" {
#include "exe.h"
}
#define DOWNWELL_INSTALLED_TABLES
#include "core/SmokeTrig.h"

namespace {

/* .text and .rdata, from the PE section headers. */
struct Image {
    struct Mapped { u32 base, length, raw; } s[16];
    u32 n;
};

int image_read(File* f, const Image& image, u32 address, void* out, u32 bytes)
{
    for (u32 i = 0; i < image.n; ++i) {
        const Image::Mapped& m = image.s[i];
        if (m.base <= address && address - m.base <= m.length && bytes <= m.length - (address - m.base))
            return io_seek(f, m.raw + address - m.base) && io_read(f, out, bytes) ? 1 : dw_fail("cannot read Downwell.exe");
    }
    return dw_fail("Downwell.exe lacks the runner trig code");
}

int image_open(File* f, Image& image)
{
    u8 h[1024];
    REQUIRE(f->size >= sizeof h && io_seek(f, 0) && io_read(f, h, sizeof h) && h[0] == 'M' && h[1] == 'Z',
            "Downwell.exe is not a Windows program");
    const u32 pe = rd_le32(h + 60);
    REQUIRE(pe <= sizeof h - 24 - 96 && !memcmp(h + pe, "PE\0\0", 4), "Downwell.exe is not a Windows program");
    const u32 optional = pe + 24, count = rd_le16(h + pe + 6);
    const u32 sections = optional + rd_le16(h + pe + 20), base = rd_le32(h + optional + 28);
    REQUIRE(count <= 16 && sections + 40 * count <= sizeof h, "Downwell.exe has unexpected sections");
    image.n = count;
    for (u32 i = 0; i < count; ++i) {
        const u8* s = h + sections + 40 * i;
        image.s[i].base = base + rd_le32(s + 12);
        image.s[i].length = rd_le32(s + 16);
        image.s[i].raw = rd_le32(s + 20);
    }
    return 1;
}

/* Each SSE instruction of the two paths that reads a constant: its address,
   where its disp32 points and how many binary64 lanes it reads, in program
   order (cosine path, then sine). The disp32 sits 4 bytes in (prefix,
   0f, opcode, modrm) and is checked against the code. */
struct ConstantRead { u32 at, address, lanes; };
const ConstantRead READS[] = {
    {0x74b638, 0x871510, 1}, {0x74b644, 0x871518, 1}, {0x74b654, 0x871530, 1}, {0x74b660, 0x871520, 2},
    {0x74b67d, 0x871500, 2}, {0x74b698, 0x871538, 1}, {0x74b6bd, 0x8714e0, 2}, {0x74b702, 0x8714f0, 2},
    {0x74b70e, 0x8714d0, 2},
    {0x74b7f8, 0x8715c0, 1}, {0x74b804, 0x8715c8, 1}, {0x74b814, 0x8715e0, 1}, {0x74b820, 0x8715d0, 2},
    {0x74b83d, 0x8715b0, 2}, {0x74b858, 0x8715e8, 1}, {0x74b87d, 0x871590, 2}, {0x74b8c2, 0x8715a0, 2},
    {0x74b8ce, 0x871580, 2},
};
const u32 TABLE = 0x877630;
enum { CONSTANTS_MAX = 32 };

/* Native-order copies the trig program reads (SmokeTrig.h's installed form). */
struct Trig {
    std::uint32_t table[64][4][2];
    std::uint32_t constants[CONSTANTS_MAX][2];
    u32 count;
};

int read_trig(Context* c, Trig& t)
{
    File f;
    Image image;
    TRY(ctx_open(c, "Downwell.exe", &f));
    int ok = image_open(&f, image);
    u8 b[2048];
    if (ok) ok = image_read(&f, image, TABLE, b, sizeof b);
    for (u32 i = 0; ok && i < 256; ++i) {
        t.table[i / 4][i % 4][0] = rd_le32(b + 8 * i + 4);
        t.table[i / 4][i % 4][1] = rd_le32(b + 8 * i);
    }
    t.count = 0;
    for (u32 i = 0; ok && i < sizeof READS / sizeof READS[0]; ++i) {
        u8 code[8], v[16];
        ok = image_read(&f, image, READS[i].at, code, 8) && image_read(&f, image, READS[i].address, v, 16);
        if (ok && rd_le32(code + 4) != READS[i].address) ok = dw_fail("Downwell.exe's trig code is not the expected one");
        for (u32 lane = 0; ok && lane < READS[i].lanes; ++lane) {
            const std::uint32_t high = rd_le32(v + 8 * lane + 4), low = rd_le32(v + 8 * lane);
            u32 k = 0;
            while (k < t.count && (t.constants[k][0] != high || t.constants[k][1] != low)) ++k;
            if (k < t.count) continue;
            if (t.count == CONSTANTS_MAX) { ok = dw_fail("too many trig constants"); break; }
            t.constants[k][0] = high; t.constants[k][1] = low;
            ++t.count;
        }
    }
    io_close(&f);
    if (ok && t.count != downwell::smoke_trig_detail::smokeTrigConstants_count)
        ok = dw_fail("Downwell.exe's trig constants do not match the game");
    return ok;
}

int trig_section(Context* c, const Trig& t)
{
    Section s;
    sec_init(&s);
    Buf* table = sec_table(&s);
    Buf* constants = sec_table(&s);
    for (u32 i = 0; i < 256; ++i) { buf_u32(table, t.table[i / 4][i % 4][0]); buf_u32(table, t.table[i / 4][i % 4][1]); }
    for (u32 i = 0; i < t.count; ++i) { buf_u32(constants, t.constants[i][0]); buf_u32(constants, t.constants[i][1]); }
    Buf* out = tables_add(&c->tables, "STRG");
    const int ok = out && sec_finish(&s, out);
    sec_free(&s);
    return ok;
}

} // namespace

extern "C" int stage_exe(Context* c)
{
    Trig* t = (Trig*)dw_alloc(sizeof(Trig));
    if (!t) return 0;
    const int ok = read_trig(c, *t) && trig_section(c, *t);
    dw_free(t);
    return ok;
}
