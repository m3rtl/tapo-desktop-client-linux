// Tapo Desktop Client – desktop integration: notifications, file manager, trash
#pragma once
#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// Runs a program without a shell. wait = true returns whether it exited with 0.
bool run_program(const std::vector<std::string>& args, bool wait);

// Moves a file to the desktop's trash.
bool trash_file(const std::string& path);

// Notifications over D-Bus (libdbus-1 is loaded at run time) on a thread of their own.
class Notifier {
public:
    ~Notifier() { stop(); }
    void start(unsigned wake_event) { wake_ = wake_event; }
    // A click on the notification delivers tag through take_click().
    void send(const std::string& title, const std::string& body, const std::string& tag);
    // Opens the file manager with the file selected.
    void show_in_folder(const std::string& path);
    bool take_click(std::string& tag);
    bool failed();  // no notification service
    void stop();

private:
    struct Job {
        int kind;  // 0 = notification, 1 = show file
        std::string a, b, tag;
    };
    void push(Job j);
    void run();

    unsigned wake_ = 0;
    std::thread th_;
    std::mutex mx_;
    std::condition_variable cv_;
    std::deque<Job> jobs_;
    std::deque<std::string> clicks_;
    bool quit_ = false, failed_ = false;
};
