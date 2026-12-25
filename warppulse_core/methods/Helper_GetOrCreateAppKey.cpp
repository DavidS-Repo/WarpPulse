#include <cstdint>
namespace warppulse::wp {
extern uint64_t gAppKeyCounter;
namespace appkey_detail {
inline constexpr uint8_t kAppKeyPropertyId[16] = {
 0x11, 0xd7, 0xe0, 0x43, 0xea, 0x7b, 0x68, 0x4e,
 0xa0, 0x77, 0xe9, 0xd1, 0x1a, 0x76, 0x25, 0xf3,
};
struct AppObjectVtable {
 int (*getProperty)(void* appObject, const uint8_t* propertyId,
 void* descriptor, void* outKey);
 int (*setProperty)(void* appObject, const uint8_t* propertyId,
 void* descriptorOrSize, void* outKey);
};
}
uint64_t GetOrCreateAppKey(void* appObject) {
 uint64_t outBuffer[3] = {0, 0, 0};
 if (appObject == nullptr) {
 return 0;
 }
 uint32_t getDescriptor[2] = {8, 0};
 auto* vtable =
 *reinterpret_cast<appkey_detail::AppObjectVtable**>(appObject);
 const int hr = vtable->getProperty(appObject,
 appkey_detail::kAppKeyPropertyId,
 getDescriptor, outBuffer);
 if (hr < 0) {
 outBuffer[0] = gAppKeyCounter + 1;
 gAppKeyCounter = gAppKeyCounter + 1;
 vtable->setProperty(appObject, appkey_detail::kAppKeyPropertyId,
 reinterpret_cast<void*>(8), outBuffer);
 }
 return outBuffer[0];
}
}
