// Tapo Desktop Client – passwords in the desktop's keyring (Secret Service via libsecret)
#pragma once
#include <string>

// libsecret is loaded at run time. All calls may block (the desktop can ask for the keyring
// password), so they belong on a worker thread.
bool keyring_loaded();                 // library present
bool keyring_reachable(std::string& err);  // a keyring service answers
bool keyring_store(const std::string& id, const std::string& label, const std::string& pw, std::string& err);
// true = no error; found tells whether there is an entry
bool keyring_lookup(const std::string& id, std::string& pw, bool& found, std::string& err);
bool keyring_remove(const std::string& id, std::string& err);
void keyring_cancel();                 // aborts a running call, e.g. when the program ends
