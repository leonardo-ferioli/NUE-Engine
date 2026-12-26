// Windows.Xbox.ApplicationModel.Store.Product: the shop. Without a connection it cannot say what the profile may do nor sell anything: its operations fail as such.
#include "module.hpp"
#include "support/object.hpp"

namespace nue::legacy::xone::xbox::store {
namespace {
struct IProductStatics;
class Product final : public XboxObject<Product, Interface<IProductStatics>> {
public:
    static constexpr const char* kName = "Windows.Xbox.ApplicationModel.Store.Product";
    static constexpr Guid kIids[] = {{0x76EFB705, 0xBDD4, 0x4F6A, {0x8D, 0x89, 0xA9, 0x51, 0x1D, 0x40, 0xAF, 0xE7}}};
    Product() {
        Interface<IProductStatics>::vtable = vtable_partial<Interface<IProductStatics>, 24, NUE_XONE_IINSPECTABLE(Product), &Product::ShowAsync, &Product::ShowAsync, Unseen{}, Unseen{}, Unseen{},
                                                            &Product::CheckPrivilegeAsync, Unseen{}, &Product::add_ProductPurchased, &Product::remove_ProductPurchased>("IProductStatics");
    }
    // Two screens of the shop (what each one shows is not known), for a user and a product.
    HResult ShowAsync(void*, HString, void** out) { return fail_later(async_action(), kNoConnection, out); }
    HResult CheckPrivilegeAsync(void*, uint32_t, bool, HString, void** out) {
        return fail_later(async_operation("enum(Windows.Xbox.ApplicationModel.Store.PrivilegeCheckResult;u4)", "Windows.Xbox.ApplicationModel.Store.PrivilegeCheckResult"), kNoConnection, out);
    }
    HResult add_ProductPurchased(void* handler, int64_t* token) { return purchased_.add(handler, token); }
    HResult remove_ProductPurchased(int64_t token) { return purchased_.remove(token); }
private:
    EventList purchased_;
};
}  // namespace
void add_product() { add_class<Product>(); }
}  // namespace nue::legacy::xone::xbox::store
