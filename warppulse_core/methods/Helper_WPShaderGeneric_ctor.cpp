#include <cstdint>
#include <cstring>
#include <new>
namespace warppulse::wp {
void VectorAssignFill(uint64_t** controlBlock, uint64_t count, uint64_t fillValue);
namespace {
constexpr void* kWpShaderGenericVtable[1] = {nullptr};
uint64_t* AllocSelfLinkedListSentinel(size_t bytes) {
 auto* node = static_cast<uint64_t*>(operator new(bytes));
 const auto addr = reinterpret_cast<uint64_t>(node);
 node[0] = addr;
 node[1] = addr;
 return node;
}
uint64_t* AllocTreeSentinel(size_t bytes) {
 auto* node = static_cast<uint64_t*>(operator new(bytes));
 const auto addr = reinterpret_cast<uint64_t>(node);
 node[0] = addr;
 node[1] = addr;
 node[2] = addr;
 *reinterpret_cast<uint16_t*>(node + 3) = 0x0101u;
 return node;
}
}
void* WPShaderGeneric_ctor(void* self) {
 auto* p = static_cast<uint64_t*>(self);
 p[0] = reinterpret_cast<uint64_t>(kWpShaderGenericVtable);
 *reinterpret_cast<uint32_t*>(p + 1) = 0;
 p[2] = 0;
 p[3] = 0;
 uint64_t* s1 = AllocSelfLinkedListSentinel(0x20);
 p[2] = reinterpret_cast<uint64_t>(s1);
 p[4] = 0;
 p[5] = 0;
 p[6] = 0;
 p[7] = 7;
 p[8] = 8;
 *reinterpret_cast<uint32_t*>(p + 1) = 0x3F800000u;
 VectorAssignFill(reinterpret_cast<uint64_t**>(p + 4), 0x10u, p[2]);
 *reinterpret_cast<uint32_t*>(p + 9) = 0;
 p[10] = 0;
 p[11] = 0;
 uint64_t* s2 = AllocSelfLinkedListSentinel(0x40);
 p[10] = reinterpret_cast<uint64_t>(s2);
 p[12] = 0;
 p[13] = 0;
 p[14] = 0;
 p[15] = 7;
 p[16] = 8;
 *reinterpret_cast<uint32_t*>(p + 9) = 0x3F800000u;
 VectorAssignFill(reinterpret_cast<uint64_t**>(p + 12), 0x10u, p[10]);
 *reinterpret_cast<uint32_t*>(p + 0x11) = 0;
 p[0x12] = 0;
 p[0x13] = 0;
 uint64_t* s3 = AllocSelfLinkedListSentinel(0x28);
 p[0x12] = reinterpret_cast<uint64_t>(s3);
 p[0x14] = 0;
 p[0x15] = 0;
 p[0x16] = 0;
 p[0x17] = 7;
 p[0x18] = 8;
 *reinterpret_cast<uint32_t*>(p + 0x11) = 0x3F800000u;
 const uint64_t s3Addr = p[0x12];
 auto* buckets = static_cast<uint64_t*>(operator new(0x80));
 p[0x14] = reinterpret_cast<uint64_t>(buckets);
 p[0x15] = reinterpret_cast<uint64_t>(buckets + 0x10);
 p[0x16] = reinterpret_cast<uint64_t>(buckets + 0x10);
 for (size_t i = 0; i < 0x10; ++i) {
 buckets[i] = s3Addr;
 }
 p[0x19] = 0;
 p[0x1A] = 0;
 p[0x19] = reinterpret_cast<uint64_t>(AllocTreeSentinel(0xA0));
 p[0x1B] = 0;
 p[0x1C] = 0;
 *reinterpret_cast<uint32_t*>(p + 0x1D) = 0;
 p[0x1E] = 0;
 *reinterpret_cast<uint32_t*>(p + 0x1F) = 0;
 p[0x20] = 0;
 *reinterpret_cast<uint32_t*>(p + 0x21) = 0;
 p[0x22] = 0;
 *reinterpret_cast<uint32_t*>(p + 0x23) = 0;
 p[0x24] = 0;
 *reinterpret_cast<uint32_t*>(p + 0x25) = 0;
 p[0x26] = 0;
 *reinterpret_cast<uint32_t*>(p + 0x27) = 0;
 p[0x28] = 0;
 p[0x29] = 0;
 p[0x2A] = 0;
 std::memset(p + 0x2B, 0, 0);
 p[0x5B] = 0;
 p[0x5C] = 0;
 p[0x5D] = 0;
 p[0x5C] = reinterpret_cast<uint64_t>(AllocTreeSentinel(0x30));
 for (size_t i = 0x5E; i <= 0x6C; ++i) {
 p[i] = 0;
 }
 *reinterpret_cast<uint32_t*>(p + 0x6D) = 0xE0u;
 *reinterpret_cast<uint8_t*>(p + 0x6E) = 0;
 *reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(p) + 0x374) = 0;
 *reinterpret_cast<uint32_t*>(p + 0x6F) = 0;
 p[0x70] = 0;
 *reinterpret_cast<uint32_t*>(p + 0x71) = 0xFFFFFFFFu;
 return self;
}
}
