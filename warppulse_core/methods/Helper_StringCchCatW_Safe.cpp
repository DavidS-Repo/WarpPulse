#include <cstdint>
namespace warppulse::wp {
uint64_t StringCchCatW_Safe(wchar_t* dst, int64_t dstCch, const wchar_t* src) {
 constexpr uint64_t kMaxCch = 0x7FFFFFFEull;
 if (kMaxCch < static_cast<uint64_t>(dstCch - 1)) {
 return 0x80070057ull;
 }
 wchar_t* p = dst;
 int64_t rem = dstCch;
 while (rem != 0 && *p != L'\0') {
 ++p;
 --rem;
 }
 if (rem == 0) {
 return 0x80070057ull;
 }
 const int64_t curLen = dstCch - rem;
 int64_t avail = dstCch - curLen;
 wchar_t* dstCur = dst + curLen;
 const wchar_t* srcCur = src;
 int64_t maxCopy = static_cast<int64_t>(kMaxCch) - curLen;
 while (avail != 0 && maxCopy != 0 && *srcCur != L'\0') {
 *dstCur++ = *srcCur++;
 --avail;
 --maxCopy;
 }
 if (avail == 0) {
 *(dstCur - 1) = L'\0';
 return 0x8007007Aull;
 }
 *dstCur = L'\0';
 return 0ull;
}
}
