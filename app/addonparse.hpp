#pragma once

#include <string>
#include <vector>

// The pure half of the addon manager: reading Stremio addon descriptors and
// building what is written back. No network and no UI, so it can be exercised
// on a PC. See addons.hpp for the part that talks to the API.
//
// A descriptor is {"manifest":{...},"transportUrl":"...","flags":{...}} -- the
// same shape in the account's collection and in the public catalog.
namespace stremio
{

// One catalog an addon publishes ("catalogs" in its manifest): a named list of
// titles of one type that can be asked for as it is.
struct AddonCatalog
{
    std::string type;  // "movie", "series", "anime", ...
    std::string id;
    std::string name;
};

struct AddonEntry
{
    std::string name, description, version, transportUrl;
    std::vector<std::string> types;      // "movie", "series", ...
    bool hasStream = false, hasSubtitles = false, hasMeta = false,
         hasCatalog = false;
    bool p2p = false;                    // serves torrents (behaviorHints.p2p)
    bool configurable = false;           // has a settings page on the web
    bool configRequired = false;         // useless until configured there
    bool adult = false;
    bool official = false;               // flags, from the account's collection
    bool isProtected = false;
    // The catalogs that can be browsed without any further input. Those that need
    // an extra (a search term, a mandatory genre) are left out: there is nothing to
    // show until someone supplies it.
    std::vector<AddonCatalog> catalogs;
    std::string raw;                     // the descriptor, verbatim
};

// Parses one descriptor. Fields come from the right nesting level (a catalog's
// "name" is not the addon's), so manifests with any key order are read right.
AddonEntry parseAddonDescriptor(const std::string& raw);

// The descriptor to WRITE for installing `e`: its manifest as published, its
// transport URL, and plain user flags (never "official"/"protected").
// "" when `e` carries no manifest.
std::string buildInstallDescriptor(const AddonEntry& e);

// {"authKey":...,"addons":[<raws>]} -- the body that replaces the collection.
std::string buildCollectionBody(const std::string& authKey,
                                const std::vector<std::string>& rawDescriptors);

// Position of the quote opening `key` at the given brace/bracket depth of `s`
// (1 = directly inside its outermost object), or npos.
size_t keyPos(const std::string& s, const char* key, int depth);

// The {...} object that is the value of the key found at `keyStart`.
std::string objectValue(const std::string& s, size_t keyStart);

} // namespace stremio
