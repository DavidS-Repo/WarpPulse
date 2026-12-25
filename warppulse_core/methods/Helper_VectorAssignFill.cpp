#include <cstdint>
#include <new>
#include <stdexcept>
namespace warppulse::wp {
void VectorTailFill(void* begin, void* end, const void* fillValue);
[[noreturn]] static void VectorAssignThrowLength() {
 throw std::length_error("warppulse::wp::VectorAssignFill: length out of range");
}
[[noreturn]] static void VectorAssignThrowAlloc() {
 throw std::length_error("warppulse::wp::VectorAssignFill: allocation failure");
}
void VectorAssignFill(uint64_t** controlBlock, uint64_t count, uint64_t fillValue) {
 uint64_t* begin = controlBlock[0];
 uint64_t* end = controlBlock[1];
 int64_t byteDiff = static_cast<int64_t>(reinterpret_cast<uintptr_t>(end))
 - static_cast<int64_t>(reinterpret_cast<uintptr_t>(begin));
 uint64_t currentCount = static_cast<uint64_t>(byteDiff >> 3);
 if (count <= currentCount) {
 VectorTailFill(begin, end, &fillValue);
 return;
 }
 if (count > 0x1FFFFFFFFFFFFFFFull) {
 VectorAssignThrowLength();
 }
 uint64_t bytes = count * 8;
 uint64_t* buf = nullptr;
 if (bytes < 0x1000) {
 buf = (bytes == 0) ? nullptr
 : reinterpret_cast<uint64_t*>(operator new(bytes));
 } else {
 if (bytes + 0x27 <= bytes) {
 VectorAssignThrowLength();
 }
 void* raw = operator new(bytes + 0x27);
 if (raw == nullptr) {
 VectorAssignThrowAlloc();
 }
 buf = reinterpret_cast<uint64_t*>(
 (reinterpret_cast<uintptr_t>(raw) + 0x27) & ~static_cast<uintptr_t>(0x1F));
 reinterpret_cast<void**>(buf)[-1] = raw;
 }
 if (currentCount != 0) {
 void* oldBegin = controlBlock[0];
 void* toFree = oldBegin;
 if (0xFFF < currentCount * 8) {
 toFree = *reinterpret_cast<void**>(reinterpret_cast<uintptr_t>(oldBegin) - 8);
 if (0x1F < (reinterpret_cast<uintptr_t>(oldBegin) - 8 -
 reinterpret_cast<uintptr_t>(toFree))) {
 VectorAssignThrowAlloc();
 }
 }
 operator delete(toFree);
 }
 uint64_t* newEnd = buf + count;
 controlBlock[0] = buf;
 controlBlock[1] = newEnd;
 controlBlock[2] = newEnd;
 for (uint64_t* p = buf; p != newEnd; ++p) {
 *p = fillValue;
 }
}
}
