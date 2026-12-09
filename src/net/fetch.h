#pragma once

// Getting a file from the internet (docs/port/modding.md, "Getting mods"):
// the catalogs of mods and their zips. One interface, so the installer is
// tested with files on disk (a test's Fetcher) and runs on every target
// with net::httpsFetcher.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace net {

// A piece of the body as it comes; false stops the fetch.
using Sink = std::function<bool(const uint8_t* data, size_t size)>;
// Bytes received so far, and the body's size (0: not known).
using Progress = std::function<void(uint64_t done, uint64_t total)>;

class Fetcher {
public:
    virtual ~Fetcher() = default;
    // GETs `url` (https:// only; redirects followed, https:// only), its
    // body handed to `sink`. More than `maxBytes` stops it. False with the
    // reason in `error` (a stop by `sink` included: "stopped").
    virtual bool get(const std::string& url, const Sink& sink, const Progress& progress, uint64_t maxBytes,
                     std::string* error) = 0;
};

// The HTTPS fetcher: sockets and Mbed TLS, the same on every target.
// `caBundle`: the trusted roots, PEM text (the port's
// data/certs/cacert.pem). Null when the roots cannot be read.
std::unique_ptr<Fetcher> httpsFetcher(const std::string& caBundle, std::string* error = nullptr);

// A whole body into a string (a catalog), at most `maxBytes`.
bool fetchText(Fetcher& fetcher, const std::string& url, uint64_t maxBytes, std::string& out, std::string* error);

// An address's parts: "https://host:port/path?q" -> https, host, port, /path?q.
struct Url {
    std::string scheme, host, target;
    int port = 0;
};
bool parseUrl(const std::string& url, Url& out);
// `location` (a redirect's, absolute or not) taken from `base`.
std::string resolveUrl(const std::string& base, const std::string& location);

} // namespace net
