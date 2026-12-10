#include "addons.hpp"

#include <algorithm>
#include <cstdio>

#include <borealis/core/logger.hpp>
#include <borealis/core/thread.hpp>

#include "appdata.hpp"
#include "http.hpp"
#include "json.hpp"
#include "stremio.hpp"
#include "i18n.hpp"

namespace stremio
{
namespace
{
constexpr const char* kCollectionGet = "https://api.strem.io/api/addonCollectionGet";
constexpr const char* kCollectionSet = "https://api.strem.io/api/addonCollectionSet";
constexpr const char* kCatalogUrl    = "https://api.strem.io/addonscollection.json";

std::vector<AddonEntry> s_catalog;  // session cache, UI thread only
bool s_catalogLoaded = false;

std::string lower(std::string s)
{
    for (auto& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

// An answer from the API that says no: {"error":{"message":"..."}}.
bool apiFailed(const std::string& resp, std::string& err)
{
    if (resp.find("\"error\"") == std::string::npos) return false;
    err = json::str(resp, "message");
    if (err.empty()) err = "the Stremio API refused the request";
    return true;
}

// The account's collection as raw descriptors.
bool collectionGet(const std::string& authKey, std::vector<std::string>& raws,
                   std::string& err)
{
    std::string body = "{\"authKey\":\"" + json::escape(authKey) +
                       "\",\"update\":true}";
    std::string resp;
    if (!http::postJson(kCollectionGet, body, resp, err)) return false;
    if (apiFailed(resp, err)) return false;
    raws = json::objects(resp, "addons");
    return true;
}

bool collectionSet(const std::string& authKey,
                   const std::vector<std::string>& raws, std::string& err)
{
    std::string resp;
    if (!http::postJson(kCollectionSet, buildCollectionBody(authKey, raws), resp,
                        err))
        return false;
    return !apiFailed(resp, err);
}

// One copy of what the account had, kept until the next change.
void writeBackup(const std::vector<std::string>& raws)
{
    FILE* f = std::fopen(APPDATA_ADDONS_BACKUP, "wb");
    if (!f) return;
    std::fputc('[', f);
    for (size_t i = 0; i < raws.size(); i++)
    {
        if (i) std::fputc(',', f);
        std::fwrite(raws[i].data(), 1, raws[i].size(), f);
    }
    std::fputc(']', f);
    std::fclose(f);
}

bool hasUrl(const std::vector<std::string>& raws, const std::string& url)
{
    for (const auto& r : raws)
        if (parseAddonDescriptor(r).transportUrl == url) return true;
    return false;
}

// Writes `next`, then re-reads the account to make sure it kept it. If the
// account came back SMALLER than it was, `before` is written back so a
// misunderstood request can never cost the user their addons.
AddonOpResult applyChange(const std::string& authKey,
                          const std::vector<std::string>& before,
                          const std::vector<std::string>& next,
                          const std::string& url, bool expectPresent)
{
    AddonOpResult r;
    std::string err;
    if (!collectionSet(authKey, next, err))
    {
        r.error = err;
        return r;
    }

    std::vector<std::string> after;
    bool readBack = collectionGet(authKey, after, err);
    bool kept     = readBack && hasUrl(after, url) == expectPresent &&
                after.size() == next.size();
    if (kept)
    {
        r.ok = true;
        return r;
    }

    // Rolling back is for the account coming back SMALLER than it was meant to be
    // (a wipe), not for any mismatch: a remove is meant to shrink it by one.
    if (readBack && after.size() < std::min(before.size(), next.size()))
    {
        std::string e2;
        bool restored = collectionSet(authKey, before, e2);
        brls::Logger::error("[addons] change not kept ({} -> {} addons); restore {}",
                            before.size(), after.size(),
                            restored ? "ok" : "FAILED");
        r.error = restored ? tr("Stremio did not keep the change. Your addons were put back.")
                           : tr("Stremio did not keep the change and the restore failed. "
                                "A copy of your addons is in addons-backup.json.");
    }
    else
        r.error = readBack ? tr("Stremio did not keep the change.")
                           : tr("Could not confirm the change: ") + err;
    return r;
}
} // namespace

void fetchInstalledAddonsAsync(const std::string& authKey,
                               std::function<void(AddonListResult)> done)
{
    brls::async([authKey, done]() {
        AddonListResult r;
        std::vector<std::string> raws;
        if (!collectionGet(authKey, raws, r.error))
        {
            brls::sync([done, r]() { done(r); });
            return;
        }
        r.ok = true;
        for (const auto& raw : raws)
        {
            AddonEntry e = parseAddonDescriptor(raw);
            if (!e.transportUrl.empty()) r.addons.push_back(std::move(e));
        }
        brls::sync([done, r]() { done(r); });
    });
}

void fetchAddonCatalogAsync(bool refresh, std::function<void(AddonListResult)> done)
{
    if (s_catalogLoaded && !refresh)
    {
        AddonListResult r;
        r.ok     = true;
        r.addons = s_catalog;
        done(r);
        return;
    }

    brls::async([done]() {
        AddonListResult r;
        std::string body;
        if (!http::get(kCatalogUrl, body, r.error))
        {
            brls::sync([done, r]() { done(r); });
            return;
        }
        // The file is a bare array; json::objects wants a key to find it by.
        std::vector<std::string> raws = json::objects("{\"a\":" + body + "}", "a");
        r.ok = !raws.empty();
        if (!r.ok) r.error = tr("The catalog came back empty.");

        std::vector<std::string> seen;
        for (const auto& raw : raws)
        {
            AddonEntry e = parseAddonDescriptor(raw);
            if (e.transportUrl.empty() || e.name.empty()) continue;
            if (std::find(seen.begin(), seen.end(), e.transportUrl) != seen.end())
                continue;
            seen.push_back(e.transportUrl);
            r.addons.push_back(std::move(e));
        }
        std::sort(r.addons.begin(), r.addons.end(),
                  [](const AddonEntry& a, const AddonEntry& b) {
                      return lower(a.name) < lower(b.name);
                  });
        brls::Logger::info("[addons] catalog: {} addons", r.addons.size());
        brls::sync([done, r]() {
            if (r.ok)
            {
                s_catalog       = r.addons;
                s_catalogLoaded = true;
            }
            done(r);
        });
    });
}

void installAddonAsync(const std::string& authKey, const AddonEntry& entry,
                       std::function<void(AddonOpResult)> done)
{
    brls::async([authKey, entry, done]() {
        AddonOpResult r;
        std::string desc = buildInstallDescriptor(entry);
        std::vector<std::string> before;
        if (desc.empty())
            r.error = tr("This catalog entry has no usable manifest.");
        else if (!collectionGet(authKey, before, r.error))
            ;  // r.error is set
        else if (hasUrl(before, entry.transportUrl))
            r.error = tr("It is already installed.");
        else
        {
            writeBackup(before);
            std::vector<std::string> next = before;
            next.push_back(desc);
            r = applyChange(authKey, before, next, entry.transportUrl, true);
        }
        brls::sync([done, r]() {
            if (r.ok) clearAddonCache();  // the next source search sees it
            done(r);
        });
    });
}

void removeAddonAsync(const std::string& authKey, const std::string& transportUrl,
                      std::function<void(AddonOpResult)> done)
{
    brls::async([authKey, transportUrl, done]() {
        AddonOpResult r;
        std::vector<std::string> before;
        if (collectionGet(authKey, before, r.error))
        {
            std::vector<std::string> next;
            bool found = false, locked = false;
            for (const auto& raw : before)
            {
                AddonEntry e = parseAddonDescriptor(raw);
                if (e.transportUrl == transportUrl)
                {
                    found = true;
                    locked = e.isProtected;
                    continue;
                }
                next.push_back(raw);
            }
            if (!found)
                r.error = tr("It is no longer installed.");
            else if (locked)
                r.error = tr("Stremio protects this addon: it cannot be removed.");
            else
            {
                writeBackup(before);
                r = applyChange(authKey, before, next, transportUrl, false);
            }
        }
        brls::sync([done, r]() {
            if (r.ok) clearAddonCache();
            done(r);
        });
    });
}

} // namespace stremio
