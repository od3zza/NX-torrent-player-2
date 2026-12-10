#pragma once

#include <functional>
#include <string>
#include <vector>

#include "addonparse.hpp"

// The addon manager's side of the Stremio API: read the account's collection,
// browse the public catalog, install and remove. Every callback runs on the UI
// thread. The collection is replaced as a whole by the API, so a write always
// starts from a fresh read, keeps a backup first, and is verified afterwards --
// if the account ends up with fewer addons than it had, the old list is put back.
namespace stremio
{

struct AddonListResult
{
    bool ok = false;
    std::vector<AddonEntry> addons;
    std::string error;
};

struct AddonOpResult
{
    bool ok = false;
    std::string error;  // already worded for the user
};

// The account's installed addons, with their flags (official / protected).
void fetchInstalledAddonsAsync(const std::string& authKey,
                               std::function<void(AddonListResult)> done);

// Stremio's public addon catalog. Kept for the session; `refresh` re-downloads.
void fetchAddonCatalogAsync(bool refresh,
                            std::function<void(AddonListResult)> done);

// Adds `entry` (from the catalog) to the account.
void installAddonAsync(const std::string& authKey, const AddonEntry& entry,
                       std::function<void(AddonOpResult)> done);

// Removes the addon with this transport URL. Protected addons are refused.
void removeAddonAsync(const std::string& authKey, const std::string& transportUrl,
                      std::function<void(AddonOpResult)> done);

} // namespace stremio
