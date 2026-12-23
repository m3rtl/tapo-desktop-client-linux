// Tapo Desktop Client – passwords in the desktop's keyring (Secret Service via libsecret)
#include "keyring.h"

#include <dlfcn.h>
#include <mutex>

namespace {

// The few declarations needed from libsecret and GLib (stable ABI since libsecret 0.18).
struct GError {
    unsigned domain;
    int code;
    char* message;
};
struct SecretSchemaAttribute {
    const char* name;
    int type;  // 0 = string
};
struct SecretSchema {
    const char* name;
    int flags;
    SecretSchemaAttribute attributes[32];
    int reserved;
    void* reserved1[7];
};

const SecretSchema kSchema = {"io.github.m3rtl.TapoDesktop", 0, {{"camera", 0}, {nullptr, 0}}, 0, {}};

struct Lib {
    int (*store)(const SecretSchema*, const char*, const char*, const char*, void*, GError**, ...) = nullptr;
    char* (*lookup)(const SecretSchema*, void*, GError**, ...) = nullptr;
    int (*clear)(const SecretSchema*, void*, GError**, ...) = nullptr;
    void (*pw_free)(char*) = nullptr;
    void (*error_free)(GError*) = nullptr;
    void* (*cancellable_new)() = nullptr;
    void (*cancellable_cancel)(void*) = nullptr;
    void* cancellable = nullptr;
    bool ok = false;
};

const Lib& lib() {
    static Lib l;
    static std::once_flag once;
    std::call_once(once, [] {
        void* h = dlopen("libsecret-1.so.0", RTLD_NOW | RTLD_LOCAL);
        if (!h) return;
        // dlsym on the handle also searches its dependencies (GLib, GIO)
        auto get = [&](auto& fn, const char* n) { fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(dlsym(h, n)); };
        get(l.store, "secret_password_store_sync");
        get(l.lookup, "secret_password_lookup_sync");
        get(l.clear, "secret_password_clear_sync");
        get(l.pw_free, "secret_password_free");
        get(l.error_free, "g_error_free");
        get(l.cancellable_new, "g_cancellable_new");
        get(l.cancellable_cancel, "g_cancellable_cancel");
        l.ok = l.store && l.lookup && l.clear && l.pw_free && l.error_free && l.cancellable_new && l.cancellable_cancel;
        if (l.ok) l.cancellable = l.cancellable_new();
    });
    return l;
}

bool failed(GError* e, std::string& err) {
    if (!e) return false;
    err = e->message ? e->message : "?";
    lib().error_free(e);
    return true;
}

}  // namespace

bool keyring_loaded() { return lib().ok; }

bool keyring_reachable(std::string& err) {
    std::string pw;
    bool found;
    return keyring_lookup("availability-check", pw, found, err);
}

bool keyring_store(const std::string& id, const std::string& label, const std::string& pw, std::string& err) {
    if (!lib().ok) return false;
    GError* e = nullptr;
    const int r = lib().store(&kSchema, "default", label.c_str(), pw.c_str(), lib().cancellable, &e, "camera", id.c_str(), (char*)nullptr);
    return !failed(e, err) && r;
}

bool keyring_lookup(const std::string& id, std::string& pw, bool& found, std::string& err) {
    found = false;
    if (!lib().ok) {
        err = "libsecret";
        return false;
    }
    GError* e = nullptr;
    char* s = lib().lookup(&kSchema, lib().cancellable, &e, "camera", id.c_str(), (char*)nullptr);
    if (failed(e, err)) return false;
    if (s) {
        pw = s;
        found = true;
        lib().pw_free(s);
    }
    return true;
}

bool keyring_remove(const std::string& id, std::string& err) {
    if (!lib().ok) return false;
    GError* e = nullptr;
    lib().clear(&kSchema, lib().cancellable, &e, "camera", id.c_str(), (char*)nullptr);
    return !failed(e, err);
}

void keyring_cancel() {
    if (lib().ok) lib().cancellable_cancel(lib().cancellable);
}
