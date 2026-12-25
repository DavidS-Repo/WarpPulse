#include <cstdint>
#include <stdexcept>
#include "warppulse_types.h"
#include "warppulse_registry.h"
namespace warppulse::wp {
void VectorAssignFill(uint64_t** controlBlock, uint64_t count, uint64_t fillValue);
[[noreturn]] static void ThrowInvalidHashBucketCount() {
 throw std::length_error("invalid hash bucket count");
}
void HandleRegistry_Grow(RegistryBase* registry, uint64_t requestedCount) {
 HandleRegistryNode* sentinel =
 reinterpret_cast<HandleRegistryNode*>(registry->listSentinel);
 uint32_t bitPos = 0x3f;
 while ((0x0FFFFFFFFFFFFFFFull >> bitPos) == 0) {
 --bitPos;
 }
 if ((1ULL << (static_cast<uint8_t>(bitPos) & 0x3f)) < requestedCount) {
 ThrowInvalidHashBucketCount();
 }
 uint64_t scan = (requestedCount - 1) | 1;
 uint32_t scanPos = 0x3f;
 if (scan != 0) {
 while ((scan >> scanPos) == 0) {
 --scanPos;
 }
 }
 const uint64_t newCount =
 1ULL << ((static_cast<int8_t>(scanPos) + 1) & 0x3f);
 VectorAssignFill(reinterpret_cast<uint64_t**>(&registry->bucketVecBegin),
 newCount * 2, reinterpret_cast<uint64_t>(sentinel));
 registry->bucketCount = newCount;
 registry->bucketMask = newCount - 1;
 BucketHeader* buckets = reinterpret_cast<BucketHeader*>(registry->bucketVecBegin);
 HandleRegistryNode* node =
 reinterpret_cast<HandleRegistryNode*>(sentinel->listLinkA);
 HandleRegistryNode* prev = nullptr;
 BucketHeader* hdr = nullptr;
joined:
 for (;;) {
 for (;;) {
 if (node == sentinel) {
 return;
 }
 prev = reinterpret_cast<HandleRegistryNode*>(node->listLinkA);
 const uint64_t hash =
 Fnv1aHash64(reinterpret_cast<const uint8_t*>(&node->key), 4);
 const uint64_t bucketIdx = registry->bucketMask & hash;
 hdr = &buckets[bucketIdx];
 if (hdr->field00 != registry->listSentinel) {
 break;
 }
 hdr->field00 = reinterpret_cast<uint64_t>(node);
 hdr->field08 = reinterpret_cast<uint64_t>(node);
 node = prev;
 }
 HandleRegistryNode* walk =
 reinterpret_cast<HandleRegistryNode*>(hdr->field08);
 if (node->key != walk->key) {
 for (;;) {
 if (reinterpret_cast<uint64_t>(walk) == hdr->field00) {
 HandleRegistryNode* next =
 reinterpret_cast<HandleRegistryNode*>(node->listLinkB);
 next->listLinkA = node->listLinkA;
 HandleRegistryNode* puVar5 =
 reinterpret_cast<HandleRegistryNode*>(prev->listLinkB);
 puVar5->listLinkA = reinterpret_cast<uint64_t>(walk);
 HandleRegistryNode* puVar6 =
 reinterpret_cast<HandleRegistryNode*>(walk->listLinkB);
 puVar6->listLinkA = reinterpret_cast<uint64_t>(node);
 walk->listLinkB = reinterpret_cast<uint64_t>(puVar5);
 prev->listLinkB = reinterpret_cast<uint64_t>(next);
 node->listLinkB = reinterpret_cast<uint64_t>(puVar6);
 hdr->field00 = reinterpret_cast<uint64_t>(node);
 node = prev;
 goto joined;
 }
 walk = reinterpret_cast<HandleRegistryNode*>(walk->listLinkB);
 if (node->key == walk->key) {
 HandleRegistryNode* matchedPrev =
 reinterpret_cast<HandleRegistryNode*>(walk->listLinkA);
 HandleRegistryNode* nodeNext =
 reinterpret_cast<HandleRegistryNode*>(node->listLinkB);
 nodeNext->listLinkA = node->listLinkA;
 HandleRegistryNode* puVar6 =
 reinterpret_cast<HandleRegistryNode*>(prev->listLinkB);
 puVar6->listLinkA = reinterpret_cast<uint64_t>(matchedPrev);
 HandleRegistryNode* puVar10 =
 reinterpret_cast<HandleRegistryNode*>(matchedPrev->listLinkB);
 puVar10->listLinkA = reinterpret_cast<uint64_t>(node);
 matchedPrev->listLinkB = reinterpret_cast<uint64_t>(puVar6);
 prev->listLinkB = reinterpret_cast<uint64_t>(nodeNext);
 node->listLinkB = reinterpret_cast<uint64_t>(puVar10);
 node = prev;
 break;
 }
 }
 } else {
 HandleRegistryNode* matchedPrev =
 reinterpret_cast<HandleRegistryNode*>(walk->listLinkA);
 if (matchedPrev != node) {
 HandleRegistryNode* next =
 reinterpret_cast<HandleRegistryNode*>(node->listLinkB);
 next->listLinkA = node->listLinkA;
 HandleRegistryNode* puVar5 =
 reinterpret_cast<HandleRegistryNode*>(prev->listLinkB);
 puVar5->listLinkA = reinterpret_cast<uint64_t>(matchedPrev);
 HandleRegistryNode* puVar6 =
 reinterpret_cast<HandleRegistryNode*>(matchedPrev->listLinkB);
 puVar6->listLinkA = reinterpret_cast<uint64_t>(node);
 matchedPrev->listLinkB = reinterpret_cast<uint64_t>(puVar5);
 prev->listLinkB = reinterpret_cast<uint64_t>(next);
 node->listLinkB = reinterpret_cast<uint64_t>(puVar6);
 }
 hdr->field08 = reinterpret_cast<uint64_t>(node);
 node = prev;
 }
 }
}
}
