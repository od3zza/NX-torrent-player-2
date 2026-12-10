#include "addonparse.hpp"

#include <cctype>

#include "json.hpp"

namespace stremio
{

size_t keyPos(const std::string& s, const char* key, int depth)
{
    int d    = 0;
    size_t n = s.size();
    for (size_t i = 0; i < n; i++)
    {
        char c = s[i];
        if (c == '{' || c == '[')
            d++;
        else if (c == '}' || c == ']')
            d--;
        else if (c == '"')
        {
            size_t start = i;
            std::string tok;
            i++;
            while (i < n && s[i] != '"')
            {
                if (s[i] == '\\' && i + 1 < n)
                {
                    tok += s[i];
                    tok += s[i + 1];
                    i += 2;
                }
                else
                    tok += s[i++];
            }
            if (d == depth)
            {
                size_t j = i + 1;
                while (j < n && std::isspace((unsigned char)s[j])) j++;
                if (j < n && s[j] == ':' && tok == key) return start;
            }
        }
    }
    return std::string::npos;
}

std::string objectValue(const std::string& s, size_t keyStart)
{
    size_t n = s.size();
    size_t i = keyStart;
    // Skip the key string itself.
    if (i >= n || s[i] != '"') return "";
    i++;
    while (i < n && s[i] != '"')
        i += (s[i] == '\\' && i + 1 < n) ? 2 : 1;
    i++;
    while (i < n && s[i] != ':') i++;
    i++;
    while (i < n && std::isspace((unsigned char)s[i])) i++;
    if (i >= n || s[i] != '{') return "";

    size_t begin = i;
    int d        = 0;
    for (; i < n; i++)
    {
        char c = s[i];
        if (c == '"')
        {
            i++;
            while (i < n && s[i] != '"')
                i += (s[i] == '\\' && i + 1 < n) ? 2 : 1;
        }
        else if (c == '{')
            d++;
        else if (c == '}' && --d == 0)
            return s.substr(begin, i - begin + 1);
    }
    return "";
}

namespace
{
// String value of a key that sits directly in `obj` (depth 1).
std::string topStr(const std::string& obj, const char* key)
{
    size_t p = keyPos(obj, key, 1);
    return p == std::string::npos ? std::string() : json::str(obj, key, p);
}
} // namespace

AddonEntry parseAddonDescriptor(const std::string& raw)
{
    AddonEntry e;
    e.raw          = raw;
    e.transportUrl = topStr(raw, "transportUrl");

    size_t fp = keyPos(raw, "flags", 1);
    if (fp != std::string::npos)
    {
        std::string fl = objectValue(raw, fp);
        e.official     = json::boolean(fl, "official");
        e.isProtected  = json::boolean(fl, "protected");
    }

    size_t mp = keyPos(raw, "manifest", 1);
    if (mp == std::string::npos) return e;
    std::string m = objectValue(raw, mp);

    e.name        = topStr(m, "name");
    e.description = topStr(m, "description");
    e.version     = topStr(m, "version");

    size_t tp = keyPos(m, "types", 1);
    if (tp != std::string::npos) e.types = json::strings(m.substr(tp), "types");

    // "resources" is [\"stream\",...] or a list of {"name":...} objects; both
    // are legal in the addon spec.
    size_t rp = keyPos(m, "resources", 1);
    if (rp != std::string::npos)
    {
        std::string sub = m.substr(rp);
        auto res        = json::strings(sub, "resources");
        // Both at once: the array may mix them (["catalog",{"name":"stream"}]).
        for (const auto& ro : json::objects(sub, "resources"))
            res.push_back(json::str(ro, "name"));
        for (const auto& x : res)
        {
            if (x == "stream") e.hasStream = true;
            if (x == "subtitles") e.hasSubtitles = true;
            if (x == "meta") e.hasMeta = true;
            if (x == "catalog") e.hasCatalog = true;
        }
    }

    size_t cp = keyPos(m, "catalogs", 1);
    if (cp != std::string::npos)
    {
        for (const auto& co : json::objects(m.substr(cp), "catalogs"))
        {
            AddonCatalog c;
            c.type = topStr(co, "type");
            c.id   = topStr(co, "id");
            c.name = topStr(co, "name");
            if (c.type.empty() || c.id.empty()) continue;
            if (c.name.empty()) c.name = c.id;

            // Usable as it is unless the manifest says an extra is mandatory:
            // the older "extraRequired": ["search"], or the newer
            // "extra": [{"name": "genre", "isRequired": true}].
            bool needsExtra = false;
            size_t xr       = keyPos(co, "extraRequired", 1);
            if (xr != std::string::npos &&
                !json::strings(co.substr(xr), "extraRequired").empty())
                needsExtra = true;
            size_t xp = keyPos(co, "extra", 1);
            if (!needsExtra && xp != std::string::npos)
                for (const auto& eo : json::objects(co.substr(xp), "extra"))
                    if (json::boolean(eo, "isRequired")) needsExtra = true;
            if (!needsExtra) e.catalogs.push_back(c);
        }
    }

    size_t bp = keyPos(m, "behaviorHints", 1);
    if (bp != std::string::npos)
    {
        std::string bh   = objectValue(m, bp);
        e.p2p            = json::boolean(bh, "p2p");
        e.configurable   = json::boolean(bh, "configurable");
        e.configRequired = json::boolean(bh, "configurationRequired");
        e.adult          = json::boolean(bh, "adult");
    }
    return e;
}

std::string buildInstallDescriptor(const AddonEntry& e)
{
    size_t mp = keyPos(e.raw, "manifest", 1);
    if (mp == std::string::npos || e.transportUrl.empty()) return "";
    std::string m = objectValue(e.raw, mp);
    if (m.empty()) return "";
    return "{\"manifest\":" + m + ",\"transportUrl\":\"" +
           json::escape(e.transportUrl) +
           "\",\"flags\":{\"official\":false,\"protected\":false}}";
}

std::string buildCollectionBody(const std::string& authKey,
                                const std::vector<std::string>& raws)
{
    std::string b = "{\"authKey\":\"" + json::escape(authKey) + "\",\"addons\":[";
    for (size_t i = 0; i < raws.size(); i++)
    {
        if (i) b += ",";
        b += raws[i];
    }
    return b + "]}";
}

} // namespace stremio
