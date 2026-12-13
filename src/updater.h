// Tapo Desktop Client – self-update from GitHub releases
#pragma once
#include <string>

enum class UpdateState {
    Idle,         // nothing done yet
    Checking,     // asking GitHub for the latest release
    UpToDate,     // latest release is not newer than APP_VERSION
    Available,    // newer release found, not downloaded
    Downloading,  // progress() is valid
    Ready,        // new binary is in place, restart() starts it
    Failed,       // error() says why
    Manual,       // newer release exists but the binary cannot be replaced here (read-only location)
};

struct UpdateInfo {
    std::string version;  // "0.3.0" (without leading v)
    std::string notes;    // release notes (Markdown, as published)
    std::string page;     // release web page
};

// All methods are thread-safe and never block the caller; work runs on an internal thread.
class Updater {
public:
    ~Updater();
    void check();               // query the latest release
    void install();             // download, verify SHA256SUMS and replace the running binary
    void check_and_install();   // check(), then install() if a newer release was found
    UpdateState state();
    UpdateInfo info();
    float progress();           // 0..1 while Downloading
    std::string error();        // short English technical detail for Failed/Manual
    bool restart(char** argv);  // exec the new binary with the same arguments; false on failure
    void shutdown();            // cancel and join the worker thread

private:
    struct Impl;
    Impl* d_ = nullptr;
    Impl* impl();
};

// true if version a is newer than b ("0.10.0" > "0.9.1"; a leading 'v' is ignored)
bool version_newer(const std::string& a, const std::string& b);
