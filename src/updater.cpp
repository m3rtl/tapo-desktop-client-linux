// Tapo Desktop Client – self-update from GitHub releases (stub, replaced by the core lane)
#include "updater.h"

struct Updater::Impl {};
Updater::~Updater() { delete d_; }
Updater::Impl* Updater::impl() { return d_ ? d_ : (d_ = new Impl); }
void Updater::check() {}
void Updater::install() {}
void Updater::check_and_install() {}
UpdateState Updater::state() { return UpdateState::Idle; }
UpdateInfo Updater::info() { return {}; }
float Updater::progress() { return 0; }
std::string Updater::error() { return {}; }
bool Updater::restart(char**) { return false; }
void Updater::shutdown() {}
bool version_newer(const std::string&, const std::string&) { return false; }
