#include "downloader.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace dl {

namespace {

std::string lower(std::string s)
{
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

std::string escapeCfg(const std::string& s)
{
    std::string out;
    for (char c : s) {
        if (c == '\\' || c == '"') out.push_back('\\');
        if (c == '\n' || c == '\r') continue;
        out.push_back(c);
    }
    return out;
}

std::string urlDecode(const std::string& s)
{
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size()) {
            auto hex = [](char c) -> int {
                if (c >= '0' && c <= '9') return c - '0';
                if (c >= 'a' && c <= 'f') return c - 'a' + 10;
                if (c >= 'A' && c <= 'F') return c - 'A' + 10;
                return -1;
            };
            int hi = hex(s[i + 1]), lo = hex(s[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out.push_back((char)(hi * 16 + lo));
                i += 2;
                continue;
            }
        }
        out.push_back(s[i]);
    }
    return out;
}

std::string baseNameFromUrl(const std::string& url, int id)
{
    std::string u = url;
    size_t cut = u.find_first_of("?#");
    if (cut != std::string::npos) u = u.substr(0, cut);
    while (!u.empty() && u.back() == '/') u.pop_back();
    size_t slash = u.find_last_of('/');
    std::string name = (slash == std::string::npos) ? u : u.substr(slash + 1);
    name = urlDecode(name);

    std::string clean;
    for (char c : name) {
        unsigned char uc = (unsigned char)c;
        if (uc < 32 || c == '<' || c == '>' || c == ':' || c == '"' || c == '/' ||
            c == '\\' || c == '|' || c == '?' || c == '*') {
            clean.push_back('_');
        } else {
            clean.push_back(c);
        }
    }
    if (clean.empty()) clean = "track_" + std::to_string(id);
    return clean;
}

std::string extensionOf(const std::string& name)
{
    size_t dot = name.find_last_of('.');
    if (dot == std::string::npos) return "";
    return lower(name.substr(dot));
}

std::string readAll(const std::string& file)
{
    std::ifstream f(file, std::ios::binary);
    if (!f.is_open()) return "";
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

// Asks the server for Content-Length (follows redirects).
long long headTotal(const std::string& url)
{
    const std::string headCfg = "mish_dl_head.cfg";
    const std::string headOut = "mish_dl_head.txt";
    {
        std::ofstream f(headCfg, std::ios::binary);
        f << "url = \"" << escapeCfg(url) << "\"\n";
        f << "head\nlocation\nsilent\nmax-time = 20\n";
        f << "output = \"" << headOut << "\"\n";
    }
    std::remove(headOut.c_str());
    int rc = std::system((std::string("curl -s -K ") + headCfg).c_str());
    std::string headers = readAll(headOut);
    std::remove(headOut.c_str());

    long long total = 0;
    if (rc != 0) return 0;

    // Last Content-Length header wins (final response after redirects).
    std::istringstream ss(headers);
    std::string line;
    while (std::getline(ss, line)) {
        std::string l = lower(line);
        size_t p = l.find("content-length:");
        if (p == 0) {
            try { total = std::stoll(line.substr(15)); } catch (...) {}
        }
    }
    return total;
}

} // namespace

Downloader::Downloader()
{
    m_exts = {".mp3", ".ogg", ".wav", ".flac"};
    m_thread = std::thread(&Downloader::worker, this);
}

Downloader::~Downloader()
{
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_stop = true;
    }
    m_cv.notify_all();
    if (m_thread.joinable()) m_thread.join();
}

void Downloader::setDestination(const std::string& dir)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    m_dest = dir;
}

void Downloader::setAllowedExtensions(const std::vector<std::string>& exts)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    m_exts = exts;
}

std::string Downloader::destination() const
{
    std::lock_guard<std::mutex> lk(m_mutex);
    return m_dest;
}

int Downloader::enqueue(const std::string& url)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    Item item;
    item.id = m_nextId++;
    item.url = url;
    item.status = Status::Queued;
    m_items.push_back(item);
    m_cv.notify_all();
    return item.id;
}

std::vector<Item> Downloader::snapshot() const
{
    std::lock_guard<std::mutex> lk(m_mutex);
    return m_items;
}

