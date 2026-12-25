#include <cwchar>
namespace warppulse::wp {
const wchar_t* strncasecmp_wrapper(const wchar_t* haystack,
 const wchar_t* needle) {
 if (needle == nullptr || *needle == L'\0') {
 return haystack;
 }
 return std::wcsstr(haystack, needle);
}
}
