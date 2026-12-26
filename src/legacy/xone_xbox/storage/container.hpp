// Windows.Xbox.Storage.ConnectedStorageContainer.
#pragma once
#include "storage/queue.hpp"

namespace nue::legacy::xone::xbox::storage {

struct IContainer;
class Container final : public XboxObject<Container, Interface<IContainer>> {
public:
    static constexpr const char* kName = "Windows.Xbox.Storage.ConnectedStorageContainer";
    static constexpr Guid kIids[] = {kIidNotKnown};
    explicit Container(std::u16string name);
    HResult SubmitUpdatesAsync(X64Context& c, void* blobs, void* names_to_delete, void** out);   // IMapView<String, IBuffer>, IIterable<String>; either may be null
    HResult GetAsync(X64Context& c, void* names, void** out);                                    // IIterable<String>
private:
    const std::u16string name_;
};

}  // namespace nue::legacy::xone::xbox::storage
