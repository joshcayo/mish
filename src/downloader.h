#pragma once
// Simple download queue: paste a direct link, mish downloads it with the
// `curl` command line tool in the background and saves it into the library
// folder. Progress is read from the growing .part file.

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace dl {

enum class Status { Queued, Downloading, Done, Failed };

struct Item {
    int id = 0;
    std::string url;
    std::string filename;
    std::string error;
    Status status = Status::Queued;
    float progress = 0.0f;   // 0..1, valid when total > 0
    long long bytes = 0;
    long long total = 0;     // 0 = unknown size
};

class Downloader {
public:
    Downloader();
    ~Downloader();
    Downloader(const Downloader&) = delete;
    Downloader& operator=(const Downloader&) = delete;

    void setDestination(const std::string& dir);
    void setAllowedExtensions(const std::vector<std::string>& exts);
    int enqueue(const std::string& url);
    std::vector<Item> snapshot() const;
    int doneCount() const;
    void clearFinished();

private:
    void worker();
    bool runItem(Item& item, const std::string& destDir);
    std::string destination() const;

    mutable std::mutex m_mutex;
    std::condition_variable m_cv;
    std::vector<Item> m_items;
    std::string m_dest;
    std::vector<std::string> m_exts;
    int m_nextId = 1;
    int m_doneCount = 0;
    bool m_stop = false;
    bool m_picked = false;
    std::thread m_thread;
};

} // namespace dl