int Downloader::doneCount() const
{
    std::lock_guard<std::mutex> lk(m_mutex);
    return m_doneCount;
}

void Downloader::clearFinished()
{
    std::lock_guard<std::mutex> lk(m_mutex);
    m_items.erase(std::remove_if(m_items.begin(), m_items.end(), [](const Item& it) {
        return it.status == Status::Done || it.status == Status::Failed;
    }), m_items.end());
}

void Downloader::worker()
{
    for (;;) {
        Item item;
        bool found = false;
        {
            std::unique_lock<std::mutex> lk(m_mutex);
            m_cv.wait(lk, [&] {
                if (m_stop) return true;
                for (const Item& it : m_items) {
                    if (it.status == Status::Queued) return true;
                }
                return false;
            });
            if (m_stop) return;
            for (Item& it : m_items) {
                if (it.status == Status::Queued) {
                    it.status = Status::Downloading;
                    item = it;
                    found = true;
                    break;
                }
            }
        }
        if (!found) continue;

        const std::string dest = destination();
        const bool ok = runItem(item, dest);

        {
            std::lock_guard<std::mutex> lk(m_mutex);
            for (Item& it : m_items) {
                if (it.id == item.id) {
                    it = item;
                    break;
                }
            }
            if (ok) m_doneCount++;
        }
    }
}

bool Downloader::runItem(Item& item, const std::string& destDir)
{
    std::string exts;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        for (const std::string& e : m_exts) exts += e + " ";
    }

    std::string name = baseNameFromUrl(item.url, item.id);
    std::string ext = extensionOf(name);

    // Only keep names that look like an audio file the library can scan.
    bool allowed = false;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        for (const std::string& e : m_exts) {
            if (ext == e) { allowed = true; break; }
        }
    }
    if (ext.empty()) {
        name += ".mp3";
    } else if (!allowed) {
        name += ".mp3";
    }

    std::error_code ec;
    fs::path dir = destDir.empty() ? fs::current_path(ec) : fs::path(destDir);
    if (!fs::exists(dir, ec)) fs::create_directories(dir, ec);
    fs::path partPath = dir / (name + ".part");
    fs::path finalPath = dir / name;

    {
        std::lock_guard<std::mutex> lk(m_mutex);
        item.filename = name;
    }

    // Content length for the progress bar (0 = unknown -> indeterminate).
    long long total = headTotal(item.url);
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        item.total = total;
    }

    const std::string dlCfg = "mish_dl.cfg";
    {
        std::ofstream f(dlCfg, std::ios::binary);
        f << "url = \"" << escapeCfg(item.url) << "\"\n";
        f << "output = \"" << escapeCfg(partPath.generic_string()) << "\"\n";
        f << "location\nsilent\nshow-error\n";
    }
    std::remove(partPath.generic_string().c_str());

    std::atomic<bool> finished{false};
    std::thread runner([&] {
        int rc = std::system((std::string("curl -s -K ") + dlCfg).c_str());
        (void)rc;
        finished = true;
    });

    while (!finished.load()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(120));
        std::error_code fec;
        long long bytes = (long long)fs::file_size(partPath, fec);
        if (fec) bytes = 0;
        std::lock_guard<std::mutex> lk(m_mutex);
        for (Item& it : m_items) {
            if (it.id == item.id) {
                it.bytes = bytes;
                it.total = total;
                if (total > 0) it.progress = std::min(1.0f, (float)bytes / (float)total);
                break;
            }
        }
        item.bytes = bytes;
        if (total > 0) item.progress = std::min(1.0f, (float)bytes / (float)total);
    }
    runner.join();

    long long finalSize = (long long)fs::file_size(partPath, ec);
    if (ec || finalSize <= 0) {
        fs::remove(partPath, ec);
        item.status = Status::Failed;
        item.error = "download failed (bad link or curl missing)";
        return false;
    }

    fs::remove(finalPath, ec);
    fs::rename(partPath, finalPath, ec);
    if (ec) {
        item.status = Status::Failed;
        item.error = "could not save file: " + ec.message();
        return false;
    }

    item.bytes = finalSize;
    if (item.total > 0) item.progress = 1.0f;
    item.status = Status::Done;
    return true;
}

} // namespace dl
